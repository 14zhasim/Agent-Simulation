#pragma once

#include "Animal.hpp"

/**
 * @brief Predator; hunts rabbits (brief §3.2). Blocks Water and Bush
 * (brief p.18: foxes cannot move onto those tiles). Idle, Thirsty, and
 * Libidinous behaviours are inherited unchanged from the lifted
 * `Animal` base; only Hungry and species-specific constants
 * differ from Rabbit.
 */
class Fox : public Animal {
   public:
    // Pass genes by reference for extensibility, if adding more traits in future.
    Fox(Grid& grid, ThreadLocalRng& rng, std::vector<std::shared_ptr<Animal>>& pending_births,
        const Genes& genes, coords pos, float energy, float thirst, float libido, int wait_time);

    [[nodiscard]] Species species() const override { return Species::Fox; }
    [[nodiscard]] int sense_radius() const override { return 15; }
    [[nodiscard]] float movement_energy_penalty() const override { return 0.004F; }
    [[nodiscard]] const std::vector<LandType>& blocked_tiles() const override;

    /// Species-wide blocked tile list (brief p.18). Exposed as a class
    /// static so `EcoSim` and tests can pass it to
    /// `Grid::getRandomValidTile` without constructing a Fox first.
    /// The virtual `blocked_tiles()` returns a reference to this same
    /// storage.
    static const std::vector<LandType> kBlockedTiles;

   protected:
    void seek_hungry() override;
    void move_hungry() override;
    void interact_hungry() override;

    // Libidinous seek/move/interact are implemented on Animal base
    // and shared between Rabbit and Fox. Only make_offspring
    // is per-species.

    [[nodiscard]] std::shared_ptr<Animal> make_offspring(const Genes& genes,
                                                         coords pos) const override;

    // Fox can never be Scared (brief p.19 attributes the state to
    // prey animals), so seek_scared / move_scared inherit Animal's
    // empty-body defaults unchanged.
};
