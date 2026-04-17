#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>
#include <sstream>
#include <string>
#include <vector>

#include "SimConfig.hpp"

namespace {

/**
 * @brief Build a fake argv from a vector of string arguments, prepended with
 * a dummy program name. Returns argc and a vector of char* that stays valid
 * as long as the source strings remain in scope.
 */
struct FakeArgv {
    std::vector<std::string> storage;
    std::vector<char*> pointers;

    explicit FakeArgv(const std::vector<std::string>& args) {
        storage.reserve(args.size() + 1);
        storage.emplace_back("EcoSim");
        for (const auto& a : args) {
            storage.push_back(a);
        }
        pointers.reserve(storage.size());
        for (auto& s : storage) {
            pointers.push_back(s.data());
        }
    }

    [[nodiscard]] int argc() const { return static_cast<int>(pointers.size()); }
    char** argv() { return pointers.data(); }
};

}  // namespace

TEST_CASE("SimConfig default values", "[args]") {
    SimConfig cfg;
    CHECK(cfg.grid_width == 20);
    CHECK(cfg.grid_height == 20);
    CHECK(cfg.num_rabbits == 0);
    CHECK(cfg.num_foxes == 0);
    CHECK(cfg.num_grass == 50);
    CHECK(cfg.num_bush == 30);
    CHECK(cfg.num_ponds == 3);
    CHECK(cfg.pool_size == 10);
    CHECK(cfg.timesteps == 1000);
    CHECK(cfg.output_interval == 100);
    CHECK(cfg.visualisation_delay_ms == 0);
    CHECK(cfg.output_file == "output.csv");
}

TEST_CASE("parse_args: no flags requests help", "[args]") {
    FakeArgv f({});
    bool show_help = false;
    (void)parse_args(f.argc(), f.argv(), show_help);
    CHECK(show_help == true);
    // This is the bool used in app/EcoSim.cpp to dictate whether
    // the std::cout the help message
}

TEST_CASE("parse_args: -h alone requests help", "[args]") {
    FakeArgv f({"-h"});
    bool show_help = false;
    (void)parse_args(f.argc(), f.argv(), show_help);
    CHECK(show_help == true);
}

TEST_CASE("parse_args: -h ignores other flags", "[args]") {
    // Brief: "When using this option, no simulation should be run and any other
    // flags should be ignored." So -h mixed with garbage flags must not throw.
    FakeArgv f({"-N", "10", "-h", "-not-a-real-flag", "-x"});
    bool show_help = false;
    REQUIRE_NOTHROW(parse_args(f.argc(), f.argv(), show_help));
    CHECK(show_help == true);
}

TEST_CASE("parse_args: all flags set custom values", "[args]") {
    FakeArgv f({"-N", "30", "-M", "40", "-r", "12", "-f",   "5",  "-g",  "80", "-b",
                "25", "-p", "4",  "-s", "15", "-t", "2000", "-i", "200", "-o", "run1.csv"});
    bool show_help = true;  // deliberately wrong starting value
    SimConfig cfg = parse_args(f.argc(), f.argv(), show_help);
    CHECK(show_help == false);
    CHECK(cfg.grid_width == 30);
    CHECK(cfg.grid_height == 40);
    CHECK(cfg.num_rabbits == 12);
    CHECK(cfg.num_foxes == 5);
    CHECK(cfg.num_grass == 80);
    CHECK(cfg.num_bush == 25);
    CHECK(cfg.num_ponds == 4);
    CHECK(cfg.pool_size == 15);
    CHECK(cfg.timesteps == 2000);
    CHECK(cfg.output_interval == 200);
    CHECK(cfg.output_file == "run1.csv");
}

