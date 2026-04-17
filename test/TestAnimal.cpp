#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Fox.hpp"
#include "Grid.hpp"
#include "Rabbit.hpp"

using Catch::Matchers::WithinAbs;

namespace {
Genes genes_allowing_libido_growth() {
    // thirst_threshold high and energy_threshold low means update()'s
    // libido clause is true for typical starting levels (thirst near 0,
    // energy near 1).
    return Genes{/*action_delay=*/5.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.6F,
                 /*libido_change_per_tick=*/0.01F,
                 /*restlessness=*/0.2F};
}

Rabbit make_rabbit(Grid& grid, ThreadLocalRng& pool, std::vector<std::shared_ptr<Animal>>& births,
                   Genes genes, float energy, float thirst, float libido, int wait_time) {
    return {grid, pool, births, genes, coords(0, 0), energy, thirst, libido, wait_time};
}
}  // namespace

// --- update(): single-tick deltas ---------------------------------------

TEST_CASE("update applies brief-listed deltas in a single tick", "[animal][update]") {
    // Expected values derived from brief p.12:
    //   thirst' = thirst + 0.001            -> 0.5 + 0.001  = 0.501
    //   energy' = energy - 0.0005           -> 0.5 - 0.0005 = 0.4995
    //   libido' = libido + 0.01 (condition: thirst' < 0.9 and energy' > 0.1)
    //           -> 0.0 + 0.01               = 0.01
    //   wait_time' = wait_time - 1          -> 3 - 1        = 2
    // State stays Idle because neither energy <= 0 nor thirst >= 1.
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.5F, 0.5F, 0.0F, 3);

    r.update();

    REQUIRE_THAT(r.thirst(), WithinAbs(0.501F, 1e-6));
    REQUIRE_THAT(r.energy(), WithinAbs(0.4995F, 1e-6));
    REQUIRE_THAT(r.libido(), WithinAbs(0.01F, 1e-6));
    REQUIRE(r.wait_time() == 2);
    REQUIRE(r.state() == Animal::State::Idle);
}

TEST_CASE("update does not grow libido when thirst is at or above threshold",
          "[animal][update][libido]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes g = genes_allowing_libido_growth();
    g.thirst_threshold = 0.5F;
    auto r = make_rabbit(grid, pool, births, g, 0.9F, 0.5F, 0.0F, 1);

    r.update();

    // thirst_ becomes 0.501, above the threshold 0.5; strict < means no
    // growth.
    REQUIRE(r.libido() == 0.0F);
}

TEST_CASE("update does not grow libido when energy is at or below threshold",
          "[animal][update][libido]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes g = genes_allowing_libido_growth();
    g.energy_threshold = 0.5F;
    auto r = make_rabbit(grid, pool, births, g, 0.5F, 0.1F, 0.0F, 1);

    r.update();

    // energy_ becomes 0.4995, below the threshold 0.5; strict > means no
    // growth.
    REQUIRE(r.libido() == 0.0F);
}

TEST_CASE("update libido clause uses strict inequalities at thresholds",
          "[animal][update][libido][edge]") {
    // Boundary case: thresholds set so that post-update thirst exactly equals
    // thirst_threshold and post-update energy exactly equals energy_threshold.
    // The clause is `thirst_ < threshold && energy_ > threshold`, both strict;
    // equality must NOT trigger growth. Specifically:
    //   thirst' = 0.5 + 0.001  = 0.501  vs threshold 0.501  -> NOT < (equal)
    //   energy' = 0.5 - 0.0005 = 0.4995 vs threshold 0.4995 -> NOT > (equal)
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes g = genes_allowing_libido_growth();
    g.thirst_threshold = 0.501F;
    g.energy_threshold = 0.4995F;
    auto r = make_rabbit(grid, pool, births, g, 0.5F, 0.5F, 0.0F, 1);

    r.update();

    REQUIRE(r.libido() == 0.0F);
}

TEST_CASE("update does not underflow wait_time below zero", "[animal][update][wait_time]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.5F, 0.0F, 0.0F, 0);

    r.update();
    r.update();
    r.update();

    REQUIRE(r.wait_time() == 0);
}

