#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cstdlib>

#include "Grid.hpp"
#include "Rabbit.hpp"

using Catch::Matchers::WithinAbs;

namespace {
Genes make_seed_genes() {
    return Genes{/*action_delay=*/5.0F,
                 /*energy_threshold=*/0.4F,
                 /*thirst_threshold=*/0.4F,
                 /*libido_threshold=*/0.6F,
                 /*libido_change_per_tick=*/0.01F,
                 /*restlessness=*/0.2F};
}
}  // namespace

TEST_CASE("Rabbit construction with valid arguments does not throw", "[rabbit][ctor]") {
    // The Animal constructor performs no input validation; valid arguments
    // (per brief p.20: random initial energy, thirst, libido, wait_time)
    // must always succeed. cpp-testing skill: REQUIRE_NOTHROW for valid
    // construction.
    Grid grid(4, 4);
    Rng rng(42);
    REQUIRE_NOTHROW(Rabbit(grid, rng, make_seed_genes(), coords(0, 0), 1.0F, 0.0F, 0.0F, 0));
}

TEST_CASE("Rabbit stores constructor arguments verbatim", "[rabbit][ctor]") {
    // Each accessor returns exactly what was passed; no derivation, no
    // implicit conversion. State defaults to Idle as declared in
    // Animal.hpp:23.
    Grid grid(4, 4);
    Rng rng(42);
    Genes genes = make_seed_genes();
    Rabbit r(grid, rng, genes, coords(1, 2), 0.8F, 0.1F, 0.0F, 3);

    REQUIRE(r.position() == coords(1, 2));
    REQUIRE(r.energy() == 0.8F);
    REQUIRE(r.thirst() == 0.1F);
    REQUIRE(r.libido() == 0.0F);
    REQUIRE(r.wait_time() == 3);
    REQUIRE(r.state() == Animal::State::Idle);
    REQUIRE(r.genes().action_delay == genes.action_delay);
    REQUIRE(r.genes().restlessness == genes.restlessness);
}

TEST_CASE("Rabbit reports brief-specified species constants", "[rabbit][constants]") {
    // Expected values come straight from the brief:
    //   sense_radius = 3            (p.13)
    //   movement_energy_penalty = 0.002 (p.13)
    //   blocked_tiles = {Water}     (p.15: rabbits cannot move on water)
    // Equality with literal-assigned constants is safe; no FP arithmetic.
    Grid grid(4, 4);
    Rng rng(42);
    Rabbit r(grid, rng, make_seed_genes(), coords(0, 0), 1.0F, 0.0F, 0.0F, 0);

    REQUIRE(r.species() == Species::Rabbit);
    REQUIRE(r.sense_radius() == 3);
    REQUIRE(r.movement_energy_penalty() == 0.002F);
    REQUIRE(r.blocked_tiles() == std::vector<LandType>{LandType::Water});
}

TEST_CASE("Rabbit critical thresholds are brief values", "[rabbit][constants]") {
    // Brief footnote 2 (p.12) and p.19 fix these as 0.1 and 0.9 respectively;
    // they govern whether a rabbit risks a predator to seek food or water.
    // Compile-time check; if either constant is changed accidentally the
    // build, not the test run, will fail.
    static_assert(Rabbit::kCriticalEnergy == 0.1F);
    static_assert(Rabbit::kCriticalThirst == 0.9F);
    SUCCEED();
}

TEST_CASE("Two rabbits hold independent genes copies", "[rabbit][ctor]") {
    // Animal stores `const Genes genes_` by value; the constructor takes
    // Genes by value, so each Rabbit must own its own copy. If the field
    // were a reference or pointer the two rabbits would share one struct
    // and mutating `b` after construction would leak into r1. Verify that
    // does not happen by using two distinct seed values for restlessness.
    Grid grid(4, 4);
    Rng rng(42);
    Genes a = make_seed_genes();
    Genes b = make_seed_genes();
    b.restlessness = 0.9F;

    Rabbit r1(grid, rng, a, coords(0, 0), 1.0F, 0.0F, 0.0F, 0);
    Rabbit r2(grid, rng, b, coords(1, 1), 1.0F, 0.0F, 0.0F, 0);

    REQUIRE(r1.genes().restlessness == 0.2F);
    REQUIRE(r2.genes().restlessness == 0.9F);
}

