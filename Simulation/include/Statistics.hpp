#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "utils.hpp"  // for Species

class Animal;  // forward decl; Statistics.cpp includes Animal.hpp for ->genes()

/**
 * @brief Mean and population standard deviation for one heritable trait.
 *
 * Population std-dev (divide by n), not sample std-dev (n-1): we are
 * describing the snapshot of the extant population at a tick, so n=1 
 * leads to std=0 rather than NaN from the 0/0.
 */
struct TraitStats {
    float mean = 0.0F;
    float std = 0.0F;
};

/**
 * @brief Per-tick snapshot of one species' population and heritable-trait
 * statistics. Six TraitStats fields mirror the six heritable Genes
 * fields one-to-one; adding a new trait means one new field here plus
 * one extra line in Statistics::aggregate's accumulator loop.
 */
struct SpeciesStats {
    std::size_t population = 0;
    TraitStats action_delay;
    TraitStats libido_change_per_tick;
    TraitStats thirst_threshold;
    TraitStats energy_threshold;
    TraitStats libido_threshold;
    TraitStats restlessness;
};

namespace Statistics {

/**
 * @brief Compute population count and per-trait (mean, std) for one
 * species by walking `animals` once and filtering by species.
 *
 * Runs in O(|animals|). Keeps running sums and sums-of-squares per
 * trait, then finalises mean = sum/n, std = sqrt(sum_sq/n - mean*mean)
 * once at the end. Branches on species only at the filter, never on
 * concrete animal type (uses Animal::genes() virtually).
 *
 * Extinct species (n=0) returns a default-constructed SpeciesStats:
 * population=0 and every TraitStats has mean=0.0f, std=0.0f. Zero-
 * valued tuples match the brief p.21 CSV format and parse through
 * GeneratePlots.py's ast.literal_eval, which would reject nan.
 *
 * @param animals Container of shared_ptr<Animal> (Simulation::animals_).
 * @param species Species filter.
 * @return Aggregated stats for the filtered subset.
 */
[[nodiscard]] SpeciesStats aggregate(const std::vector<std::shared_ptr<Animal>>& animals,
                                     Species species);

}  // namespace Statistics
