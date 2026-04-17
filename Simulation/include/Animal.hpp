#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <vector>

#include "AnimalData.hpp"
#include "Genes.hpp"
#include "Grid.hpp"   // for coords, LandType, Grid
#include "utils.hpp"  // for Rng, Species

/**
 * @brief Abstract base for every animal species on the grid.
 *
 * Each animal holds transient state that changes every tick (position,
 * energy, thirst, libido, wait_time, current behavioural state) alongside
 * a block of heritable traits fixed at birth (`const Genes genes_`).
 *
 * A tick runs in two halves. `update()` applies the passive update on
 * every animal (brief p.12). `seek()`, `move()`, and `interact()` then
 * run the active phases for animals whose `is_ready()` returns true.
 * Species-specific constants and behaviours are virtual methods so the
 * base class can progress with the tick loop without needing to
 * know its exact type.
 */
class Animal {
   public:
    /// Unified across species. Fox never sets Scared.
    enum struct State { Idle, Hungry, Thirsty, Libidinous, Dead, Scared };

    /**
     * @param grid          Grid reference; not owned. DI from Simulation.
     * @param rng           Per-thread RNG pool; not owned. DI from Simulation.
     *                      Animals call `rng.get()` at each draw site, which
     *                      returns the correct engine for the calling thread
     *                      inside a parallel region, or engines[0] outside.
     * @param pending_births Reference to Simulation's pending-births buffer.
     *                      Newborns produced by interact_libidinous (§2.4)
     *                      are pushed here for end-of-tick merge into
     *                      animals_. Matches existing Grid& / ThreadLocalRng& DI
     *                      pattern so Fox reuses unchanged.
     * @param genes     Inherited or seed values; fixed for life.
     * @param pos       Initial grid location.
     * @param energy    Initial energy level (brief p.20; caller randomises).
     * @param thirst    Initial thirst level.
     * @param libido    Initial libido level.
     * @param wait_time Initial wait time in ticks.
     */
    Animal(Grid& grid, ThreadLocalRng& rng, std::vector<std::shared_ptr<Animal>>& pending_births,
           const Genes& genes, coords pos, float energy, float thirst, float libido, int wait_time);

    virtual ~Animal() = default;

    // Copy construction is user-defined rather than defaulted because
    // std::atomic<State> has a deleted copy constructor; the copy must
    // explicitly load the source's state and store it in the destination.
    // Move is also user-defined for the same reason. Assignment is
    // deleted because `const genes_` cannot be reassigned.
    Animal(const Animal& other);
    Animal(Animal&& other) noexcept;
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

    /**
     * @brief Run this animal's seek phase for the current tick. Decides the
     * animal's state for the tick and then invokes the matching seek hook
     * ('hook' refers to corresponding seek function called based on animal's state).
     * Callers only call this on animals where `is_ready()` returns true.
     */
    void seek();

    /**
     * @brief Run this animal's move phase for the current tick. Dispatches
     * to the state-specific move hook, then applies the movement energy
     * penalty once if the hook actually changed the animal's position
     * (brief p.13). Moreover, an animal whose energy reaches <= 0 during move
     * is marked Dead here for consistency, so the same tick's `interact()`
     * skips its hook through the Dead switch/case.
     */
    void move();

    /**
     * @brief Run this animal's interact phase for the current tick.
     * Dispatches to the state-specific interact hook. Idle and Scared have
     * no interact action (brief pp.15, 19); Dead is a  (i.e. no-operation).
     */
    void interact();

    // --- Read-only accessors --------------------------------------------

    [[nodiscard]] coords position() const { return pos_; }
    [[nodiscard]] State state() const { return state_.load(std::memory_order_relaxed); }
    [[nodiscard]] const Genes& genes() const { return genes_; }
    [[nodiscard]] float energy() const { return energy_; }
    [[nodiscard]] float thirst() const { return thirst_; }
    [[nodiscard]] float libido() const { return libido_; }
    [[nodiscard]] int wait_time() const { return wait_time_; }
    /// Target tile set by the most recent seek, or nullopt if no match
    /// or no seek has fired this tick. Exposed for tests.
    [[nodiscard]] const std::optional<coords>& target() const { return target_; }

