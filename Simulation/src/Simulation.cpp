#include "Simulation.hpp"

#include <omp.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

#include "CsvWriter.hpp"
#include "Fox.hpp"
#include "Rabbit.hpp"
#include "Statistics.hpp"

namespace {

/// Throw when `pos` lies on a tile the species cannot walk on; factored
/// so both spawn paths share one error shape.
void reject_if_blocked(const Grid& grid, coords pos, const std::vector<LandType>& blocked,
                       const char* who) {
    const LandType t = grid.getLandTypeAt(pos);
    if (std::find(blocked.begin(), blocked.end(), t) != blocked.end()) {
        throw std::invalid_argument(std::string(who) +
                                    ": position lies on a tile blocked for this species");
    }
}

}  // namespace

Simulation::Simulation(Grid grid, Rng& rng, int print_interval)
    : grid_(std::move(grid)),
      rng_(rng),
      thread_rngs_(rng_, static_cast<std::size_t>(omp_get_max_threads())),
      print_interval_(print_interval) {
    // Pre-warm the sense_offsets_for_radius static cache before any
    // parallel region could race on the first-write emplace. Rabbit uses
    // r=3 and Fox uses r=15 (brief §3.1).
    Grid::sense_offsets_for_radius(3);
    Grid::sense_offsets_for_radius(15);
}

Simulation::Simulation(Grid grid, Rng& rng, CsvWriter& writer, int print_interval,
                       int visualisation_delay_ms)
    : grid_(std::move(grid)),
      rng_(rng),
      thread_rngs_(rng_, static_cast<std::size_t>(omp_get_max_threads())),
      print_interval_(print_interval),
      writer_(&writer),
      visualisation_delay_ms_(visualisation_delay_ms) {
    // Pre-warm cache for the same reason as the primary ctor.
    Grid::sense_offsets_for_radius(3);
    Grid::sense_offsets_for_radius(15);
    // Header goes out at construction so the CSV file is valid even if
    // run() is never called (zero-timestep case still leaves a parsable
    // file with one header line).
    writer_->write_header();
}

void Simulation::add_rabbit(coords pos, Genes genes) {
    reject_if_blocked(grid_, pos, Rabbit::kBlockedTiles, "add_rabbit");

    // Transient state draws follow brief p.20: random initial thirst,
    // energy, libido, and wait time. The master RNG is shared across all
    // animals so the run stays reproducible under a fixed seed.
    std::uniform_real_distribution<float> levels(0.0F, 1.0F);
    const float energy = levels(rng_);
    const float thirst = levels(rng_);
    const float libido = levels(rng_);

    // lround over bare static_cast<int> avoids the systematic downward
    // bias truncation would introduce over generations of inheritance
    // (brief p.17). wait_time bounded by action_delay for life
    // (brief p.12).
    const int action_delay_int = static_cast<int>(std::lround(genes.action_delay));
    std::uniform_int_distribution<int> wait_dist(0, action_delay_int);
    const int wait_time = wait_dist(rng_);

    auto rabbit = std::make_shared<Rabbit>(grid_, thread_rngs_, pending_births_, genes, pos, energy,
                                           thirst, libido, wait_time);
    animals_.push_back(rabbit);
    grid_.register_animal(pos, std::weak_ptr<Animal>(rabbit));
}

void Simulation::add_fox(coords pos, Genes genes) {
    reject_if_blocked(grid_, pos, Fox::kBlockedTiles, "add_fox");

    std::uniform_real_distribution<float> levels(0.0F, 1.0F);
    const float energy = levels(rng_);
    const float thirst = levels(rng_);
    const float libido = levels(rng_);

    const int action_delay_int = static_cast<int>(std::lround(genes.action_delay));
    std::uniform_int_distribution<int> wait_dist(0, action_delay_int);
    const int wait_time = wait_dist(rng_);

    auto fox = std::make_shared<Fox>(grid_, thread_rngs_, pending_births_, genes, pos, energy,
                                     thirst, libido, wait_time);
    animals_.push_back(fox);
    grid_.register_animal(pos, std::weak_ptr<Animal>(fox));
}

