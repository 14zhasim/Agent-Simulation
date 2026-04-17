#include "CsvWriter.hpp"

#include <iomanip>

CsvWriter::CsvWriter(std::ostream& out) : out_(out) {
    // defaultfloat is stream default; setprecision(3) caps significant
    // digits so drifted gene values like 0.12345 render as 0.123 and
    // crisp values like 0.5 stay as "0.5" - tried to mirror brief here
    // Integer writes bypass this entirely.
    out_ << std::setprecision(3);
}

void CsvWriter::write_header() {
    out_ << "time"
         << ", grass"
         << ", rabbit_population"
         << ", rabbit_action_delay"
         << ", rabbit_libido_change_per_tick"
         << ", rabbit_thirst_threshold"
         << ", rabbit_energy_threshold"
         << ", rabbit_libido_threshold"
         << ", rabbit_restlessness"
         << ", fox_population"
         << ", fox_action_delay"
         << ", fox_libido_change_per_tick"
         << ", fox_thirst_threshold"
         << ", fox_energy_threshold"
         << ", fox_libido_threshold"
         << ", fox_restlessness" << '\n';
}

void CsvWriter::emit_tuple(const TraitStats& t) { out_ << "(" << t.mean << ", " << t.std << ")"; }

void CsvWriter::emit_species(const SpeciesStats& stats) {
    out_ << ", " << stats.population;
    out_ << ", ";
    emit_tuple(stats.action_delay);
    out_ << ", ";
    emit_tuple(stats.libido_change_per_tick);
    out_ << ", ";
    emit_tuple(stats.thirst_threshold);
    out_ << ", ";
    emit_tuple(stats.energy_threshold);
    out_ << ", ";
    emit_tuple(stats.libido_threshold);
    out_ << ", ";
    emit_tuple(stats.restlessness);
}

void CsvWriter::write_row(int tick, std::size_t grass, const SpeciesStats& rabbit,
                          const SpeciesStats& fox) {
    out_ << tick << ", " << grass;
    emit_species(rabbit);
    emit_species(fox);
    out_ << '\n';
}