TEST_CASE("update accumulates deltas linearly across many ticks", "[animal][update][multi]") {
    // After N=10 ticks, each delta accumulates linearly because the libido
    // condition stays true throughout (thirst stays below 0.9, energy stays
    // above 0.1):
    //   thirst' = 0   + 10 * 0.001  = 0.010
    //   energy' = 0.9 - 10 * 0.0005 = 0.895
    //   libido' = 0   + 10 * 0.01   = 0.100
    //   wait_time' = 100 - 10       = 90
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r =
        make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.9F, 0.0F, 0.0F, 100);

    for (int i = 0; i < 10; ++i) {
        r.update();
    }

    REQUIRE_THAT(r.thirst(), WithinAbs(0.010F, 1e-5));
    REQUIRE_THAT(r.energy(), WithinAbs(0.895F, 1e-5));
    REQUIRE_THAT(r.libido(), WithinAbs(0.100F, 1e-5));
    REQUIRE(r.wait_time() == 90);
}

// --- update(): death ----------------------------------------------------

TEST_CASE("update marks rabbit Dead when energy reaches zero", "[animal][update][death]") {
    // Initial energy chosen as exactly the per-tick decrement (0.0005) so a
    // single update() drives it to 0.0 (energy <= 0 is the death condition,
    // not strictly < 0).
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r =
        make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.0005F, 0.0F, 0.0F, 1);

    r.update();

    REQUIRE(r.energy() <= 0.0F);
    REQUIRE(r.state() == Animal::State::Dead);
}

TEST_CASE("update marks rabbit Dead when thirst reaches one", "[animal][update][death]") {
    // Initial thirst chosen so a single +0.001 increment crosses 1.0
    // (0.999 + 0.001 = 1.0; thirst >= 1 is the death condition, equality
    // included).
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r =
        make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 1.0F, 0.999F, 0.0F, 1);

    r.update();

    REQUIRE(r.thirst() >= 1.0F);
    REQUIRE(r.state() == Animal::State::Dead);
}

TEST_CASE("update marks rabbit Dead when both conditions trigger together",
          "[animal][update][death]") {
    // Both thresholds crossed in the same call. The death check uses ||,
    // so this exercises the path where both branches of the disjunction are
    // true and confirms there is no double-write or order dependency.
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r =
        make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.0005F, 0.999F, 0.0F, 1);

    r.update();

    REQUIRE(r.state() == Animal::State::Dead);
}

// --- is_ready() ---------------------------------------------------------

TEST_CASE("is_ready truth table", "[animal][is_ready]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;

    SECTION("wait_time=0, alive -> true") {
        auto r =
            make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 1.0F, 0.0F, 0.0F, 0);
        REQUIRE(r.is_ready());  // wait time = 0, so is_ready() should be true
    }
    SECTION("wait_time>0, alive -> false") {
        auto r =
            make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 1.0F, 0.0F, 0.0F, 2);
        REQUIRE_FALSE(r.is_ready());
    }
    SECTION("wait_time=0, dead -> false") {
        // Drive to Dead through update() to avoid a test-only setter.
        auto r =
            make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.0005F, 0.0F, 0.0F, 0);
        r.update();
        REQUIRE(r.state() == Animal::State::Dead);
        REQUIRE(r.wait_time() == 0);
        REQUIRE_FALSE(r.is_ready());
    }
    SECTION("wait_time>0, dead -> false") {
        auto r =
            make_rabbit(grid, pool, births, genes_allowing_libido_growth(), 0.0005F, 0.0F, 0.0F, 5);
        r.update();
        REQUIRE(r.state() == Animal::State::Dead);
        REQUIRE(r.wait_time() == 4);
        REQUIRE_FALSE(r.is_ready());
    }
}

// --- transition_state: section 2.2 figure 3 priority chain -----------------------------
// Tested through the public seek() entry point so the base-class contract
// is exercised end-to-end. Each SECTION in the boundary/priority tests
// targets one design decision documented in Animal::transition_state's
// inline comments: strict inequalities on Thirsty/Hungry, non-strict on
// Dead, and first-match-wins order Dead -> Thirsty -> Hungry -> Idle.

