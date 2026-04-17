#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cstdlib>

#include "Fox.hpp"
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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    REQUIRE_NOTHROW(
        Rabbit(grid, pool, births, make_seed_genes(), coords(0, 0), 1.0F, 0.0F, 0.0F, 0));
}

TEST_CASE("Rabbit stores constructor arguments verbatim", "[rabbit][ctor]") {
    // Each accessor returns exactly what was passed; no derivation, no
    // implicit conversion. State defaults to Idle as declared in
    // Animal.hpp:23.
    Grid grid(4, 4);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes genes = make_seed_genes();
    Rabbit r(grid, pool, births, genes, coords(1, 2), 0.8F, 0.1F, 0.0F, 3);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Rabbit r(grid, pool, births, make_seed_genes(), coords(0, 0), 1.0F, 0.0F, 0.0F, 0);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Genes a = make_seed_genes();
    Genes b = make_seed_genes();
    b.restlessness = 0.9F;

    Rabbit r1(grid, pool, births, a, coords(0, 0), 1.0F, 0.0F, 0.0F, 0);
    Rabbit r2(grid, pool, births, b, coords(1, 1), 1.0F, 0.0F, 0.0F, 0);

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

// Genes that route a rabbit with elevated thirst to Thirsty:
// thirst_threshold = 0.4 so a start thirst of 0.5 trips Thirsty;
// energy_threshold low so Hungry never fires (belt-and-braces, though
// Thirsty outranks Hungry in transition_state anyway); libido_threshold
// above 1 so Libidinous never fires; restlessness = 1 to match the
// hungry_genes convention (irrelevant to Thirsty behaviour).
Genes thirsty_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.4F,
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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(3, 5), LandType::Grass);
    Rabbit r(grid, pool, births, hungry_genes(), coords(3, 3),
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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    Rabbit r(grid, pool, births, hungry_genes(), coords(3, 3), 0.2F, 0.0F, 0.0F, 0);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(3, 5), LandType::Grass);
    Rabbit r(grid, pool, births, hungry_genes(), coords(3, 3),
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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    Rabbit r(grid, pool, births, hungry_genes(), coords(2, 2), 0.2F, 0.0F, 0.0F, 0);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid = Grid(7, 7);
    grid.setLandTypeAt(coords(5, 3), LandType::Grass);
    Rabbit r(grid, pool, births, hungry_genes(), coords(3, 3), 0.2F, 0.0F, 0.0F, 0);

    r.seek();
    r.move();

    REQUIRE(r.position() == coords(4, 3));
    REQUIRE_THAT(r.energy(), WithinAbs(0.2F - r.movement_energy_penalty(), 1e-5));
}

TEST_CASE("move_hungry takes a random step when no grass target was found",
          "[rabbit][hungry][move]") {
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);  // no grass at all
    Rabbit r(grid, pool, births, hungry_genes(), coords(2, 2), 0.2F, 0.0F, 0.0F, 0);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(1, 2), LandType::Water);
    grid.setLandTypeAt(coords(3, 2), LandType::Water);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    grid.setLandTypeAt(coords(2, 3), LandType::Water);
    grid.setLandTypeAt(coords(4, 4), LandType::Grass);  // visible target
    Rabbit r(grid, pool, births, hungry_genes(), coords(2, 2), 0.2F, 0.0F, 0.0F, 0);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);
    Rabbit r(grid, pool, births, hungry_genes(), coords(2, 2),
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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(4, 4), LandType::Grass);
    Rabbit r(grid, pool, births, hungry_genes(), coords(0, 0), 0.2F, 0.0F, 0.0F, 0);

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
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    Rabbit first(grid, pool, births, hungry_genes(), coords(2, 2),
                 /*energy=*/0.2F, 0.0F, 0.0F, 0);
    Rabbit second(grid, pool, births, hungry_genes(), coords(2, 2),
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

TEST_CASE("seek_thirsty sets target so the next move steps towards closest water",
          "[rabbit][thirsty][seek]") {
    // Brief §2.2.4 seek step: closest water within sense radius. Water at
    // (3, 5) is 2 tiles north of the rabbit at (3, 3); plotNextMove with
    // rabbit's blocked_tiles ({Water}) steps the rabbit north by one.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(3, 5), LandType::Water);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(3, 3),
             /*energy=*/0.8F, /*thirst=*/0.5F, 0.0F, /*wait_time=*/0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Thirsty);

    r.move();

    REQUIRE(r.position() == coords(3, 4));
}

