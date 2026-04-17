#pragma once

#include <cstddef>
#include <ostream>

#include "Statistics.hpp"

/**
 * @brief Formats and writes the brief §4.0.2.1 CSV for one simulation
 * run. Owns no file: takes a std::ostream& so tests can inject a
 * std::stringstream and callers (EcoSim) can inject a std::ofstream
 * opened to outputs/section_4/<cfg.output_file>.
 *
 * Numeric formatting is declared in the constructor: 3 significant
 * digits (defaultfloat). All subsequent float streams through out_
 * inherit this precision. Integer writes (time, grass, population)
 * are unaffected.
 *
 * Columns (16 total): time, grass, rabbit_population, and six
 * (mean, std) tuples for each rabbit heritable trait, then the
 * parallel seven columns for fox. Trait order matches SpeciesStats
 * field declaration order.
 */
class CsvWriter {
   public:
    explicit CsvWriter(std::ostream& out);

    /// Emit the 16-column header row (comma-separated, newline-terminated).
    /// Call once per simulation run, before any write_row.
    void write_header();

    /// Emit one data row. Extinct species (population=0) produce
    /// (0, 0) tuples for every trait; no NaN, because GeneratePlots.py's
    /// ast.literal_eval rejects the `nan` token.
    void write_row(int tick, std::size_t grass, const SpeciesStats& rabbit,
                   const SpeciesStats& fox);

   private:
    /// Parenthesised (mean, std) tuple: "(0.5, 0.1)". Shared between
    /// every trait column so format tweaks live in one place.
    void emit_tuple(const TraitStats& t);

    /// Emit all seven columns for one species: population + 6 tuples.
    /// Factored so write_row's rabbit and fox halves stay symmetric.
    void emit_species(const SpeciesStats& stats);

    std::ostream& out_;
};