namespace {
// Fixed genes used across transition_state tests. Thresholds chosen to
// sit comfortably in the middle of the [0, 1] range so individual tests
// can set levels on either side without bumping into 0 or 1.
Genes transition_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.3F,
                 /*thirst_threshold=*/0.6F,
                 /*libido_threshold=*/0.7F,
                 /*libido_change_per_tick=*/0.01F,
                 /*restlessness=*/0.0F};
}
}  // namespace

TEST_CASE("transition_state routes to Dead on starvation", "[animal][transition_state]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    auto r = make_rabbit(grid, pool, births, transition_genes(),
                         /*energy=*/0.0F, /*thirst=*/0.2F, /*libido=*/0.0F,
                         /*wait_time=*/0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Dead);
}

TEST_CASE("transition_state routes to Dead on dehydration", "[animal][transition_state]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    auto r = make_rabbit(grid, pool, births, transition_genes(), 0.5F, /*thirst=*/1.0F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Dead);
}

TEST_CASE("transition_state routes to Thirsty above threshold", "[animal][transition_state]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    // thirst 0.7 > threshold 0.6, energy 0.9 above its threshold: only
    // the Thirsty predicate fires.
    auto r = make_rabbit(grid, pool, births, transition_genes(), 0.9F, /*thirst=*/0.7F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Thirsty);
}

TEST_CASE("transition_state routes to Hungry below energy threshold",
          "[animal][transition_state]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    // energy 0.2 < threshold 0.3, thirst 0.1 below its threshold: only
    // the Hungry predicate fires.
    auto r = make_rabbit(grid, pool, births, transition_genes(),
                         /*energy=*/0.2F, 0.1F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Hungry);
}

TEST_CASE("transition_state falls through to Idle when no trigger fires",
          "[animal][transition_state]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    auto r = make_rabbit(grid, pool, births, transition_genes(), 0.9F, 0.1F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Idle);
}

TEST_CASE("transition_state uses strict inequality on thirst and energy",
          "[animal][transition_state]") {
    // Brief figure 3 (p.14) asks "Thirst ABOVE threshold?" / "Hunger ABOVE
    // threshold?" — the exact-boundary values fall through to the next
    // branch, which here is Idle (neither boundary case fires the other
    // predicate either).
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);

    SECTION("thirst exactly at threshold is NOT Thirsty") {
        auto r = make_rabbit(grid, pool, births, transition_genes(), 0.9F,
                             /*thirst == threshold*/ 0.6F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Idle);
    }

    SECTION("energy exactly at threshold is NOT Hungry") {
        auto r = make_rabbit(grid, pool, births, transition_genes(),
                             /*energy == threshold*/ 0.3F, 0.1F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Idle);
    }
}

TEST_CASE("transition_state uses non-strict inequality on Dead boundaries",
          "[animal][transition_state]") {
    // Brief p.15: "energy falls to zero or the thirst reaches 1.0". The
    // exact boundary values ARE Dead, hence <= on energy and >= on thirst.
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);

    SECTION("energy exactly 0.0 is Dead") {
        auto r = make_rabbit(grid, pool, births, transition_genes(),
                             /*energy=*/0.0F, 0.2F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Dead);
    }

    SECTION("thirst exactly 1.0 is Dead") {
        auto r =
            make_rabbit(grid, pool, births, transition_genes(), 0.5F, /*thirst=*/1.0F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Dead);
    }
}

TEST_CASE("transition_state prefers Thirsty over Hungry when both trigger",
          "[animal][transition_state]") {
    // Priority check: both predicates fire (thirst 0.7 > 0.6, energy 0.2
    // < 0.3). Figure 3's top-to-bottom order makes Thirsty win.
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    auto r = make_rabbit(grid, pool, births, transition_genes(),
                         /*energy=*/0.2F, /*thirst=*/0.7F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Thirsty);
}

