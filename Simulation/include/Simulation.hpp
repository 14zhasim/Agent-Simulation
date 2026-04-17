#pragma once

#include <memory>
#include <vector>

#include "Animal.hpp"
#include "Genes.hpp"
#include "Grid.hpp"
#include "utils.hpp"

class CsvWriter;  // forward decl; Simulation.cpp includes the full header

/**
 * @brief Owns Grid, master RNG, and the animal container; drives the tick loop.
 *
 * Each tick runs `grid_.step()` once for world-level bookkeeping (grass
 * regrowth), then the five animal stages: passive update on all animals,
 * seek/move/interact on ready ones with barriers between, and an
 * end-of-tick sweep that drops Dead animals from the container.
 *
 * Animals and Grid hold references back to this Simulation's storage; the
 * class cannot be copied or moved without leaving those references
 * dangling, so all four copy/move operations are deleted.
 */
class Simulation {
   public:
    /**
     * @param grid           Simulation takes a copy. Every Animal spawned
     *                       through add_rabbit binds its Grid& to this
     *                       Simulation's own copy, so the input Grid can
     *                       go out of scope safely.
     * @param rng            Master RNG; referenced by every Animal for
     *                       randomised behaviour.
     * @param print_interval Number of ticks between printGrid + population
     *                       output (brief -i flag; default 10).
     */
    Simulation(Grid grid, Rng& rng, int print_interval = 10);

    /**
     * @brief §4 overload: accepts a CsvWriter for the brief p.21 stats
     * output and an optional visualisation delay for live monitoring.
     * Calls `writer.write_header()` in the body so the file opens with
     * a valid header before `run()` emits the first row.
     *
     * @param writer                Non-owning reference; caller owns the
     *                              underlying std::ofstream.
     * @param visualisation_delay_ms Per-emit sleep in milliseconds; 0 skips
     *                              the sleep branch entirely (brief p.21 hint).
     */
    Simulation(Grid grid, Rng& rng, CsvWriter& writer, int print_interval = 10,
               int visualisation_delay_ms = 0);

    // Copy and move deleted: every Animal holds `Grid& grid_` bound to this
    // Simulation's `grid_` member, and C++ references cannot be rebound.
    // Any copy or move would leave those references pointing at freed
    // storage on the moved-from Simulation, which is undefined behaviour.
    // Forbidding the operations at compile time prevents the bug class
    // entirely; the Simulation lifetime is already scope-bound to main().
    Simulation(const Simulation&) = delete;
    Simulation& operator=(const Simulation&) = delete;
    Simulation(Simulation&&) = delete;
    Simulation& operator=(Simulation&&) = delete;

    // Defaulted destructor declared explicitly: the rule of five says that
    // a class declaring any of the copy/move operations should also make
    // its destructor intent explicit (cppcoreguidelines-special-member-
    // functions). The default is fine here: grid_ is a value member,
    // animals_ is a value vector of shared_ptrs, rng_ is a non-owning
    // reference; all three clean themselves up without extra work.
    ~Simulation() = default;

    /**
     * @brief Spawn a rabbit at `pos` with the given seed Genes. Draws
     * initial transient state off the master RNG: energy, thirst, libido
     * ~ U[0, 1] and wait_time ~ uniform int [0, lround(genes.action_delay)]
     * (brief p.20). The new rabbit joins `animals_` and is registered with
     * the per-cell view on Grid so radius queries can find it.
     * @throws std::invalid_argument if `pos` lies on a tile forbidden
     *         by Rabbit::kBlockedTiles (Water, brief p.15).
     */
    void add_rabbit(coords pos, Genes genes);

    /**
     * @brief Spawn a fox at `pos` with the given seed Genes (brief §3.1).
     * Mirrors add_rabbit: draws initial energy, thirst, libido ~ U[0, 1]
     * and wait_time ~ uniform int [0, lround(genes.action_delay)] off
     * the master RNG, registers with the per-cell view, and pushes into
     * animals_.
     * @throws std::invalid_argument if `pos` lies on a tile forbidden
     *         by Fox::kBlockedTiles (Water or Bush, brief p.18).
     */
    void add_fox(coords pos, Genes genes);

    /**
     * @brief Count living animals of a given species. Dead animals do not
     * appear because the end-of-tick sweep removes them at the end of the
     * tick they died in.
     */
    [[nodiscard]] std::size_t population(Species s) const;

    /**
     * @brief Run the simulation for `timesteps` ticks. Prints the grid and
     * a population + grass summary every `print_interval_` ticks, matching
     * brief §2.3's "rabbit population information to the output text at
     * the bottom along with the food counter".
     */
    void run(int timesteps);

    /**
     * @brief Read-only access to the Simulation's internal Grid.
     *
     * Exposed so tests can observe per-cell animal registration through
     * `getTotalRabbitsAt`, and so later sections (§4 outputs) can read
     * grass counts without a per-field accessor. Returning by `const&`
     * forbids external mutation; internal code uses the private `grid_`
     * directly when it needs to mutate.
     */
    [[nodiscard]] const Grid& grid() const { return grid_; }

    /**
     * @brief Test-only read-only access to the animals container.
     *
     * Parallelism tests compare per-animal post-state across serial and
     * parallel phase runs; doing so needs indexed access to the container.
     * Not part of the brief's public API.
     */
    [[nodiscard]] const std::vector<std::shared_ptr<Animal>>& animals_snapshot_for_testing() const {
        return animals_;
    }

    /// Test-only entry points into individual tick phases. Parallelism tests
    /// drive a single phase at a time on two Simulations (one serial, one
    /// parallel) and compare outputs; exposing them avoids reproducing the
    /// phase filter logic in test code.
    void passive_phase_for_testing() { passive_phase(); }
    void seek_phase_for_testing() { seek_phase(); }
    void move_phase_for_testing() { move_phase(); }

   private:
    /// One full tick: world-level grass regrowth step, then five animal stages.
    void tick();
    void passive_phase();
    void seek_phase();
    void move_phase();
    void interact_phase();
    void end_of_tick();

    /// Fire stdout summary + optional CSV row + optional visualisation
    /// delay for the given simulation tick. Shared entry point for both
    /// the in-loop interval prints and the post-loop final emit; keeps
    /// the aggregation call (Statistics::aggregate) out of the hot path
    /// of every tick.
    void emit(int tick);

    Grid grid_;
    Rng& rng_;                    ///< Master RNG, owned by caller.
    ThreadLocalRng thread_rngs_;  ///< Per-thread pool seeded from rng_.
    std::vector<std::shared_ptr<Animal>> animals_;
    /// Buffered newborns produced during interact_phase. Merged into
    /// animals_ at end_of_tick so iteration over animals_ during the
    /// current tick is not invalidated (due to new animals being made)
    /// and newborns do not act on the tick they were conceived in.
    std::vector<std::shared_ptr<Animal>> pending_births_;
    int print_interval_;
    /// Nullable: only the 5-arg constructor assigns this. When null,
    /// emit() prints to stdout but skips the CSV path.
    CsvWriter* writer_ = nullptr;
    /// Ms to sleep at the end of each emit; 0 skips the sleep branch.
    int visualisation_delay_ms_ = 0;

    /// Per-phase wall-time totals accumulated across the whole run.
    /// Printed once at end-of-run by run() so the user can see the
    /// parallel speedup breakdown per phase (brief §5.1).
    double t_grid_step_ = 0.0;
    double t_passive_ = 0.0;
    double t_seek_ = 0.0;
    double t_move_ = 0.0;
    double t_interact_ = 0.0;
    double t_end_of_tick_ = 0.0;
};