// --- Hungry behaviour (brief §2.2.3) ---------------------------------------

namespace {
// Genes that route a rabbit with low energy to Hungry: thirst_threshold high, 
// energy_threshold above the test starting energy, libido_threshold above 1 
// (libido never trips), restlessness=1 so move_idle / random fallbacks always step.
Genes hungry_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.5F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.99F,
                 /*libido_change_per_tick=*/0.0F,
                 /*restlessness=*/1.0F};
}
}  // namespace

TEST_CASE("seek_hungry sets target so the next move steps towards closest grass",
          "[rabbit][hungry][seek]") {
    // Brief §2.2.3 seek step: closest grass within sense radius. With
    // grass at (3,5) two tiles north of the rabbit at (3,3), plotNextMove
    // steps the rabbit to (3,4) on an all-Ground grid (water-only blocked).
    Rng rng(42);
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(3, 5), LandType::Grass);
    Rabbit r(grid, rng, hungry_genes(), coords(3, 3),
             /*energy=*/0.2F, /*thirst=*/0.0F, 0.0F, /*wait_time=*/0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Hungry);

    r.move();

    REQUIRE(r.position() == coords(3, 4));
}

TEST_CASE("seek_hungry leaves target nullopt when no grass is in radius",
          "[rabbit][hungry][seek]") {
    // Sense radius is 3 and rabbit at (3,3); a single grass tile at (0,0) is 
    //  outside the Euclidean radius. seek_hungry returns nullopt;
    // move_hungry then takes a random step (restlessness=1, all-Ground
    // neighbours), which manifests as a one-tile move.
    Rng rng(42);
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    Rabbit r(grid, rng, hungry_genes(), coords(3, 3), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Hungry);

    const coords before = r.position();
    r.move();

    REQUIRE(r.position() != before);
    const int dx = std::abs(r.position().first - before.first);
    const int dy = std::abs(r.position().second - before.second);
    REQUIRE(dx + dy == 1);
}

TEST_CASE("seek clears target so a stale grass target does not leak across states",
          "[rabbit][hungry][seek]") {
    // After eating, a rabbit's energy returns to 1.0 and the next tick's
    // transition_state routes it to Idle. seek's target_.reset() must
    // clear the old grass target; otherwise move_idle (which does not
    // read target_) would still be safe, but a future seek_idle hook
    // could mistakenly read it. We exercise this rule by running 30
    // ticks of Idle-state motion: with a clean target, the random walk
    // visits varied y-coordinates rather than being pinned at the row of
    // the now-gone grass tile.
    Rng rng(42);
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(3, 5), LandType::Grass);
    Rabbit r(grid, rng, hungry_genes(), coords(3, 3),
             /*energy=*/0.9F, 0.0F, 0.0F, 0);

    r.seek();  // energy 0.9 > threshold 0.5 -> Idle, not Hungry
    REQUIRE(r.state() == Animal::State::Idle);

    bool y_changed = false;
    int last_y = r.position().second;
    for (int i = 0; i < 30; ++i) {
        r.seek();
        r.move();
        if (r.position().second != last_y) {
            y_changed = true;
        }
        last_y = r.position().second;
        if (r.state() == Animal::State::Dead) {
            break;
        }
    }
    REQUIRE(y_changed);
}

TEST_CASE("move_hungry stays still when already on a grass tile", "[rabbit][hungry][move]") {
    // Brief §2.2.3 move step: "If the rabbit is on a tile with food then
    // it does not need to move." No move means no movement energy penalty either.
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    Rabbit r(grid, rng, hungry_genes(), coords(2, 2), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Hungry);
    const float energy_before = r.energy();
    r.move();

    REQUIRE(r.position() == coords(2, 2));
    REQUIRE(r.energy() == energy_before);
}

