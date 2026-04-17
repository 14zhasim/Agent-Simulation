#include "Simulation.hpp"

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
    : grid_(std::move(grid)), rng_(rng), print_interval_(print_interval) {}

Simulation::Simulation(Grid grid, Rng& rng, CsvWriter& writer, int print_interval,
                       int visualisation_delay_ms)
    : grid_(std::move(grid)),
      rng_(rng),
      print_interval_(print_interval),
      writer_(&writer),
      visualisation_delay_ms_(visualisation_delay_ms) {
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

    auto rabbit = std::make_shared<Rabbit>(grid_, rng_, pending_births_, genes, pos, energy, thirst,
                                           libido, wait_time);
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

    auto fox = std::make_shared<Fox>(grid_, rng_, pending_births_, genes, pos, energy, thirst,
                                     libido, wait_time);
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
    // the hungry interact stage observe any grass regrown this tick
    grid_.step();
    passive_phase();
    seek_phase();
    move_phase();
    interact_phase();
    end_of_tick();
}

void Simulation::passive_phase() {
    // Clear the per-tick mating flag check before applying the passive
    // update (brief §2.4). Folded into this single loop so the tick
    // pays for one animal iteration rather than two.
    //
    // Then every animal updates its levels and wait_time every tick,
    // including those that are not ready to act (brief p.12).
    // Animal::update marks Dead on starvation or dehydration; the
    // end-of-tick sweep removes them.
    for (const auto& a : animals_) {
        a->clear_mated_flag();
        a->update();
    }
}

void Simulation::seek_phase() {
    for (const auto& a : animals_) {
        if (a->is_ready()) {
            a->seek();
        }
    }
}

void Simulation::move_phase() {
    for (const auto& a : animals_) {
        if (!a->is_ready()) {
            continue;
        }
        // Single atomic relocate per moved animal: capture animal's coords
        // before and after move() is called so that the weak pointer from
        // grid cell to animal is only reallocated if animal moves.
        const coords before = a->position();
        a->move();
        const coords after = a->position();
        if (before != after) {
            grid_.relocate_animal(before, after, std::weak_ptr<Animal>(a));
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