// --- Scaffold dispatch -----------------------------------------------------
// The state transition is covered above; these cases prove the scaffold
// switches route correctly and that Dead is a defensive no-op (arch §3.3).

TEST_CASE("scaffold methods are no-ops for a Dead animal", "[animal][scaffold]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    // Starting energy = 0 transitions to Dead on the first seek.
    auto r = make_rabbit(grid, pool, births, transition_genes(),
                         /*energy=*/0.0F, 0.2F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Dead);

    const coords pos_before = r.position();
    const float energy_before = r.energy();

    // Subsequent calls on a Dead animal must not change anything.
    r.seek();
    r.move();
    r.interact();

    REQUIRE(r.state() == Animal::State::Dead);
    REQUIRE(r.position() == pos_before);
    REQUIRE(r.energy() == energy_before);
}

TEST_CASE("scaffold interact on Idle is observable as no-op", "[animal][scaffold]") {
    // Idle has no interact per brief p.15. Calling interact() in Idle
    // state must not disturb position or energy. Later commits will add
    // real behaviour assertions for Hungry and Thirsty interact; Idle's
    // no-op stays green.
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(4, 4);
    auto r = make_rabbit(grid, pool, births, transition_genes(), 0.9F, 0.1F, 0.0F, 0);
    r.seek();  // -> Idle
    REQUIRE(r.state() == Animal::State::Idle);

    const coords pos_before = r.position();
    const float energy_before = r.energy();

    r.interact();

    REQUIRE(r.position() == pos_before);
    REQUIRE(r.energy() == energy_before);
}

// --- move_idle (brief §2.2.2) + central movement energy debit -------------
// Tests drive Animal::move() rather than move_idle() directly (move_idle is
// protected) so the scaffold's before/after pos_ check and the energy debit
// are exercised end-to-end.

namespace {
Genes idle_genes(float restlessness) {
    // Thresholds placed so seek() routes to Idle: thirst_threshold high,
    // energy_threshold low; rabbit constructed with thirst near 0 and
    // energy near 1 falls through to Idle.
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.99F,
                 /*libido_change_per_tick=*/0.0F, restlessness};
}
}  // namespace

TEST_CASE("move_idle always steps when restlessness is 1.0", "[animal][move_idle]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);  // all Ground, no blocked tiles anywhere.
    Rabbit r(grid, pool, births, idle_genes(/*restlessness=*/1.0F), coords(2, 2),
             /*energy=*/0.9F, /*thirst=*/0.1F, /*libido=*/0.0F, /*wait_time=*/0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Idle);
    const coords before = r.position();
    const float energy_before = r.energy();

    r.move();

    REQUIRE(r.position() != before);
    REQUIRE_THAT(r.energy(), WithinAbs(energy_before - r.movement_energy_penalty(), 1e-5));
}

TEST_CASE("move_idle never steps when restlessness is 0.0", "[animal][move_idle]") {
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    Rabbit r(grid, pool, births, idle_genes(0.0F), coords(2, 2), 0.9F, 0.1F, 0.0F, 0);

    r.seek();
    const coords before = r.position();
    const float energy_before = r.energy();

    for (int i = 0; i < 20; ++i) {
        r.move();
    }

    REQUIRE(r.position() == before);
    REQUIRE(r.energy() == energy_before);
}

TEST_CASE("move_idle does not move when surrounded by blocked tiles", "[animal][move_idle]") {
    // Confirms Animal::move() debits energy only if pos_ actually changed:
    // getLegalMoves returns empty so move_idle's random step is a no-op,
    // and no energy is lost despite restlessness = 1.
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(0, 1), LandType::Water);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    grid.setLandTypeAt(coords(1, 0), LandType::Water);
    grid.setLandTypeAt(coords(1, 2), LandType::Water);

    Rabbit r(grid, pool, births, idle_genes(1.0F), coords(1, 1), 0.9F, 0.1F, 0.0F, 0);

    r.seek();
    const coords before = r.position();
    const float energy_before = r.energy();

    r.move();

    REQUIRE(r.position() == before);
    REQUIRE(r.energy() == energy_before);
}

