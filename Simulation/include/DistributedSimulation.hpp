#pragma once

#include <vector>

#include "AnimalData.hpp"
#include "Simulation.hpp"

/**
 * @brief MPI-distributed simulation using a 2x2 domain decomposition (brief §5.3).
 *
 * The global grid is divided into four quadrants, one per MPI rank:
 *
 *   Rank 0 (top-left)    | Rank 1 (top-right)
 *   ---------------------+---------------------
 *   Rank 2 (bottom-left) | Rank 3 (bottom-right)
 *
 * Each rank owns one quadrant and simulates only the animals within it.
 * After each move phase, animals that have crossed a quadrant boundary are
 * serialised into AnimalData and exchanged with the appropriate neighbour
 * rank. Population statistics are gathered to rank 0 via MPI_Reduce for
 * single-file CSV output. Grid printing is skipped in MPI mode.
 *
 * Note: animals near domain boundaries have their search radius clipped
 * to local data (no halo exchange); the halo approach is described in the
 * §5.2 message-planning responses.
 */
class DistributedSimulation : public Simulation {
   public:
    /**
     * @param grid         Full grid copy; all ranks receive an identical terrain
     *                     layout. Each rank only spawns animals in its sub-domain.
     * @param rng          Master RNG for this rank.
     * @param writer       Non-owning; only rank 0 uses it.
     * @param print_interval Ticks between emit() calls.
     * @param rank         MPI rank of this process (0–3).
     * @param num_procs    Total MPI process count; must be 4.
     */
    DistributedSimulation(Grid grid, Rng& rng, CsvWriter& writer, int print_interval, int rank,
                          int num_procs);

   protected:
    void tick() override;
    void emit(int tick_num) override;

   private:
    int rank_;
    int num_procs_;
    int x_start_, x_end_;  ///< Column range [x_start_, x_end_) owned by this rank.
    int y_start_, y_end_;  ///< Row range [y_start_, y_end_) owned by this rank.

    /**
     * @brief Transfer animals that crossed a sub-domain boundary after move_phase.
     *
     * Scans animals_ for positions outside [x_start_, x_end_) x [y_start_, y_end_),
     * serialises them via to_data(), sends them to the owning rank, and receives
     * incoming animals from neighbours. Two rounds: horizontal then vertical.
     */
    void transfer_boundary_animals();

    /**
     * @brief Exchange a vector of outgoing AnimalData with a neighbour and
     * reconstruct incoming animals into this rank's animals_ container.
     * Uses two MPI_Sendrecv calls: one for the count, one for the payload.
     */
    void exchange_animals(int neighbour, const std::vector<AnimalData>& outgoing, int base_tag);

    /**
     * @brief Return the rank of the neighbour in direction (dx, dy), or -1
     * if no such neighbour exists (boundary of the MPI world).
     * dx: +1 = right, -1 = left; dy: +1 = down, -1 = up.
     */
    [[nodiscard]] int neighbour_rank(int dx, int dy) const;
};
