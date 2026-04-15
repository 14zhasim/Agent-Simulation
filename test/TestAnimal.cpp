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
        REQUIRE(r.is_ready()); // wait time = 0, so is_ready() should be true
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
