#pragma once

#include <optional>
#include <vector>

#include "Genes.hpp"
#include "Grid.hpp"   // for coords, LandType, Grid
#include "utils.hpp"  // for Rng, Species

/**
 * @brief Abstract base for all animal species.
 *
 * Holds transient state (position, energy, thirst, libido, wait_time,
 * current state) plus a `const Genes genes_` block of heritable traits.
 * Per-tick entry point is `update()`, which updates the transient levels and
 * decrements wait_time, as per brief p.12. Species-specific constants are
 * exposed through pure-virtual getters so that shared behaviour hooks,
 * added in section 2.2, can dispatch polymorphically on the concrete
 * species.
 */
class Animal {
   public:
    /// Unified across species. Fox never sets Scared.
    enum struct State { Idle, Hungry, Thirsty, Libidinous, Dead, Scared };

    /**
     * @param grid      Grid reference; not owned. DI from Simulation.
     * @param rng       Master RNG reference; not owned. DI from Simulation.
     * @param genes     Inherited or seed values; fixed for life.
     * @param pos       Initial grid location.
     * @param energy    Initial energy level (brief p.20; caller randomises).
     * @param thirst    Initial thirst level.
     * @param libido    Initial libido level.
     * @param wait_time Initial wait time in ticks.
     */
    Animal(Grid& grid, Rng& rng, const Genes& genes, coords pos, float energy, float thirst,
           float libido, int wait_time);

    virtual ~Animal() = default;

    // Copy/move construction are defaulted (grid_ and rng_ are non-owning
    // references, other members are copyable). Assignment is
    // deleted because `const genes_` cannot be reassigned, which also makes
    // the defaulted assignment operators ill-formed.
    Animal(const Animal&) = default;
    Animal(Animal&&) = default;
    Animal& operator=(const Animal&) = delete;
    Animal& operator=(Animal&&) = delete;

    // --- Per-tick entry points ------------------------------------------

    /**
     * @brief Passive per-tick update. Applies thirst/energy/libido/wait_time
     * deltas per brief p.12 and transitions to Dead on starvation or
     * dehydration. Non-virtual; rates are identical across species
     * (brief p.17).
     */
    void update();

    /**
     * @brief True when the animal can take an active-phase action this tick.
     */
    [[nodiscard]] bool is_ready() const;

    // --- Read-only accessors --------------------------------------------

    [[nodiscard]] coords position() const { return pos_; }
    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] const Genes& genes() const { return genes_; }
    [[nodiscard]] float energy() const { return energy_; }
    [[nodiscard]] float thirst() const { return thirst_; }
    [[nodiscard]] float libido() const { return libido_; }
    [[nodiscard]] int wait_time() const { return wait_time_; }

    // --- Pure-virtual species constants ---------------------------------

    [[nodiscard]] virtual Species species() const = 0;
    [[nodiscard]] virtual int sense_radius() const = 0;
    [[nodiscard]] virtual float movement_energy_penalty() const = 0;
    [[nodiscard]] virtual const std::vector<LandType>& blocked_tiles() const = 0;

   protected:
    // Species-wide constants identical across species. brief p.12, p.17.
    static constexpr float kEnergyPerTick = 0.0005F;
    static constexpr float kThirstPerTick = 0.001F;

    // DI references (not owned).
    Grid& grid_;
    Rng& rng_;

    // Heritable.
    const Genes genes_;

    // Transient.
    coords pos_;
    float energy_;
    float thirst_;
    float libido_;
    int wait_time_;
    State state_ = State::Idle;
};