std::size_t Simulation::population(Species s) const {
    return static_cast<std::size_t>(
        std::count_if(animals_.begin(), animals_.end(),
                      [s](const std::shared_ptr<Animal>& a) { return a->species() == s; }));
}

void Simulation::run(int timesteps) {
    // emit BEFORE each tick (and once after the loop) so the first CSV
    // row carries the initial state at time=0. Brief p.21 example
    // shows t=0 as the first data line; printing after tick-0 would
    // instead record state after a tick had already run.
    for (int i = 0; i < timesteps; ++i) {
        if (i % print_interval_ == 0) {
            emit(i);
        }
        tick();
    }
    emit(timesteps);

    // Per-phase wall-time breakdown for the brief §5.1 speedup report.
    // interact_phase and end_of_tick stay serial by design, so their
    // totals bound the total attainable speedup.
    std::cout << "Phase totals (s):\n"
              << "  Grid::step       " << t_grid_step_ << "\n"
              << "  passive_phase    " << t_passive_ << "\n"
              << "  seek_phase       " << t_seek_ << "\n"
              << "  move_phase       " << t_move_ << "\n"
              << "  interact_phase   " << t_interact_ << "\n"
              << "  end_of_tick      " << t_end_of_tick_ << "\n"
              << "  threads          " << omp_get_max_threads() << std::endl;
}

void Simulation::emit(int tick) {
    // Aggregate both species once; feed the stdout summary AND the CSV
    // row from the same snapshot so the two outputs never disagree.
    const SpeciesStats rabbit_stats = Statistics::aggregate(animals_, Species::Rabbit);
    const SpeciesStats fox_stats = Statistics::aggregate(animals_, Species::Fox);
    const std::size_t grass = grid_.count_available_grass();

    grid_.printGrid();
    std::cout << "Rabbits: " << rabbit_stats.population << "  Foxes: " << fox_stats.population
              << "  Grass: " << grass << std::endl;

    if (writer_ != nullptr) {
        writer_->write_row(tick, grass, rabbit_stats, fox_stats);
    }
    if (visualisation_delay_ms_ > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(visualisation_delay_ms_));
    }
}

void Simulation::tick() {
    // Stage 0 (world): advance grass regrowth timers first so animals in
    // the hungry interact stage observe any grass regrown this tick.
    //
    // Each phase is bracketed by omp_get_wtime so the per-phase totals
    // accumulate for the brief §5.1 speedup report. omp_get_wtime is
    // syscall-free and negligible next to phase cost.
    double t0 = omp_get_wtime();
    grid_.step();
    t_grid_step_ += omp_get_wtime() - t0;

    t0 = omp_get_wtime();
    passive_phase();
    t_passive_ += omp_get_wtime() - t0;

    t0 = omp_get_wtime();
    seek_phase();
    t_seek_ += omp_get_wtime() - t0;

    t0 = omp_get_wtime();
    move_phase();
    t_move_ += omp_get_wtime() - t0;

    t0 = omp_get_wtime();
    interact_phase();
    t_interact_ += omp_get_wtime() - t0;

    t0 = omp_get_wtime();
    end_of_tick();
    t_end_of_tick_ += omp_get_wtime() - t0;
}

void Simulation::passive_phase() {
    // Clear the per-tick mating flag before applying the passive update
    // (brief §2.4). Folded into this single loop so the tick pays for
    // one animal iteration rather than two.
    //
    // Each update writes only the animal's own transient state (energy,
    // thirst, libido, wait_time, and state if starvation or dehydration
    // fires) and draws no RNG, so the loop is embarrassingly parallel.
    // Schedule is static because per-animal cost is balanced.
    const std::size_t n = animals_.size();
#pragma omp parallel for schedule(static)
    for (std::size_t i = 0; i < n; ++i) {
        animals_[i]->clear_mated_flag();
        animals_[i]->update();
    }
}