TEST_CASE("move_idle debits energy once per actual move across many ticks", "[animal][move_idle]") {
    // With restlessness = 1 and an open grid, every move() steps; energy
    // drops by exactly kTicks * movement_energy_penalty(). Pins down the
    // scaffold's "one debit per actual move" contract
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(10, 10);
    Rabbit r(grid, pool, births, idle_genes(1.0F), coords(5, 5), 0.9F, 0.1F, 0.0F, 0);

    constexpr int kTicks = 15;
    const float energy_before = r.energy();

    for (int i = 0; i < kTicks; ++i) {
        r.seek();
        r.move();
    }

    REQUIRE_THAT(r.energy(), WithinAbs(energy_before - kTicks * r.movement_energy_penalty(), 1e-5));
}

// --- move-induced death (Animal::move scaffold sets Dead when energy <= 0) ---

namespace {
// Genes that keep a low-energy rabbit in Idle (not Hungry) so the move
// scaffold dispatches to move_idle, not the stubbed move_hungry. Sets
// energy_threshold to 0 so the Hungry branch never fires, and keeps
// restlessness = 1 so the rabbit always steps when move_idle runs.
Genes idle_only_low_energy_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.0F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.99F,
                 /*libido_change_per_tick=*/0.0F,
                 /*restlessness=*/1.0F};
}
}  // namespace

TEST_CASE("move marks animal Dead when the movement debit reaches zero energy",
          "[animal][move][death]") {
    // Uses Fox instead of Rabbit because Rabbit's §3.3 transition_state
    // override routes animals with energy below kCriticalEnergy (0.1)
    // straight to Hungry. Fox keeps the base chain, so with
    // idle_only_low_energy_genes it stays Idle at sub-penalty energy.
    //
    // Fox starts with energy exactly equal to its movement penalty. A
    // single step consumes all of it: post-debit energy is 0.0, which
    // satisfies the <= 0 death condition. The scaffold must set Dead so
    // the same-tick interact() sees it through the Dead switch arm.
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    const float penalty = 0.004F;  // Fox's movement_energy_penalty()
    Fox f(grid, pool, births, idle_only_low_energy_genes(), coords(2, 2),
          /*energy=*/penalty, /*thirst=*/0.1F, 0.0F, 0);

    f.seek();
    REQUIRE(f.state() == Animal::State::Idle);

    f.move();

    REQUIRE(f.state() == Animal::State::Dead);
    REQUIRE(f.energy() <= 0.0F);
}

TEST_CASE("move does not mark Dead when post-move energy is still positive",
          "[animal][move][death]") {
    // Fox used for the same reason as the prior test: Rabbit's §3.3
    // critical-energy routing would force Hungry at sub-0.1 energy.
    //
    // Fox starts with energy one hair above the movement penalty. A
    // single step leaves energy just above zero; the <= 0 condition
    // must not fire. Ensures the check does not round tiny positive
    // values into false deaths.
    std::mt19937 rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    const float penalty = 0.004F;
    Fox f(grid, pool, births, idle_only_low_energy_genes(), coords(2, 2),
          /*energy=*/penalty + 0.001F, 0.1F, 0.0F, 0);

    f.seek();
    f.move();

    REQUIRE(f.state() == Animal::State::Idle);
    REQUIRE(f.energy() > 0.0F);
}

// --- Animal::inherit_from (brief §2.4.1) ------------------------------------

namespace {
/// Assert every Genes field lies inside its clamp range (brief §2.4.1
/// "ensure animals are not born with properties that are not logical").
/// Extracted out of the per-draw test loops so each test function stays
/// a simple for-over-N call site; the helper itself is straight-line.
void require_clamped(const Genes& g) {
    REQUIRE(g.action_delay >= 0.5F);
    REQUIRE(g.libido_change_per_tick >= 0.0001F);
    REQUIRE(g.energy_threshold >= 0.0F);
    REQUIRE(g.energy_threshold <= 1.0F);
    REQUIRE(g.thirst_threshold >= 0.0F);
    REQUIRE(g.thirst_threshold <= 1.0F);
    REQUIRE(g.libido_threshold >= 0.0F);
    REQUIRE(g.libido_threshold <= 1.0F);
    REQUIRE(g.restlessness >= 0.0F);
    REQUIRE(g.restlessness <= 1.0F);
}
}  // namespace

