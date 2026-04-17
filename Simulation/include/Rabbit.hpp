#pragma once

#include "Animal.hpp"

/**
 * @brief Herbivore; eats grass; blocks Water only.
 * Adds the Scared state and critical thresholds in section 3.3.
 * brief p.11, p.13 (behaviours), p.18, p.19 (scared).
 */
class Rabbit : public Animal {
   public:
    // Pass genes by reference for extensibility, if adding more traits in future
    Rabbit(Grid& grid, ThreadLocalRng& rng, std::vector<std::shared_ptr<Animal>>& pending_births,
           const Genes& genes, coords pos, float energy, float thirst, float libido, int wait_time);

    [[nodiscard]] Species species() const override { return Species::Rabbit; }
    [[nodiscard]] int sense_radius() const override { return 3; }
    [[nodiscard]] float movement_energy_penalty() const override { return 0.002F; }
    [[nodiscard]] const std::vector<LandType>& blocked_tiles() const override;

    /// Critical thresholds (brief footnote 2, p.12; used by Scared routing
    /// in section 3.3). Stored now so no ripple change when 3.3 lands.
    static constexpr float kCriticalEnergy = 0.1F;
    static constexpr float kCriticalThirst = 0.9F;

    /// Species-wide blocked tile list (brief p.15). Exposed as a class
    /// static so `EcoSim` and tests can pass it to
    /// `Grid::getRandomValidTile` without constructing a Rabbit first.
    /// The virtual `blocked_tiles()` returns a reference to this same
    /// storage, keeping a single source of truth.
    static const std::vector<LandType> kBlockedTiles;

   protected:
    void transition_state() override;

    void seek_hungry() override;
    void move_hungry() override;
    void interact_hungry() override;

    void seek_scared() override;
    void move_scared() override;

    // Libidinous seek/move/interact are implemented on Animal base
    //  and shared between Rabbit and Fox. 

    [[nodiscard]] std::shared_ptr<Animal> make_offspring(const Genes& genes,
                                                         coords pos) const override;

   private:
    /// Populated by transition_state when a predator is detected within
    /// sense radius; read by move_scared to flee without running a
    /// second grid search. Invariant: if state_ == Scared then this
    /// was set by the same tick's transition_state call, so
    /// move_scared can read it unconditionally.
    std::optional<coords> last_predator_pos_;
};
