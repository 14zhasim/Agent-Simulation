#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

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

Rabbit make_rabbit(Grid& grid, Rng& rng, Genes genes, float energy, float thirst, float libido,
                   int wait_time) {
    return {grid, rng, genes, coords(0, 0), energy, thirst, libido, wait_time};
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
    auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.5F, 0.5F, 0.0F, 3);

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
    Genes g = genes_allowing_libido_growth();
    g.thirst_threshold = 0.5F;
    auto r = make_rabbit(grid, rng, g, 0.9F, 0.5F, 0.0F, 1);

    r.update();

    // thirst_ becomes 0.501, above the threshold 0.5; strict < means no
    // growth.
    REQUIRE(r.libido() == 0.0F);
}

TEST_CASE("update does not grow libido when energy is at or below threshold",
          "[animal][update][libido]") {
    Grid grid(4, 4);
    Rng rng(42);
    Genes g = genes_allowing_libido_growth();
    g.energy_threshold = 0.5F;
    auto r = make_rabbit(grid, rng, g, 0.5F, 0.1F, 0.0F, 1);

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
    Genes g = genes_allowing_libido_growth();
    g.thirst_threshold = 0.501F;
    g.energy_threshold = 0.4995F;
    auto r = make_rabbit(grid, rng, g, 0.5F, 0.5F, 0.0F, 1);

    r.update();

    REQUIRE(r.libido() == 0.0F);
}

TEST_CASE("update does not underflow wait_time below zero", "[animal][update][wait_time]") {
    Grid grid(4, 4);
    Rng rng(42);
    auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.5F, 0.0F, 0.0F, 0);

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
    auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.9F, 0.0F, 0.0F, 100);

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
    auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.0005F, 0.0F, 0.0F, 1);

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
    auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 1.0F, 0.999F, 0.0F, 1);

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
    auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.0005F, 0.999F, 0.0F, 1);

    r.update();

    REQUIRE(r.state() == Animal::State::Dead);
}

// --- is_ready() ---------------------------------------------------------

TEST_CASE("is_ready truth table", "[animal][is_ready]") {
    Grid grid(4, 4);
    Rng rng(42);

    SECTION("wait_time=0, alive -> true") {
        auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 1.0F, 0.0F, 0.0F, 0);
        REQUIRE(r.is_ready());  // wait time = 0, so is_ready() should be true
    }
    SECTION("wait_time>0, alive -> false") {
        auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 1.0F, 0.0F, 0.0F, 2);
        REQUIRE_FALSE(r.is_ready());
    }
    SECTION("wait_time=0, dead -> false") {
        // Drive to Dead through update() to avoid a test-only setter.
        auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.0005F, 0.0F, 0.0F, 0);
        r.update();
        REQUIRE(r.state() == Animal::State::Dead);
        REQUIRE(r.wait_time() == 0);
        REQUIRE_FALSE(r.is_ready());
    }
    SECTION("wait_time>0, dead -> false") {
        auto r = make_rabbit(grid, rng, genes_allowing_libido_growth(), 0.0005F, 0.0F, 0.0F, 5);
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
    Grid grid(4, 4);
    auto r = make_rabbit(grid, rng, transition_genes(),
                         /*energy=*/0.0F, /*thirst=*/0.2F, /*libido=*/0.0F,
                         /*wait_time=*/0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Dead);
}

TEST_CASE("transition_state routes to Dead on dehydration", "[animal][transition_state]") {
    std::mt19937 rng(42);
    Grid grid(4, 4);
    auto r = make_rabbit(grid, rng, transition_genes(), 0.5F, /*thirst=*/1.0F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Dead);
}

TEST_CASE("transition_state routes to Thirsty above threshold", "[animal][transition_state]") {
    std::mt19937 rng(42);
    Grid grid(4, 4);
    // thirst 0.7 > threshold 0.6, energy 0.9 above its threshold: only
    // the Thirsty predicate fires.
    auto r = make_rabbit(grid, rng, transition_genes(), 0.9F, /*thirst=*/0.7F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Thirsty);
}

TEST_CASE("transition_state routes to Hungry below energy threshold",
          "[animal][transition_state]") {
    std::mt19937 rng(42);
    Grid grid(4, 4);
    // energy 0.2 < threshold 0.3, thirst 0.1 below its threshold: only
    // the Hungry predicate fires.
    auto r = make_rabbit(grid, rng, transition_genes(),
                         /*energy=*/0.2F, 0.1F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Hungry);
}