TEST_CASE("inherit_from with identical parents returns values within clamped range",
          "[animal][inherit-from]") {
    // Parents sit at or near the clamp floors: action_delay=0.5 and
    // libido_change_per_tick=0.0001. sigma is 0.2*mu so draws may go below
    // the floor; the clamp must re-lift them. Thresholds + restlessness at
    // 0.5 sit safely mid-range. 1000 draws catches any field that slips
    // through a clamp.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    const Genes parent{/*action_delay=*/0.5F,
                       /*energy_threshold=*/0.5F,
                       /*thirst_threshold=*/0.5F,
                       /*libido_threshold=*/0.5F,
                       /*libido_change_per_tick=*/0.0001F,
                       /*restlessness=*/0.5F};

    for (int i = 0; i < 1000; ++i) {
        require_clamped(Animal::inherit_from(parent, parent, pool));
    }
}

TEST_CASE("inherit_from empirical means match (mother + father) / 2 across 10 000 draws",
          "[animal][inherit-from]") {
    // Sample size 10 000 keeps the sample mean's standard error far below
    // the 3 % tolerance for every field. Parents are deliberately distinct
    // per field so a bug mixing up mother and father would shift the
    // sample mean outside tolerance.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    const Genes mother{/*action_delay=*/10.0F,
                       /*energy_threshold=*/0.4F,
                       /*thirst_threshold=*/0.7F,
                       /*libido_threshold=*/0.5F,
                       /*libido_change_per_tick=*/0.08F,
                       /*restlessness=*/0.3F};
    const Genes father{/*action_delay=*/20.0F,
                       /*energy_threshold=*/0.6F,
                       /*thirst_threshold=*/0.3F,
                       /*libido_threshold=*/0.8F,
                       /*libido_change_per_tick=*/0.12F,
                       /*restlessness=*/0.5F};

    double action_sum = 0;
    double energy_sum = 0;
    double thirst_sum = 0;
    double libido_sum = 0;
    double change_sum = 0;
    double rest_sum = 0;
    constexpr int kN = 10000;
    for (int i = 0; i < kN; ++i) {
        const Genes c = Animal::inherit_from(mother, father, pool);
        action_sum += c.action_delay;
        energy_sum += c.energy_threshold;
        thirst_sum += c.thirst_threshold;
        libido_sum += c.libido_threshold;
        change_sum += c.libido_change_per_tick;
        rest_sum += c.restlessness;
    }

    REQUIRE_THAT(static_cast<float>(action_sum / kN), WithinAbs(15.0F, 15.0F * 0.03F));
    REQUIRE_THAT(static_cast<float>(energy_sum / kN), WithinAbs(0.5F, 0.5F * 0.03F));
    REQUIRE_THAT(static_cast<float>(thirst_sum / kN), WithinAbs(0.5F, 0.5F * 0.03F));
    REQUIRE_THAT(static_cast<float>(libido_sum / kN), WithinAbs(0.65F, 0.65F * 0.03F));
    REQUIRE_THAT(static_cast<float>(change_sum / kN), WithinAbs(0.10F, 0.10F * 0.03F));
    REQUIRE_THAT(static_cast<float>(rest_sum / kN), WithinAbs(0.4F, 0.4F * 0.03F));
}

TEST_CASE("inherit_from clamps action_delay to at least 0.5", "[animal][inherit-from][clamp]") {
    // Parents at 0.1 and 0.2: mu = 0.15, sigma = 0.03. Without clamping,
    // nearly every draw would be < 0.5F. With the clamp, every draw is
    // >= 0.5F because mu + 3*sigma = 0.24 < 0.5.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    const Genes p1{0.1F, 0.5F, 0.5F, 0.5F, 0.08F, 0.5F};
    const Genes p2{0.2F, 0.5F, 0.5F, 0.5F, 0.08F, 0.5F};

    for (int i = 0; i < 1000; ++i) {
        const Genes c = Animal::inherit_from(p1, p2, pool);
        REQUIRE(c.action_delay >= 0.5F);
    }
}

