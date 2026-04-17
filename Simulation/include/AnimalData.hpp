#pragma once

#include <array>

/**
 * @brief POD representation of an Animal for MPI transfer between ranks (brief §5.3).
 *
 * Contains only int and float fields; no pointers, no heap allocations.
 * Sent as sizeof(AnimalData) bytes through MPI_BYTE. The receiver
 * reconstructs the concrete Animal via Animal::from_data.
 *
 * Gene field order follows the Genes struct declaration to minimise the
 * chance of encode/decode mismatches.
 */
struct AnimalData {
    int species;  ///< Species enum as int (0 = Rabbit, 1 = Fox).
    int x;        ///< Grid x-coordinate.
    int y;        ///< Grid y-coordinate.
    float energy;
    float thirst;
    float libido;
    int wait_time;
    int state;            ///< Animal::State enum as int.
    int mated_this_tick;  ///< 1 if mated this tick, 0 otherwise.
    int target_present;   ///< 1 if target_ holds a value, 0 otherwise.
    int target_x;         ///< target_.first; valid only when target_present == 1.
    int target_y;         ///< target_.second; valid only when target_present == 1.
    /// Heritable gene values in declaration order: action_delay, energy_threshold,
    /// thirst_threshold, libido_threshold, libido_change_per_tick, restlessness.
    std::array<float, 6> genes;
};