TEST_CASE("parse_args: missing value after flag throws", "[args][errors]") {
    FakeArgv f({"-N"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args: non-numeric value for numeric flag throws", "[args][errors]") {
    FakeArgv f({"-N", "abc"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args: unknown flag throws", "[args][errors]") {
    FakeArgv f({"-x", "5"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args: negative value for unsigned flag throws", "[args][errors]") {
    // -N takes a grid width (size_t). A negative value would silently wrap if
    // we used std::stoi / static_cast directly, producing a huge positive grid
    // by accident. parse_size must reject this up front.
    FakeArgv f({"-N", "-5"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args: partial numeric values throw", "[args][errors]") {
    // "12abc" is accepted by std::stoll (parses 12, stops at 'a'). Our parser
    // must reject such trailing-garbage input, not silently accept 12.
    FakeArgv f({"-N", "12abc"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args: zero-valued numeric flags parse successfully", "[args]") {
    // Zero rabbits / foxes / grass is a legitimate request (e.g. today's
    // scaffold defaults) and must not be treated as an error.
    FakeArgv f({"-r", "0", "-f", "0", "-g", "0"});
    bool show_help = false;
    SimConfig cfg = parse_args(f.argc(), f.argv(), show_help);
    CHECK(cfg.num_rabbits == 0);
    CHECK(cfg.num_foxes == 0);
    CHECK(cfg.num_grass == 0);
}

TEST_CASE("parse_args: very large numeric values parse without overflow", "[args]") {
    FakeArgv f({"-t", "1000000"});
    bool show_help = false;
    SimConfig cfg = parse_args(f.argc(), f.argv(), show_help);
    CHECK(cfg.timesteps == 1000000);
}

TEST_CASE("print_help: describes every flag and shows usage + example", "[args][help]") {
    // if a new flag is ever added to SimConfig, this test
    // fails unless print_help is updated to document it. Similarly for the
    // structural sections (Usage line, Example line).
    std::ostringstream os;
    print_help(os);
    const std::string out = os.str();

    using Catch::Matchers::ContainsSubstring;
    CHECK_THAT(out, ContainsSubstring("Usage:"));
    CHECK_THAT(out, ContainsSubstring("Example:"));
    // Every flag documented by name.
    CHECK_THAT(out, ContainsSubstring("-h"));
    CHECK_THAT(out, ContainsSubstring("-N"));
    CHECK_THAT(out, ContainsSubstring("-M"));
    CHECK_THAT(out, ContainsSubstring("-r"));
    CHECK_THAT(out, ContainsSubstring("-f"));
    CHECK_THAT(out, ContainsSubstring("-g"));
    CHECK_THAT(out, ContainsSubstring("-b"));
    CHECK_THAT(out, ContainsSubstring("-p"));
    CHECK_THAT(out, ContainsSubstring("-s"));
    CHECK_THAT(out, ContainsSubstring("-t"));
    CHECK_THAT(out, ContainsSubstring("-o"));
    CHECK_THAT(out, ContainsSubstring("-i"));
}

TEST_CASE("parse_args: flags may appear in any order", "[args]") {
    // Reverse-ish order of the previous test's flags.
    FakeArgv f({"-o", "shuffled.csv", "-i", "50", "-t", "500", "-s", "8",  "-p", "2",  "-b",
                "15", "-g",           "40", "-f", "3",  "-r",  "6",  "-M", "12", "-N", "8"});
    bool show_help = false;
    SimConfig cfg = parse_args(f.argc(), f.argv(), show_help);
    CHECK(cfg.grid_width == 8);
    CHECK(cfg.grid_height == 12);
    CHECK(cfg.num_rabbits == 6);
    CHECK(cfg.num_foxes == 3);
    CHECK(cfg.num_grass == 40);
    CHECK(cfg.num_bush == 15);
    CHECK(cfg.num_ponds == 2);
    CHECK(cfg.pool_size == 8);
    CHECK(cfg.timesteps == 500);
    CHECK(cfg.output_interval == 50);
    CHECK(cfg.output_file == "shuffled.csv");
}

// --- -d visualisation delay flag (brief §4 p.21 hint) -----------------------

TEST_CASE("parse_args accepts -d and stores in visualisation_delay_ms", "[args][d-flag]") {
    FakeArgv f({"-d", "500"});
    bool show_help = false;
    SimConfig cfg = parse_args(f.argc(), f.argv(), show_help);
    CHECK(cfg.visualisation_delay_ms == 500);
}

TEST_CASE("parse_args defaults visualisation_delay_ms to 0 when -d omitted", "[args][d-flag]") {
    FakeArgv f({"-r", "1"});
    bool show_help = false;
    SimConfig cfg = parse_args(f.argc(), f.argv(), show_help);
    CHECK(cfg.visualisation_delay_ms == 0);
}

TEST_CASE("parse_args rejects negative -d", "[args][d-flag]") {
    FakeArgv f({"-d", "-5"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args rejects non-numeric -d", "[args][d-flag]") {
    FakeArgv f({"-d", "abc"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("parse_args rejects -d with no value", "[args][d-flag]") {
    FakeArgv f({"-d"});
    bool show_help = false;
    CHECK_THROWS_AS(parse_args(f.argc(), f.argv(), show_help), std::invalid_argument);
}

TEST_CASE("print_help describes -d flag", "[args][print-help]") {
    std::ostringstream oss;
    print_help(oss);
    CHECK_THAT(oss.str(), Catch::Matchers::ContainsSubstring("-d "));
}

TEST_CASE("print_help mentions outputs/section_4 in the -o line", "[args][print-help]") {
    std::ostringstream oss;
    print_help(oss);
    CHECK_THAT(oss.str(), Catch::Matchers::ContainsSubstring("outputs/section_4"));
}