TEST_CASE("seek_thirsty leaves target nullopt when no water is in radius",
          "[rabbit][thirsty][seek]") {
    // Sense radius is 3 and rabbit at (3, 3); a single water tile at
    // (6, 6) sits outside the Euclidean radius. seek_thirsty results in
    // nullopt; move_thirsty's nullopt branch falls back to
    // take_random_step, which manifests as a one-tile cardinal move.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(6, 6), LandType::Water);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(3, 3), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Thirsty);

    const coords before = r.position();
    r.move();

    REQUIRE(r.position() != before);
    const int dx = std::abs(r.position().first - before.first);
    const int dy = std::abs(r.position().second - before.second);
    REQUIRE(dx + dy == 1);
}

TEST_CASE("move_thirsty stays still when already cardinally adjacent to water",
          "[rabbit][thirsty][move]") {
    // Brief §2.2.4: "If it is already adjacent to a water tile then it
    // does not need to move." No move means no movement energy penalty.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 3), LandType::Water);  // one tile north
    Rabbit r(grid, pool, births, thirsty_genes(), coords(2, 2), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    REQUIRE(r.state() == Animal::State::Thirsty);
    const float energy_before = r.energy();
    r.move();

    REQUIRE(r.position() == coords(2, 2));
    REQUIRE(r.energy() == energy_before);
}

TEST_CASE("move_thirsty steps one tile towards the chosen water target",
          "[rabbit][thirsty][move]") {
    // Water at (3, 5) is 2 tiles north of the rabbit at (3, 3). The
    // rabbit must step north once and pay one movement penalty.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(7, 7);
    grid.setLandTypeAt(coords(3, 5), LandType::Water);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(3, 3), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    r.move();

    REQUIRE(r.position() == coords(3, 4));
    REQUIRE_THAT(r.energy(), WithinAbs(0.8F - r.movement_energy_penalty(), 1e-5));
}

TEST_CASE("move_thirsty takes a random step when no water target was found",
          "[rabbit][thirsty][move]") {
    // No water at all on the grid; target is nullopt; random-step fallback
    // produces a one-tile cardinal move from (2, 2).
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(2, 2), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    const coords before = r.position();
    r.move();

    REQUIRE(r.state() == Animal::State::Thirsty);
    REQUIRE(r.position() != before);
    const int dx = std::abs(r.position().first - before.first);
    const int dy = std::abs(r.position().second - before.second);
    REQUIRE(dx + dy == 1);
}

TEST_CASE("interact_thirsty sets thirst to zero when adjacent to water",
          "[rabbit][thirsty][interact]") {
    // Brief §2.2.4: drink and reset thirst. Rabbit starts adjacent to
    // the water at (2, 3); move_thirsty's adjacency guard keeps the
    // rabbit put; interact_thirsty zeroes thirst.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 3), LandType::Water);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(2, 2), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    r.move();
    r.interact();

    REQUIRE(r.thirst() == 0.0F);
}

TEST_CASE("interact_thirsty is a no-op when not adjacent to water", "[rabbit][thirsty][interact]") {
    // Defensive case: Thirsty rabbit with no reachable water. move_thirsty
    // takes a random step; interact_thirsty is called but must leave
    // thirst unchanged because the rabbit is not adjacent to
    // any water tile.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(2, 2), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    r.move();
    const float thirst_before = r.thirst();
    r.interact();

    REQUIRE(r.thirst() == thirst_before);
}

TEST_CASE("interact_thirsty does not consume the water tile", "[rabbit][thirsty][interact]") {
    // Brief §2.2.4: "Unlike food tiles, water is not considered a finite
    // resource, and does not get used up when an animal drinks from it."
    // After the rabbit drinks, the water tile must remain Water on the Grid.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 3), LandType::Water);
    Rabbit r(grid, pool, births, thirsty_genes(), coords(2, 2), 0.8F, 0.5F, 0.0F, 0);

    r.seek();
    r.move();
    r.interact();

    REQUIRE(r.thirst() == 0.0F);
    REQUIRE(grid.getLandTypeAt(coords(2, 3)) == LandType::Water);
}

// --- Libidinous behaviour (brief §2.4) --------------------------------------

namespace {
Genes libidinous_genes_rabbit() {
    return Genes{/*action_delay=*/5.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.5F,
                 /*libido_change_per_tick=*/0.01F,
                 /*restlessness=*/1.0F};
}
}  // namespace

TEST_CASE("seek_libidinous finds a libidinous partner and move steps towards it",
          "[rabbit][libidinous][seek]") {
    // Two libidinous rabbits 2 tiles apart. The caller's seek routes to
    // Libidinous; its move_libidinous's plotNextMove should step one tile
    // toward the partner.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(7, 7);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                           coords(3, 3), 1.0F, 0.0F, 1.0F, 0);
    auto partner = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                            coords(3, 5), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(3, 3), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(3, 5), std::weak_ptr<Animal>(partner));
    partner->seek();  // partner state -> Libidinous

    caller->seek();
    REQUIRE(caller->state() == Animal::State::Libidinous);
    caller->move();

    REQUIRE(caller->position() == coords(3, 4));
}

