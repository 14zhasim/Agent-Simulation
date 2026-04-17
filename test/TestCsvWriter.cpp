#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <sstream>
#include <string>

#include "CsvWriter.hpp"
#include "Statistics.hpp"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::StartsWith;

TEST_CASE("CsvWriter::write_header emits 16-column header starting with time",
          "[csv-writer][header]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    writer.write_header();

    const std::string line = oss.str();

    // Starts with "time,"
    REQUIRE_THAT(line, StartsWith("time,"));

    // Ends with newline, no trailing comma before it.
    REQUIRE(line.back() == '\n');
    REQUIRE(line[line.size() - 2] != ',');

    // Exactly 16 fields means 15 commas in the header line.
    const auto comma_count = static_cast<std::size_t>(std::count(line.begin(), line.end(), ','));
    REQUIRE(comma_count == 15);
}

namespace {
SpeciesStats sample_stats() {
    SpeciesStats s;
    s.population = 5;
    s.action_delay = {15.3F, 3.1F};
    s.libido_change_per_tick = {0.083F, 0.012F};
    s.thirst_threshold = {0.52F, 0.18F};
    s.energy_threshold = {0.48F, 0.20F};
    s.libido_threshold = {0.55F, 0.15F};
    s.restlessness = {0.30F, 0.25F};
    return s;
}
}  // namespace

TEST_CASE("CsvWriter::write_row emits 16 fields with no trailing comma",
          "[csv-writer][row][correct]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    writer.write_row(100, 42, sample_stats(), sample_stats());

    const std::string row = oss.str();
    REQUIRE(row.back() == '\n');
    REQUIRE(row[row.size() - 2] != ',');

    // 16 top-level fields -> 15 top-level commas; plus 12 intra-tuple
    // commas (6 tuples per species x 2 species). Total 27.
    const auto comma_count = static_cast<std::size_t>(std::count(row.begin(), row.end(), ','));
    REQUIRE(comma_count == 27);
}

TEST_CASE("CsvWriter::write_row formats tuples with parentheses", "[csv-writer][row][correct]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    writer.write_row(0, 10, sample_stats(), sample_stats());

    const std::string row = oss.str();
    // 12 tuples per row -> 12 '(' and 12 ')'.
    REQUIRE(std::count(row.begin(), row.end(), '(') == 12);
    REQUIRE(std::count(row.begin(), row.end(), ')') == 12);
}

TEST_CASE("CsvWriter::write_row starts with tick and grass as integers",
          "[csv-writer][row][correct]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    writer.write_row(250, 37, sample_stats(), sample_stats());

    const std::string row = oss.str();
    REQUIRE_THAT(row, StartsWith("250, 37, 5, "));  // tick, grass, rabbit_pop
}

TEST_CASE("CsvWriter::write_row renders extinct species as (0, 0) tuples",
          "[csv-writer][row][edge]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    SpeciesStats extinct;  // default-constructed: all zeros
    writer.write_row(500, 12, sample_stats(), extinct);

    const std::string row = oss.str();
    // Fox half has six "(0, 0)" tuples. Count them in the string.
    std::size_t count = 0;
    std::size_t pos = 0;
    while ((pos = row.find("(0, 0)", pos)) != std::string::npos) {
        ++count;
        ++pos;
    }
    REQUIRE(count == 6);
}

TEST_CASE("CsvWriter::write_row respects 3 significant-digit precision",
          "[csv-writer][row][edge]") {
    // Hand-picked values to check defaultfloat+setprecision(3) behaviour:
    //   0.123456  -> "0.123"  (4th digit rounded)
    //   0.5       -> "0.5"    (no trailing zeros)
    //   15.345    -> "15.3"
    SpeciesStats s;
    s.population = 1;
    s.action_delay = {15.345F, 0.0F};
    s.restlessness = {0.123456F, 0.0F};
    s.thirst_threshold = {0.5F, 0.0F};

    std::stringstream oss;
    CsvWriter writer(oss);
    writer.write_row(0, 0, s, SpeciesStats{});

    const std::string row = oss.str();
    REQUIRE_THAT(row, ContainsSubstring("(15.3,"));
    REQUIRE_THAT(row, ContainsSubstring("(0.123,"));
    REQUIRE_THAT(row, ContainsSubstring("(0.5,"));
    REQUIRE_THAT(row, !ContainsSubstring("0.123456"));  // not the full value
    REQUIRE_THAT(row, !ContainsSubstring("0.500"));     // no trailing zeros
}
