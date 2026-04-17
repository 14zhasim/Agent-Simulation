#include "SimConfig.hpp"

#include <cstdint>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>

namespace {

/**
 * @brief Parse a string as a non-negative integer for a flag that fills a
 * size_t field. Wraps std::stoll to catch negatives and non-numeric input with
 * a user-friendly message naming the offending flag.
 */
std::size_t parse_size(const std::string& flag, const std::string& value) {
    std::size_t consumed = 0;
    std::int64_t parsed =
        0;  // int64_t used as it can validate if user's input is a negative number
    // and big enough to detect overflow (clang-tidy prefers over 'long long')
    try {
        parsed = std::stoll(value, &consumed);
        // Catch non-numeric strings or overflow (cannot do 'stoll'
        // conversion successfully to an int64_t-compatible variable)
    } catch (const std::exception&) {
        throw std::invalid_argument("Flag " + flag + " expects a number, got: " + value);
    }
    if (consumed != value.size()) {  // Validation check - do not accept trailing characters after
                                     // initial numbers
        throw std::invalid_argument("Flag " + flag + " expects a number, got: " + value);
    }
    if (parsed < 0) {
        throw std::invalid_argument("Flag " + flag + " cannot be negative, got: " + value);
    }
    return static_cast<std::size_t>(parsed);
}

/**
 * @brief Parse a string as a non-negative int for flags that fill int fields
 * (timesteps, output_interval). Separate from parse_size because int has a
 * narrower range; guarding here avoids truncation 'under the hood'.
 */
int parse_int(const std::string& flag, const std::string& value) {
    std::size_t consumed = 0;
    std::int64_t parsed = 0;
    try {
        parsed = std::stoll(value, &consumed);
    } catch (const std::exception&) {
        throw std::invalid_argument("Flag " + flag + " expects a number, got: " + value);
    }
    if (consumed != value.size()) {
        throw std::invalid_argument("Flag " + flag + " expects a number, got: " + value);
    }
    if (parsed < 0) {
        throw std::invalid_argument("Flag " + flag + " cannot be negative, got: " + value);
    }
    // Extra check needed to ensure number is valid as an int.
    // We want a hard error rather than a silent overflow
    if (parsed > std::numeric_limits<int>::max()) {
        throw std::invalid_argument("Flag " + flag + " value out of range: " + value);
    }
    return static_cast<int>(parsed);
}

/**
 * @brief Return the value argument following a flag, or throw if argv ends
 * first. Encapsulates the "flag followed by exactly one value" rule from the
 * teacher's guidance.
 */
std::string require_value(int argc, char** argv, int index, const std::string& flag) {
    if (index >= argc) {
        throw std::invalid_argument("Flag " + flag + " requires a value");
    }
    return argv[index];
}

}  // namespace

SimConfig parse_args(int argc, char** argv, bool& show_help) {
    show_help = false;
    SimConfig cfg;

    // Brief: "The help behaviour should also be run when no command line
    // arguments are issued" (argv[0] is always the program name, so argc == 1
    // means zero user-supplied flags).
    if (argc <= 1) {
        show_help = true;
        return cfg;
    }

    // First pass: if -h is present anywhere, show help and ignore all other
    // flags per the brief's "any other flags should be ignored" rule. Doing
    // this first means a random flag mixed with -h does not trigger an
    // "unknown flag" error.
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "-h") {
            show_help = true;
            return cfg;
        }
    }

    // Second pass: real flag parsing. Each flag consumes exactly one following
    // argument as its value, per the spec.
    for (int i = 1; i < argc; ++i) {
        std::string flag = argv[i];

        if (flag == "-N") {
            cfg.grid_width = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-M") {
            cfg.grid_height = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-r") {
            cfg.num_rabbits = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-f") {
            cfg.num_foxes = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-g") {
            cfg.num_grass = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-b") {
            cfg.num_bush = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-p") {
            cfg.num_ponds = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-s") {
            cfg.pool_size = parse_size(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-t") {
            cfg.timesteps = parse_int(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-i") {
            cfg.output_interval = parse_int(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-d") {
            cfg.visualisation_delay_ms = parse_int(flag, require_value(argc, argv, ++i, flag));
        } else if (flag == "-o") {
            cfg.output_file = require_value(argc, argv, ++i, flag);
        } else {
            throw std::invalid_argument("Unknown flag: " + flag);
        }
    }

    return cfg;
}

void print_help(std::ostream& os) {
    os << "Usage: EcoSim [options]\n"
       << "\n"
       << "Agent-based ecological simulation: rabbits and foxes on a 2D grid of\n"
       << "ground, water, bush, and grass tiles.\n"
       << "\n"
       << "Each flag is followed by exactly one value, e.g. \"-N 20\".\n"
       << "Flags may appear in any order.\n"
       << "\n"
       << "Options:\n"
       << "  -h            Show this help message and exit. If -h is present,\n"
       << "                all other flags are ignored.\n"
       << "  -N <int>      Grid width                       (default: 20)\n"
       << "  -M <int>      Grid height                      (default: 20)\n"
       << "  -r <int>      Initial rabbit population        (default: 0)\n"
       << "  -f <int>      Initial fox population           (default: 0)\n"
       << "  -g <int>      Initial grass tiles to scatter   (default: 50)\n"
       << "  -b <int>      Initial bush tiles to scatter    (default: 30)\n"
       << "  -p <int>      Number of water ponds to place   (default: 3)\n"
       << "  -s <int>      Tiles per pond (pool size)       (default: 10)\n"
       << "  -t <int>      Total simulation timesteps       (default: 1000)\n"
       << "  -i <int>      Output interval (timesteps)      (default: 100)\n"
       << "  -d <int>      Delay (milliseconds) between visible state updates,\n"
       << "                applied once per output interval for live\n"
       << "                monitoring.                      (default: 0)\n"
       << "  -o <name>     Output CSV filename, written to outputs/section_4/<name>\n"
       << "                                                 (default: output.csv)\n"
       << "\n"
       << "If no flags are provided, this help message is printed and the program\n"
       << "exits without running a simulation.\n"
       << "\n"
       << "Example:\n"
       << "  ./build/bin/EcoSim -N 30 -M 30 -g 100 -b 50 -p 5 -s 15 -t 2000 -i 200 "
          "-o run1.csv\n";
}