TEST_CASE("seek_libidinous leaves target empty when no partner exists",
          "[rabbit][libidinous][seek]") {
    // Single libidinous rabbit: nullopt target; move takes one random step.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(7, 7);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                           coords(3, 3), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(3, 3), std::weak_ptr<Animal>(caller));

    caller->seek();
    REQUIRE(caller->state() == Animal::State::Libidinous);
    const coords before = caller->position();
    caller->move();

    REQUIRE(caller->position() != before);
    const int dx = std::abs(caller->position().first - before.first);
    const int dy = std::abs(caller->position().second - before.second);
    REQUIRE(dx + dy == 1);
}

TEST_CASE("seek_libidinous ignores a non-libidinous same-cell rabbit",
          "[rabbit][libidinous][seek]") {
    // One libidinous caller, one Hungry rabbit at the same cell. Helper
    // filters the non-libidinous one; no partner found -> random step.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(5, 5);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    auto other = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(2, 2), 0.2F,
                                          0.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(other));
    other->seek();  // -> Hungry

    caller->seek();
    REQUIRE(caller->state() == Animal::State::Libidinous);
    const coords before = caller->position();
    caller->move();

    // Random-step fallback: one cardinal move.
    REQUIRE(caller->position() != before);
    const int dx = std::abs(caller->position().first - before.first);
    const int dy = std::abs(caller->position().second - before.second);
    REQUIRE(dx + dy == 1);
}

TEST_CASE("move_libidinous steps one tile towards partner, paying one penalty",
          "[rabbit][libidinous][move]") {
    // Partner 2 tiles east; plotNextMove steps east; Animal::move applies
    // one movement_energy_penalty debit.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(7, 7);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                           coords(3, 3), 1.0F, 0.0F, 1.0F, 0);
    auto partner = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                            coords(5, 3), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(3, 3), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(5, 3), std::weak_ptr<Animal>(partner));
    partner->seek();
    caller->seek();

    const float energy_before = caller->energy();
    caller->move();

    REQUIRE(caller->position() == coords(4, 3));
    REQUIRE_THAT(caller->energy(),
                 WithinAbs(energy_before - caller->movement_energy_penalty(), 1e-5));
}

TEST_CASE("move_libidinous stays still when already on partner's cell",
          "[rabbit][libidinous][move]") {
    // Brief §2.4: "If the rabbit already occupies the target tile it can
    // remain still." No movement, no penalty.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(5, 5);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    auto partner = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                            coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(partner));
    partner->seek();
    caller->seek();

    const float energy_before = caller->energy();
    caller->move();

    REQUIRE(caller->position() == coords(2, 2));
    REQUIRE(caller->energy() == energy_before);
}