TEST_CASE("inherit_from clamps libido_change_per_tick to at least 0.0001",
          "[animal][inherit-from][clamp]") {
    // Parents at 0.00005 each: mu = 0.00005, sigma = 0.00001. Without
    // clamping, nearly every draw would be < 0.0001F. With the clamp,
    // every draw is >= 0.0001F.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    const Genes p{/*action_delay=*/5.0F,
                  /*energy_threshold=*/0.5F,
                  /*thirst_threshold=*/0.5F,
                  /*libido_threshold=*/0.5F,
                  /*libido_change_per_tick=*/0.00005F,
                  /*restlessness=*/0.5F};

    for (int i = 0; i < 1000; ++i) {
        const Genes c = Animal::inherit_from(p, p, pool);
        REQUIRE(c.libido_change_per_tick >= 0.0001F);
    }
}

TEST_CASE("inherit_from clamps thresholds and restlessness to [0, 1]",
          "[animal][inherit-from][clamp]") {
    // Parents at 0.99 each: mu = 0.99, sigma = 0.198. Normal tail means
    // a significant fraction of unclamped draws exceed 1.0F. The clamp
    // must catch both ends on every field. require_clamped also checks
    // the min-side clamps on action_delay / libido_change_per_tick; those
    // are easy here (parents already above the floors) but the redundant
    // coverage is harmless.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    const Genes p{/*action_delay=*/5.0F,
                  /*energy_threshold=*/0.99F,
                  /*thirst_threshold=*/0.99F,
                  /*libido_threshold=*/0.99F,
                  /*libido_change_per_tick=*/0.08F,
                  /*restlessness=*/0.99F};

    for (int i = 0; i < 1000; ++i) {
        require_clamped(Animal::inherit_from(p, p, pool));
    }
}

TEST_CASE("inherit_from is deterministic under a fixed RNG seed",
          "[animal][inherit-from][determinism]") {
    // Two separate Rng(42) instances must produce bit-identical child
    // genes for any fixed parents. Pins reproducibility for downstream
    // tests that depend on fixed-seed outputs.
    Rng rng_a(42);
    Rng rng_b(42);
    ThreadLocalRng pool_a(rng_a, 1);
    ThreadLocalRng pool_b(rng_b, 1);
    const Genes p1{5.0F, 0.3F, 0.6F, 0.4F, 0.08F, 0.2F};
    const Genes p2{7.0F, 0.5F, 0.4F, 0.6F, 0.10F, 0.4F};

    const Genes c_a = Animal::inherit_from(p1, p2, pool_a);
    const Genes c_b = Animal::inherit_from(p1, p2, pool_b);

    REQUIRE(c_a.action_delay == c_b.action_delay);
    REQUIRE(c_a.energy_threshold == c_b.energy_threshold);
    REQUIRE(c_a.thirst_threshold == c_b.thirst_threshold);
    REQUIRE(c_a.libido_threshold == c_b.libido_threshold);
    REQUIRE(c_a.libido_change_per_tick == c_b.libido_change_per_tick);
    REQUIRE(c_a.restlessness == c_b.restlessness);
}

// --- mated_this_tick_ / apply_mating (brief §2.4) ---------------------------

namespace {
/// Promotes Animal::apply_mating and Animal::clear_mated_flag from protected
/// to public so tests can drive them directly. Best way to test
/// protected methods without widening the public API.
class RabbitTestHarness : public Rabbit {
   public:
    using Animal::apply_mating;
    using Animal::clear_mated_flag;
    using Rabbit::Rabbit;
};
}  // namespace

TEST_CASE("mated_this_tick defaults to false on a fresh rabbit", "[animal][mated-this-tick]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Rabbit r(grid, pool, births, genes_allowing_libido_growth(), coords(0, 0), 1.0F, 0.0F, 0.0F, 0);

    REQUIRE(r.mated_this_tick() == false);
}