    /**
     * @brief Race guard for the interact-phase mating path (brief §2.4).
     * Set by `apply_mating` on both partners at the moment of mating;
     * cleared by `clear_mated_flag` at the top of every tick inside
     * `Simulation::passive_phase`. Blocks a rabbit already mated this
     * tick from mating again when the iteration reaches its partner.
     */
    [[nodiscard]] bool mated_this_tick() const { return mated_this_tick_; }

    /// Clear the per-tick mating flag. Called once per animal at the top
    /// of every tick by `Simulation::passive_phase` before `update()`.
    void clear_mated_flag() { mated_this_tick_ = false; }

    /**
     * @brief Mark this animal Dead. Invoked cross-animal in
     * `Fox::interact_hungry` (brief §3.2) so the prey rabbit's state
     * transitions immediately, matching brief p.18's "replenish its
     * energy to maximum" being an in-tick effect. Idempotent.
     * Public because C++'s protected-access rule forbids Fox from
     * calling a protected Animal method on a Rabbit (Fox is not in
     * Rabbit's hierarchy); Dead is an observable state anyway and no
     * other invariant is mutated.
     */
    void apply_death() { state_ = State::Dead; }  // atomic store, seq_cst

    // --- Pure-virtual species constants ---------------------------------

    [[nodiscard]] virtual Species species() const = 0;
    [[nodiscard]] virtual int sense_radius() const = 0;
    [[nodiscard]] virtual float movement_energy_penalty() const = 0;
    [[nodiscard]] virtual const std::vector<LandType>& blocked_tiles() const = 0;

    /**
     * @brief Gaussian-around-parent-mean gene factory (brief §2.4.1).
     *
     * For each field of `Genes`, draws from N(mu, sigma) where mu is
     * (mother + father) / 2 and sigma is 0.2 * mu. Clamps per brief p.17
     * ("ensure animals are not born with properties that are not logical"):
     * action_delay >= 0.5F guarantees lround(action_delay) >= 1 tick between
     * actions; libido_change_per_tick >= 0.0001F keeps libido able to grow;
     * the three thresholds + restlessness stay in [0, 1] so they compare
     * sensibly against the [0, 1] transient levels.
     *
     * Static because newborns are constructed before any Animal exists; both
     * species share the same formula. Draws occur in Genes field-declaration
     * order so the output is deterministic under a fixed RNG seed.
     *
     * @param mother Maternal genes; contributes half of each field's mean.
     * @param father Paternal genes; contributes the other half.
     * @param rng    Master RNG; one draw per field, in field order.
     */
    static Genes inherit_from(const Genes& mother, const Genes& father, ThreadLocalRng& rng);

    /**
     * @brief Serialise all transient and heritable state into an AnimalData POD (brief §5.3).
     * The inverse of from_data; gene field order matches the Genes struct declaration.
     */
    [[nodiscard]] AnimalData to_data() const;

    /**
     * @brief Reconstruct an Animal from serialised AnimalData (brief §5.3).
     * Constructs a Rabbit or Fox based on data.species, injects DI references,
     * then restores transient state (state_, mated_this_tick_, target_).
     */
    static std::shared_ptr<Animal> from_data(const AnimalData& data, Grid& grid,
                                             ThreadLocalRng& rng,
                                             std::vector<std::shared_ptr<Animal>>& pending_births);

   protected:
    /**
     * @brief Decide the animal's state for the current tick, following
     * figure 3 of the brief (§2.2.1). The base class routes to Dead,
     * Thirsty, Hungry, or Idle. Subclasses may override to add
     * species-specific routing above this chain (for example, to send a
     * rabbit to Scared when a predator is near, brief p.19).
     */
    virtual void transition_state();

    // --- Per-state seek hooks ---

    /// Shared across species (brief §2.2.4): store the closest water tile
    /// in sense radius into target_, or leave nullopt if none is found.
    void seek_thirsty();
    /// Per-species hook; rabbits look for grass (brief §2.2.3), foxes for
    /// rabbits (brief p.18).
    virtual void seek_hungry() = 0;
    /// Shared across species (brief §2.4 + §3): closest libidinous
    /// same-species animal within sense radius, excluding self and
    /// already-mated ones. Species filter uses `species()` on self so
    /// Rabbit and Fox share the body unchanged.
    void seek_libidinous();
    /// Default empty body; only rabbits can be Scared, so only rabbits
    /// override (brief p.19).
    virtual void seek_scared() {}