TEST_CASE("interact_libidinous spawns one newborn and drains both parents",
          "[rabbit][libidinous][interact]") {
    // Brief §2.4 interact: two libidinous rabbits same cell -> one newborn
    // pushed to the births buffer, both parents -0.4 energy, libido 0,
    // mated_this_tick true. Newborn energy = 0.6, transient state
    // deterministic (thirst=0, libido=0, wait_time=lround(action_delay)).
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(5, 5);
    std::vector<std::shared_ptr<Animal>> births;
    auto a = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(), coords(2, 2),
                                      1.0F, 0.0F, 1.0F, 0);
    auto b = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(), coords(2, 2),
                                      1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(a));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(b));
    a->seek();
    b->seek();

    a->interact();  // a mates with b

    REQUIRE(births.size() == 1);
    const auto& child = births.front();
    REQUIRE(child->position() == coords(2, 2));
    REQUIRE_THAT(child->energy(), WithinAbs(0.6F, 1e-6));
    REQUIRE(child->thirst() == 0.0F);
    REQUIRE(child->libido() == 0.0F);
    REQUIRE(child->species() == Species::Rabbit);

    REQUIRE_THAT(a->energy(), WithinAbs(0.6F, 1e-6));
    REQUIRE(a->libido() == 0.0F);
    REQUIRE(a->mated_this_tick() == true);
    REQUIRE_THAT(b->energy(), WithinAbs(0.6F, 1e-6));
    REQUIRE(b->libido() == 0.0F);
    REQUIRE(b->mated_this_tick() == true);
}

TEST_CASE("interact_libidinous is a no-op when already mated this tick",
          "[rabbit][libidinous][interact]") {
    // b's interact runs second; mated_this_tick set by a's interact blocks
    // b from attempting to mate again. births stays size 1.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(5, 5);
    std::vector<std::shared_ptr<Animal>> births;
    auto a = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(), coords(2, 2),
                                      1.0F, 0.0F, 1.0F, 0);
    auto b = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(), coords(2, 2),
                                      1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(a));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(b));
    a->seek();
    b->seek();

    a->interact();  // a mates with b, both flagged
    b->interact();  // flag guard prevents a second birth

    REQUIRE(births.size() == 1);
}

TEST_CASE("four libidinous rabbits on one cell produce two newborns",
          "[rabbit][libidinous][interact]") {
    // Multi-candidate case from the design doc. The first two mate; the
    // third's lookup skips both mated partners and pairs with the fourth.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    Grid grid(5, 5);
    std::vector<std::shared_ptr<Animal>> births;
    std::vector<std::shared_ptr<Rabbit>> rabbits;
    for (int i = 0; i < 4; ++i) {
        auto r = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_rabbit(),
                                          coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
        rabbits.push_back(r);
        grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));
    }
    for (auto& r : rabbits) {
        r->seek();
    }

    for (auto& r : rabbits) {
        r->interact();
    }

    REQUIRE(births.size() == 2);
}

// ============================================================
// Rabbit Scared state (brief §3.3)
// ============================================================

namespace {

/// Genes that keep gene-driven transitions quiet: high thirst/energy
/// thresholds mean a rabbit with mid-range transients is Idle under
/// the base chain. Scared routing then depends entirely on predator
/// presence and critical thresholds, which is what the tests below
/// exercise.
Genes scared_test_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.0F,
                 /*thirst_threshold=*/0.99F,
                 /*libido_threshold=*/0.99F,
                 /*libido_change_per_tick=*/0.0F,
                 /*restlessness=*/0.0F};
}

}  // namespace

TEST_CASE("Rabbit::transition_state routes to Scared when fox is in radius",
          "[rabbit][scared][transition-state]") {
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(5, 5), 0.5F,
                                      0.5F, 0.0F, 0);
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(6, 5), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(6, 5), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Scared);
}