TEST_CASE("clear_mated_flag resets the flag after apply_mating sets it",
          "[animal][mated-this-tick]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    RabbitTestHarness r(grid, pool, births, genes_allowing_libido_growth(), coords(0, 0), 1.0F,
                        0.0F, 0.0F, 0);

    r.apply_mating();
    REQUIRE(r.mated_this_tick() == true);

    r.clear_mated_flag();
    REQUIRE(r.mated_this_tick() == false);
}

TEST_CASE("apply_mating drains energy by 0.4, zeroes libido, sets mated flag",
          "[animal][apply-mating]") {
    // Brief §2.4: "Both parent animals' energy reduced by a fixed value of 0.4
    // and "the libido of both rabbits is reduced to 0 and cease to be
    // libidinous".
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    RabbitTestHarness r(grid, pool, births, genes_allowing_libido_growth(), coords(0, 0), 1.0F,
                        0.0F, 0.8F, 0);

    r.apply_mating();

    REQUIRE_THAT(r.energy(), WithinAbs(0.6F, 1e-6));
    REQUIRE(r.libido() == 0.0F);
    REQUIRE(r.mated_this_tick() == true);
}

// --- Animal::interact epilogue resets wait_time (brief p.12) ----------------

TEST_CASE("interact resets wait_time for an Idle rabbit", "[animal][wait-time-reset]") {
    // Brief p.12: "Once the wait time is zero, an action will be
    // performed, and the wait time will be reset to the action delay
    // (converted to an integer) for that animal." Applies to every
    // non-Dead state including Idle (staying still counts as an action).
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes g = idle_genes(/*restlessness=*/0.0F);
    g.action_delay = 5.0F;
    Rabbit r(grid, pool, births, g, coords(2, 2), 0.9F, 0.1F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Idle);
    r.move();
    r.interact();

    REQUIRE(r.wait_time() == 5);
}

TEST_CASE("interact resets wait_time for a Hungry rabbit", "[animal][wait-time-reset]") {
    // Inline Genes matching TestRabbit.cpp's hungry_genes(): energy_threshold
    // high so starting energy 0.2 triggers Hungry; thresholds for other
    // states safely out of reach.
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes g{/*action_delay=*/7.0F,
            /*energy_threshold=*/0.5F,
            /*thirst_threshold=*/0.9F,
            /*libido_threshold=*/0.99F,
            /*libido_change_per_tick=*/0.0F,
            /*restlessness=*/1.0F};
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    Rabbit r(grid, pool, births, g, coords(2, 2), /*energy=*/0.2F, 0.0F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Hungry);
    r.move();
    r.interact();

    REQUIRE(r.wait_time() == 7);
}

TEST_CASE("interact resets wait_time for a Thirsty rabbit", "[animal][wait-time-reset]") {
    // Inline Genes matching TestRabbit.cpp's thirsty_genes(): thirst_threshold
    // low so starting thirst 0.5 triggers Thirsty.
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes g{/*action_delay=*/3.0F,
            /*energy_threshold=*/0.1F,
            /*thirst_threshold=*/0.4F,
            /*libido_threshold=*/0.99F,
            /*libido_change_per_tick=*/0.0F,
            /*restlessness=*/1.0F};
    grid.setLandTypeAt(coords(2, 3), LandType::Water);
    Rabbit r(grid, pool, births, g, coords(2, 2), 0.9F, 0.5F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Thirsty);
    r.move();
    r.interact();

    REQUIRE(r.wait_time() == 3);
}

TEST_CASE("interact does not reset wait_time for a Dead rabbit", "[animal][wait-time-reset]") {
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = make_rabbit(grid, pool, births, genes_allowing_libido_growth(), /*energy=*/0.0005F,
                         0.0F, 0.0F, 0);

    r.update();  // drives Dead through energy <= 0
    REQUIRE(r.state() == Animal::State::Dead);

    r.interact();

    // Dead rabbit's wait_time stays at whatever update() left it (here
    // already 0 since start wait_time was 0 and update clamps at 0).
    REQUIRE(r.wait_time() == 0);
}
