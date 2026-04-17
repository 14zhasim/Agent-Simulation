#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>

/**
 * @brief Bundle of user-configurable simulation parameters, populated from the
 * command line by parse_args(). Defaults are set so that a bare ./EcoSim run
 * (no flags) produces a small, visible sandbox grid.
 *
 * Lives in app/ rather than the Simulation library because argument parsing is
 * an application-level concern; the library should not know about argv.
 */
struct SimConfig {
    std::size_t grid_width = 20;
    std::size_t grid_height = 20;
    std::size_t num_rabbits = 0;
    std::size_t num_foxes = 0;
    std::size_t num_grass = 50;
    std::size_t num_bush = 30;
    std::size_t num_ponds = 3;
    std::size_t pool_size = 10;
    int timesteps = 1000;
    int output_interval = 100;
    /// Per-emit sleep in milliseconds, applied once per print interval so the
    /// user can slow live monitoring to a readable pace (brief p.21 hint).
    /// Default 0 skips the sleep entirely; tests and CI runs see no penalty.
    int visualisation_delay_ms = 0;
    std::string output_file = "output.csv";
};

/**
 * @brief Parse command-line arguments into a SimConfig. Every recognised flag
 * must be immediately followed by exactly one value (the pattern described by
 * the teacher, e.g. "-N 20").
 *
 * Sets show_help to true when the user passed -h, or when no flags were
 * supplied at all (argc == 1) - both cases cause the caller to print help and
 * exit without running the simulation.
 *
 * @throws std::invalid_argument on unknown flag, missing value after a flag,
 * non-numeric value where a number is expected, or a negative value for a
 * field that must be non-negative.
 */
SimConfig parse_args(int argc, char** argv, bool& show_help);

/**
 * @brief Print a self-contained help message describing every flag, its value
 * type, its default, how values are passed on the command line, and a worked
 * example invocation. The brief requires -h to "explain everything a user
 * needs to know to run the simulations".
 */
void print_help(std::ostream& os);
