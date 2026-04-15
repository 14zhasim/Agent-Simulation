#pragma once

#include "Animal.hpp"

/**
 * @brief Herbivore; eats grass; blocks Water only.
 * Adds the Scared state and critical thresholds in section 2.4.
 * brief p.11, p.13 (behaviours), p.18, p.19 (scared).
 */
class Rabbit : public Animal {
   public:
    // Pass genes by reference for extensibility, if adding more traits in future
    Rabbit(Grid& grid, Rng& rng, const Genes& genes, coords pos, float energy, float thirst,
           float libido, int wait_time);

    [[nodiscard]] Species species() const override { return Species::Rabbit; }
    [[nodiscard]] int sense_radius() const override { return 3; }
    [[nodiscard]] float movement_energy_penalty() const override { return 0.002F; }
    [[nodiscard]] const std::vector<LandType>& blocked_tiles() const override;

    /// Critical thresholds (brief footnote 2, p.12; used by Scared routing
    /// in section 2.4). Stored now so no ripple change when 2.4 lands.
    static constexpr float kCriticalEnergy = 0.1F;
    static constexpr float kCriticalThirst = 0.9F;
};
