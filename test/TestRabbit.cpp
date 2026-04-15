#include <catch2/catch_test_macros.hpp>

#include "Grid.hpp"
#include "Rabbit.hpp"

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