TEST_CASE("transition_state falls through to Idle when no trigger fires",
          "[animal][transition_state]") {
    std::mt19937 rng(42);
    Grid grid(4, 4);
    auto r = make_rabbit(grid, rng, transition_genes(), 0.9F, 0.1F, 0.0F, 0);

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
    Grid grid(4, 4);

    SECTION("thirst exactly at threshold is NOT Thirsty") {
        auto r =
            make_rabbit(grid, rng, transition_genes(), 0.9F, /*thirst == threshold*/ 0.6F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Idle);
    }

    SECTION("energy exactly at threshold is NOT Hungry") {
        auto r = make_rabbit(grid, rng, transition_genes(),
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
    Grid grid(4, 4);

    SECTION("energy exactly 0.0 is Dead") {
        auto r = make_rabbit(grid, rng, transition_genes(),
                             /*energy=*/0.0F, 0.2F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Dead);
    }

    SECTION("thirst exactly 1.0 is Dead") {
        auto r = make_rabbit(grid, rng, transition_genes(), 0.5F, /*thirst=*/1.0F, 0.0F, 0);
        r.seek();
        REQUIRE(r.state() == Animal::State::Dead);
    }
}

TEST_CASE("transition_state prefers Thirsty over Hungry when both trigger",
          "[animal][transition_state]") {
    // Priority check: both predicates fire (thirst 0.7 > 0.6, energy 0.2
    // < 0.3). Figure 3's top-to-bottom order makes Thirsty win.
    std::mt19937 rng(42);
    Grid grid(4, 4);
    auto r = make_rabbit(grid, rng, transition_genes(),
                         /*energy=*/0.2F, /*thirst=*/0.7F, 0.0F, 0);

    r.seek();

    REQUIRE(r.state() == Animal::State::Thirsty);
}

// --- Scaffold dispatch -----------------------------------------------------
// The state transition is covered above; these cases prove the scaffold
// switches route correctly and that Dead is a defensive no-op (arch §3.3).

TEST_CASE("scaffold methods are no-ops for a Dead animal", "[animal][scaffold]") {
    std::mt19937 rng(42);
    Grid grid(4, 4);
    // Starting energy = 0 transitions to Dead on the first seek.
    auto r = make_rabbit(grid, rng, transition_genes(),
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
    Grid grid(4, 4);
    auto r = make_rabbit(grid, rng, transition_genes(), 0.9F, 0.1F, 0.0F, 0);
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
    Grid grid(5, 5);  // all Ground, no blocked tiles anywhere.
    Rabbit r(grid, rng, idle_genes(/*restlessness=*/1.0F), coords(2, 2),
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
    Grid grid(5, 5);
    Rabbit r(grid, rng, idle_genes(0.0F), coords(2, 2), 0.9F, 0.1F, 0.0F, 0);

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
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(0, 1), LandType::Water);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    grid.setLandTypeAt(coords(1, 0), LandType::Water);
    grid.setLandTypeAt(coords(1, 2), LandType::Water);

    Rabbit r(grid, rng, idle_genes(1.0F), coords(1, 1), 0.9F, 0.1F, 0.0F, 0);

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
    Grid grid(10, 10);
    Rabbit r(grid, rng, idle_genes(1.0F), coords(5, 5), 0.9F, 0.1F, 0.0F, 0);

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
    // Rabbit starts with energy exactly equal to the movement penalty. A
    // single step consumes all of it: post-debit energy is 0.0, which
    // satisfies the <= 0 death condition. The scaffold must set Dead so
    // the same-tick interact() sees it through the Dead switch arm.
    std::mt19937 rng(42);
    Grid grid(5, 5);
    const float penalty = 0.002F;  // Rabbit's movement_energy_penalty()
    Rabbit r(grid, rng, idle_only_low_energy_genes(), coords(2, 2),
             /*energy=*/penalty, /*thirst=*/0.1F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Idle);

    r.move();

    REQUIRE(r.state() == Animal::State::Dead);
    REQUIRE(r.energy() <= 0.0F);
}

TEST_CASE("move does not mark Dead when post-move energy is still positive",
          "[animal][move][death]") {
    // Rabbit starts with energy one hair above the movement penalty. A
    // single step leaves energy just above zero; the <= 0 condition must
    // not fire. Ensures the check does not round tiny positive values
    // into false deaths.
    std::mt19937 rng(42);
    Grid grid(5, 5);
    const float penalty = 0.002F;
    Rabbit r(grid, rng, idle_only_low_energy_genes(), coords(2, 2),
             /*energy=*/penalty + 0.001F, 0.1F, 0.0F, 0);

    r.seek();
    r.move();

    REQUIRE(r.state() == Animal::State::Idle);
    REQUIRE(r.energy() > 0.0F);
}
