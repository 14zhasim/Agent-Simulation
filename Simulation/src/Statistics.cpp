#include "Statistics.hpp"

#include <cmath>

#include "Animal.hpp"
#include "Genes.hpp"

namespace Statistics {

SpeciesStats aggregate(const std::vector<std::shared_ptr<Animal>>& animals, Species species) {
    SpeciesStats stats;

    float sum_action_delay = 0.0F;
    float sum_libido_change = 0.0F;
    float sum_thirst_threshold = 0.0F;
    float sum_energy_threshold = 0.0F;
    float sum_libido_threshold = 0.0F;
    float sum_restlessness = 0.0F;

    float sq_action_delay = 0.0F;
    float sq_libido_change = 0.0F;
    float sq_thirst_threshold = 0.0F;
    float sq_energy_threshold = 0.0F;
    float sq_libido_threshold = 0.0F;
    float sq_restlessness = 0.0F;

    for (const auto& a : animals) {
        if (a->species() != species) {
            continue;
        }
        const Genes& g = a->genes();
        sum_action_delay += g.action_delay;
        sum_libido_change += g.libido_change_per_tick;
        sum_thirst_threshold += g.thirst_threshold;
        sum_energy_threshold += g.energy_threshold;
        sum_libido_threshold += g.libido_threshold;
        sum_restlessness += g.restlessness;

        sq_action_delay += g.action_delay * g.action_delay;
        sq_libido_change += g.libido_change_per_tick * g.libido_change_per_tick;
        sq_thirst_threshold += g.thirst_threshold * g.thirst_threshold;
        sq_energy_threshold += g.energy_threshold * g.energy_threshold;
        sq_libido_threshold += g.libido_threshold * g.libido_threshold;
        sq_restlessness += g.restlessness * g.restlessness;

        ++stats.population;
    }

    if (stats.population == 0) {
        return stats;  // default-constructed zeros for every field
    }

    const auto n = static_cast<float>(stats.population);

    // Small negative values from floating-point rounding (all genes
    // identical, variance should be exactly zero) get clamped to 0
    // before the sqrt. Without the guard, sqrt of a tiny negative
    // yields NaN and GeneratePlots.py's ast.literal_eval rejects the
    // resulting tuple.
    auto finalise = [n](float sum, float sum_sq) {
        const float mean = sum / n;
        const float var = sum_sq / n - mean * mean;
        return TraitStats{mean, std::sqrt(var > 0.0F ? var : 0.0F)};
    };

    stats.action_delay = finalise(sum_action_delay, sq_action_delay);
    stats.libido_change_per_tick = finalise(sum_libido_change, sq_libido_change);
    stats.thirst_threshold = finalise(sum_thirst_threshold, sq_thirst_threshold);
    stats.energy_threshold = finalise(sum_energy_threshold, sq_energy_threshold);
    stats.libido_threshold = finalise(sum_libido_threshold, sq_libido_threshold);
    stats.restlessness = finalise(sum_restlessness, sq_restlessness);

    return stats;
}

SpeciesRawStats aggregate_raw(const std::vector<std::shared_ptr<Animal>>& animals,
                              Species species) {
    SpeciesRawStats raw{};
    for (const auto& a : animals) {
        if (a->species() != species) {
            continue;
        }
        const Genes& g = a->genes();
        // Trait order: action_delay[0], libido_change_per_tick[1],
        // thirst_threshold[2], energy_threshold[3], libido_threshold[4], restlessness[5].
        raw.sum[0] += g.action_delay;
        raw.sum[1] += g.libido_change_per_tick;
        raw.sum[2] += g.thirst_threshold;
        raw.sum[3] += g.energy_threshold;
        raw.sum[4] += g.libido_threshold;
        raw.sum[5] += g.restlessness;

        raw.sum_sq[0] += g.action_delay * g.action_delay;
        raw.sum_sq[1] += g.libido_change_per_tick * g.libido_change_per_tick;
        raw.sum_sq[2] += g.thirst_threshold * g.thirst_threshold;
        raw.sum_sq[3] += g.energy_threshold * g.energy_threshold;
        raw.sum_sq[4] += g.libido_threshold * g.libido_threshold;
        raw.sum_sq[5] += g.restlessness * g.restlessness;

        ++raw.count;
    }
    return raw;
}

}  // namespace Statistics