void Simulation::seek_phase() {
    // Seek writes only this->target_ and this->state_ per animal, and reads
    // grid cells plus other animals' state_ through the animal-query helpers
    // in transition_state's predicates. The cross-animal state_ reads race
    // with self-writes during the same parallel region, which is why state_
    // is std::atomic<State>; relaxed loads are enough because cross-phase
    // ordering is handled by the implicit barrier at the end of this loop.
    // The sense_offsets_for_radius static cache is pre-warmed in the
    // Simulation ctor.
    //
    // Dynamic schedule because per-animal cost is imbalanced: a fox's r=15
    // search scans roughly 710 offsets, a rabbit's r=3 scans 29. Static
    // scheduling would leave fox-heavy threads starved.
    const std::size_t n = animals_.size();
#pragma omp parallel for schedule(dynamic)
    for (std::size_t i = 0; i < n; ++i) {
        if (animals_[i]->is_ready()) {
            animals_[i]->seek();
        }
    }
}

void Simulation::move_phase() {
    // Grid::relocate_animal writes two cells' occupants vectors per moved
    // animal, so a naive parallel loop would race on std::vector mutation.
    // Each thread instead buffers its relocations in a per-thread scratch
    // bucket during the parallel for, and a single serial pass after the
    // barrier applies every bucket to grid_.relocate_animal. Static
    // schedule preserves animal-to-thread mapping so per-thread RNG
    // streams stay deterministic at fixed seed and thread count.
    struct Relocation {
        coords before;
        coords after;
        std::shared_ptr<Animal> animal;
    };
    const std::size_t n = animals_.size();
    std::vector<std::vector<Relocation>> per_thread(
        static_cast<std::size_t>(omp_get_max_threads()));

#pragma omp parallel for schedule(static)
    for (std::size_t i = 0; i < n; ++i) {
        if (!animals_[i]->is_ready()) {
            continue;
        }
        const coords before = animals_[i]->position();
        animals_[i]->move();
        const coords after = animals_[i]->position();
        if (before != after) {
            per_thread[static_cast<std::size_t>(omp_get_thread_num())].push_back(
                {before, after, animals_[i]});
        }
    }

    // Serial merge: grid writes happen single-threaded so no critical
    // section or per-cell lock is needed.
    for (auto& bucket : per_thread) {
        for (auto& m : bucket) {
            grid_.relocate_animal(m.before, m.after, std::weak_ptr<Animal>(m.animal));
        }
    }
}

void Simulation::interact_phase() {
    for (const auto& a : animals_) {
        if (a->is_ready()) {
            a->interact();
        }
    }
}

void Simulation::end_of_tick() {
    // Erase-remove idiom: drops every animal whose state transitioned to
    // Dead anywhere during the tick (starvation in passive, energy penalty
    // in move, predation in interact once foxes land). The matching Grid
    // weak_ptr views expire as the owning shared_ptrs die; the
    // additional removal of weak pointers inside relocate_animal cleans up
    // the rest over subsequent moves.
    animals_.erase(std::remove_if(animals_.begin(), animals_.end(),
                                  [](const std::shared_ptr<Animal>& a) {
                                      return a->state() == Animal::State::Dead;
                                  }),
                   animals_.end());

    // Merge newborns produced by interact_libidinous this tick (brief §2.4).
    // Order matters: merge after the dead sweepp. Each newborn also registers with Grid's
    // per-cell view so next tick's radius queries can find it.
    for (const auto& newborn : pending_births_) {
        animals_.push_back(newborn);
        grid_.register_animal(newborn->position(), std::weak_ptr<Animal>(newborn));
    }
    pending_births_.clear();
}