TEST_CASE("Rabbit::transition_state falls through to base chain with no predator",
          "[rabbit][scared][transition-state]") {
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(5, 5), 0.5F,
                                      0.5F, 0.0F, 0);
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(r));

    r->seek();
    // With scared_test_genes, mid-range transients make all three
    // gene-driven branches fail and the chain falls through to Idle.
    REQUIRE(r->state() == Animal::State::Idle);
}

TEST_CASE("Critical thirst overrides Scared (brief p.19)",
          "[rabbit][scared][transition-state]") {
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    // thirst 0.95 is above kCriticalThirst (0.9); predator in radius.
    // The rabbit risks the predator to seek water, so state is
    // Thirsty not Scared.
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(5, 5), 0.8F,
                                      0.95F, 0.0F, 0);
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(6, 5), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(6, 5), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Thirsty);
}

TEST_CASE("Critical energy overrides Scared (brief p.19)",
          "[rabbit][scared][transition-state]") {
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    // energy 0.05 is below kCriticalEnergy (0.1), thirst not critical;
    // predator in radius. Rabbit risks predator to seek food.
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(5, 5), 0.05F,
                                      0.5F, 0.0F, 0);
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(6, 5), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(6, 5), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Hungry);
}

TEST_CASE("Both critical thresholds with predator: thirst wins",
          "[rabbit][scared][transition-state]") {
    // Matches the base chain - check thirst before hunger
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(5, 5), 0.05F,
                                      0.95F, 0.0F, 0);
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(6, 5), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(6, 5), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Thirsty);
}

TEST_CASE("Dead thirst/energy short-circuits transition_state",
          "[rabbit][scared][transition-state]") {
    Grid grid(5, 5);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(2, 2), 0.5F,
                                      1.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));

    r->seek();
    REQUIRE(r->state() == Animal::State::Dead);
}

TEST_CASE("seek_scared stores the nearest Bush tile as target",
          "[rabbit][scared][seek-scared]") {
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    grid.setLandTypeAt(coords(5, 3), LandType::Bush);
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(3, 3), 0.5F,
                                      0.5F, 0.0F, 0);
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(4, 3), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(3, 3), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(4, 3), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Scared);

    // Bush target visible in the move step: rabbit steps east towards
    // the bush at (5, 3). Observing the step direction is how we
    // verify target_ without exposing it.
    const coords before = r->position();
    r->move();
    REQUIRE(r->position().first > before.first);
}

TEST_CASE("move_scared stays still when already on a Bush tile",
          "[rabbit][scared][move-scared]") {
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    grid.setLandTypeAt(coords(3, 3), LandType::Bush);
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(3, 3), 0.5F,
                                      0.5F, 0.0F, 0);
    // Fox on Ground so the rabbit's Scared state still fires (the
    // bush-filter only applies to fox-seeking-rabbit, not the reverse).
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(4, 3), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(3, 3), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(4, 3), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Scared);
    r->move();
    REQUIRE(r->position() == coords(3, 3));
}

TEST_CASE("move_scared flees from cached predator when no bush in radius",
          "[rabbit][scared][move-scared]") {
    // Open-field grid with no bushes. Predator to the east at (6, 3);
    // rabbit at (3, 3) flees towards the west or stays, never east.
    // Exercises the cache path: transition_state's search result is
    // reused in move_scared to avoid a second radius walk.
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r = std::make_shared<Rabbit>(grid, pool, births, scared_test_genes(), coords(3, 3), 0.5F,
                                      0.5F, 0.0F, 0);
    auto f = std::make_shared<Fox>(grid, pool, births, scared_test_genes(), coords(5, 3), 0.5F,
                                   0.5F, 0.0F, 0);
    grid.register_animal(coords(3, 3), std::weak_ptr<Animal>(r));
    grid.register_animal(coords(5, 3), std::weak_ptr<Animal>(f));

    r->seek();
    REQUIRE(r->state() == Animal::State::Scared);

    r->move();
    REQUIRE(r->position().first <= 3);  // never stepped east towards the fox
}