    // --- Per-state move hooks ---

    /// Idle behaviour (brief §2.2.2): stay still, or take a random step
    /// with probability equal to the animal's restlessness. Does not
    /// apply the movement energy penalty; `Animal::move()` handles that
    /// centrally so every move hook inherits the debit.
    void move_idle();

    /// Pick with uniform distribution from the legal moves of `pos_`
    /// (using `blocked_tiles()`) and assign one to `pos_`.
    /// No-op (no operation) when no legal moves exist. Used by
    /// `move_*()' functions. Movement energy penalty applied in `Animal::move()`.
    void take_random_step();

    /// Shared across species (brief §2.2.4): stay still if already
    /// adjacent to water; otherwise step towards target_ using
    /// plotNextMove, or fall back to take_random_step when seek left
    /// target_ empty. Movement energy penalty is applied centrally in
    /// `Animal::move()`.
    void move_thirsty();
    virtual void move_hungry() = 0;
    /// Shared across species (brief §2.4 + §3): stay still on target
    /// cell; step toward target if seek found one; otherwise random
    /// step. Non-virtual; neither species overrides.
    void move_libidinous();
    virtual void move_scared() {}  // kept so that switch/case for move() and seek()
    // step can be implemented in base animal class for extensibility - only rabbit class
    // will override with its own implementation

    // --- Per-state interact hooks ---

    /// Shared across species (brief §2.2.4): when adjacent to
    /// a water tile, reset thirst_ to 0. Water is infinite, so
    /// no change applied to Grid cell/tile.
    void interact_thirsty();
    virtual void interact_hungry() = 0;
    /// Shared across species (brief §2.4 + §3): same-tile libidinous
    /// mate produces one newborn whose species is chosen by
    /// `make_offspring` (virtual). Non-virtual; neither species
    /// overrides.
    void interact_libidinous();
    // No interact_idle or interact_scared; these states have no interact
    // action (brief pp.15, 19).

    // Species-wide constants identical across species. brief p.12, p.17.
    static constexpr float kEnergyPerTick = 0.0005F;
    static constexpr float kThirstPerTick = 0.001F;

    // DI references (not owned).
    Grid& grid_;
    ThreadLocalRng& rng_;  ///< Per-thread RNG pool; draws go through rng_.get().
                           ///< Dependency-injected by Simulation.
    std::vector<std::shared_ptr<Animal>>& pending_births_;

    // Heritable.
    const Genes genes_;

    // Transient.
    coords pos_;
    float energy_;
    float thirst_;
    float libido_;
    int wait_time_;
    std::atomic<State> state_{State::Idle};

    /// Race guard for the interact-phase mating path. Cleared at the top
    /// of every tick by `Simulation::passive_phase`; set by `apply_mating`
    /// on both partners inside `Rabbit::interact_libidinous`.
    bool mated_this_tick_ = false;

    /// Coordinate that the seek phase chose in a given tick, read by the move
    /// phase. Cleared at the top of `seek()` so a stale value cannot leak across
    /// state transitions.
    std::optional<coords> target_;

    /**
     * @brief Apply the brief §2.4 mating cost to this animal. Drains
     * energy by 0.4, zeroes libido so the animal ceases to be libidinous,
     * and sets the per-tick race flag. Called on both partners inside
     * `Animal::interact_libidinous` (§3 lift) for both species.
     */
    void apply_mating();

    /**
     * @brief Construct a newborn of this animal's species with the
     * given Genes at `pos`. Dispatched by `Animal::interact_libidinous`
     * after a successful mating, so each subclass returns a
     * `shared_ptr` to its own concrete type without Animal needing to
     * know which concrete species exists.
     *
     * @param genes Inherited Genes (Gaussian draws from both parents).
     * @param pos   Birthplace (same tile as the mating pair).
     * @return Shared pointer to the newborn; caller pushes into
     *         `pending_births_` for end-of-tick merge.
     */
    [[nodiscard]] virtual std::shared_ptr<Animal> make_offspring(const Genes& genes,
                                                                 coords pos) const = 0;
};