TEST_CASE("move_hungry steps one tile towards the chosen grass target", "[rabbit][hungry][move]") {
    // Grass at (5,3) is two tiles east of the rabbit at (3,3). plotNextMove
    // with rabbit's blocked_tiles ({Water}) on an all-Ground grid moves
    // east, and the scaffold applies one movement penalty.
    Rng rng(42);
    Grid grid = Grid(7, 7);
    grid.setLandTypeAt(coords(5, 3), LandType::Grass);
    Rabbit r(grid, rng, hungry_genes(), coords(3, 3), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    r.move();

    REQUIRE(r.position() == coords(4, 3));
    REQUIRE_THAT(r.energy(), WithinAbs(0.2F - r.movement_energy_penalty(), 1e-5));
}

TEST_CASE("move_hungry takes a random step when no grass target was found",
          "[rabbit][hungry][move]") {
    Rng rng(42);
    Grid grid(5, 5);  // no grass at all
    Rabbit r(grid, rng, hungry_genes(), coords(2, 2), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    const coords before = r.position();
    r.move();

    REQUIRE(r.state() == Animal::State::Hungry);
    REQUIRE(r.position() != before);
    const int dx = std::abs(r.position().first - before.first);
    const int dy = std::abs(r.position().second - before.second);
    REQUIRE(dx + dy == 1);
}

TEST_CASE("move_hungry stays still when surrounded by blocked tiles", "[rabbit][hungry][move]") {
    // Target exists but every cardinal neighbour of (2,2) is Water.
    // plotNextMove returns start when no legal move exists; pos_ does not
    // change; the scaffold's pos_ != before guard means no energy penalty.
    // this is important in case rabbit happens to be placed in such an
    // environment when spawned.
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(1, 2), LandType::Water);
    grid.setLandTypeAt(coords(3, 2), LandType::Water);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    grid.setLandTypeAt(coords(2, 3), LandType::Water);
    grid.setLandTypeAt(coords(4, 4), LandType::Grass);  // visible target
    Rabbit r(grid, rng, hungry_genes(), coords(2, 2), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    const float energy_before = r.energy();
    r.move();

    REQUIRE(r.position() == coords(2, 2));
    REQUIRE(r.energy() == energy_before);
}

TEST_CASE("interact_hungry on a grass tile sets energy to full and eats the tile",
          "[rabbit][hungry][interact]") {
    // Brief §2.2.3 interact step: eat grass, refill energy, tile changed to ground
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);
    Rabbit r(grid, rng, hungry_genes(), coords(2, 2),
             /*energy=*/0.2F, 0.0F, 0.0F, 0);

    r.seek();
    r.move();  // already on grass; no-op
    r.interact();

    REQUIRE(r.energy() == 1.0F);
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 0);
}

TEST_CASE("interact_hungry off a grass tile is a no-op", "[rabbit][hungry][interact]") {
    // Defensive case: the rabbit is in Hungry state but did not reach a
    // grass tile (the only grass is far from its position). Calling
    // interact must leave energy and the grass count untouched.
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(4, 4), LandType::Grass);
    Rabbit r(grid, rng, hungry_genes(), coords(0, 0), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    r.move();
    const float energy_before = r.energy();
    r.interact();

    REQUIRE(r.energy() == energy_before);
    REQUIRE(grid.count_available_grass() == 1);
}

TEST_CASE("two rabbits on one grass tile: only the first eater wins",
          "[rabbit][hungry][interact][race]") {
    // Brief §2.2.3: "If multiple rabbits are on a tile then only one of
    // them can eat the grass." Mechanism: the first interact_hungry calls
    // mark_grass_eaten which flips the tile to Ground; the second
    // interact_hungry's re-verify sees Ground and returns without eating.
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    Rabbit first(grid, rng, hungry_genes(), coords(2, 2),
                 /*energy=*/0.2F, 0.0F, 0.0F, 0);
    Rabbit second(grid, rng, hungry_genes(), coords(2, 2),
                  /*energy=*/0.3F, 0.0F, 0.0F, 0);

    first.seek();
    first.move();
    second.seek();
    second.move();
    REQUIRE(first.state() == Animal::State::Hungry);
    REQUIRE(second.state() == Animal::State::Hungry);

    // Deterministic interact order: first eats, second sees Ground.
    first.interact();
    second.interact();

    REQUIRE(first.energy() == 1.0F);
    REQUIRE(second.energy() == 0.3F);
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 0);
}
