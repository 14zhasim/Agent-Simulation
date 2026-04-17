#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <random>
#include <vector>

#include "Animal.hpp"
#include "Fox.hpp"
#include "Genes.hpp"
#include "Grid.hpp"
#include "Rabbit.hpp"
#include "utils.hpp"

namespace {

/// Genes routing an animal with moderate transient state straight to
/// Hungry: energy_threshold high enough that mid-range energy reads
/// as hungry, thirst_threshold high enough that mid-range thirst does
/// not beat Hungry, libido_threshold high enough that Libidinous does
/// not fire.
Genes hungry_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.9F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.99F,
                 /*libido_change_per_tick=*/0.0F,
                 /*restlessness=*/0.0F};
}

/// Genes routing an animal into Libidinous: low thresholds for
/// energy/thirst mean those never fire, libido_threshold well below
/// the starting libido used in tests.
Genes libidinous_genes() {
    return Genes{/*action_delay=*/1.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.5F,
                 /*libido_change_per_tick=*/0.0F,
                 /*restlessness=*/0.0F};
}

}  // namespace

// ============================================================
// Fox class (brief §3.1)
// ============================================================

TEST_CASE("Fox exposes the brief-specified species constants", "[fox][constants]") {
    Grid grid(3, 3);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Fox f(grid, pool, births, Genes{}, coords(1, 1), 0.5F, 0.5F, 0.0F, 0);

    REQUIRE(f.species() == Species::Fox);
    REQUIRE(f.sense_radius() == 15);
    REQUIRE(f.movement_energy_penalty() == 0.004F);
    REQUIRE(f.blocked_tiles().size() == 2);

    // The class static and the virtual method agree, single source of
    // truth.
    REQUIRE(&f.blocked_tiles() == &Fox::kBlockedTiles);
    REQUIRE(Fox::kBlockedTiles[0] == LandType::Water);
    REQUIRE(Fox::kBlockedTiles[1] == LandType::Bush);
}

// --- seek_hungry (brief §3.2) -----------------------------------------------

TEST_CASE("Fox::seek_hungry stores the nearest rabbit not on a bush tile",
          "[fox][seek-hungry]") {
    // Two rabbit candidates in the fox's sense radius. One lives on a
    // Bush tile (brief p.18: foxes cannot detect rabbits in bushes) so
    // must be skipped. The other lives on Ground and should be the
    // chosen target.
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    grid.setLandTypeAt(coords(3, 5), LandType::Bush);

    auto bush_rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(3, 5),
                                                0.5F, 0.5F, 0.0F, 0);
    auto open_rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(7, 5),
                                                0.5F, 0.5F, 0.0F, 0);
    auto fox = std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(5, 5), 0.3F, 0.5F,
                                     0.0F, 0);
    grid.register_animal(coords(3, 5), std::weak_ptr<Animal>(bush_rabbit));
    grid.register_animal(coords(7, 5), std::weak_ptr<Animal>(open_rabbit));
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(fox));

    fox->seek();
    REQUIRE(fox->state() == Animal::State::Hungry);

    // Fox moves next: step eastward towards the open rabbit at (7, 5).
    // If seek had targeted the bush rabbit instead, the fox would step
    // west; the direction proves which rabbit was chosen.
    const coords before = fox->position();
    fox->move();
    REQUIRE(fox->position().first > before.first);
}

TEST_CASE("Fox::seek_hungry leaves target empty when no rabbit is in radius",
          "[fox][seek-hungry]") {
    Grid grid(5, 5);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto fox =
        std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(2, 2), 0.3F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(fox));

    fox->seek();
    REQUIRE(fox->state() == Animal::State::Hungry);

    // No target -> nullopt path in move_hungry falls back to
    // take_random_step. With restlessness 0 irrelevant (the Hungry
    // nullopt branch walks unconditionally), the fox should end up on
    // a legal neighbour or stay on pos if every legal move returned
    // the same tile. We assert the fox did not teleport.
    const coords before = fox->position();
    fox->move();
    const coords after = fox->position();
    const int dx = std::abs(after.first - before.first);
    const int dy = std::abs(after.second - before.second);
    REQUIRE((dx + dy) <= 1);  // at most one cardinal step
}

TEST_CASE("Fox::move_hungry stays still when already on the prey's tile",
          "[fox][move-hungry]") {
    // Brief p.18: "if already sharing a tile with a rabbit it does
    // not need to move". Relies on plotNextMove's start == end early
    // return to keep the fox put without a dedicated branch in
    // move_hungry.
    Grid grid(5, 5);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(2, 2), 0.5F,
                                           0.5F, 0.0F, 0);
    auto fox =
        std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(2, 2), 0.3F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(rabbit));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(fox));

    fox->seek();
    const float energy_before = fox->energy();
    fox->move();
    REQUIRE(fox->position() == coords(2, 2));
    // Movement penalty only fires when pos changed; confirms the
    // "does not need to move" branch also dodges the debit.
    REQUIRE(fox->energy() == energy_before);
}

TEST_CASE("Fox::seek_hungry skips rabbits on Bush tiles",
          "[fox][seek-hungry]") {
    // Only a bush rabbit exists; the fox must not detect it. With
    // no other rabbit in range the fox is still Hungry but target_
    // stays nullopt -> move takes a random step.
    Grid grid(10, 10);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    grid.setLandTypeAt(coords(6, 5), LandType::Bush);
    auto bush_rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(6, 5),
                                                0.5F, 0.5F, 0.0F, 0);
    auto fox = std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(5, 5), 0.3F, 0.5F,
                                     0.0F, 0);
    grid.register_animal(coords(6, 5), std::weak_ptr<Animal>(bush_rabbit));
    grid.register_animal(coords(5, 5), std::weak_ptr<Animal>(fox));

    fox->seek();
    REQUIRE(fox->state() == Animal::State::Hungry);

    // Interact should not kill the bush rabbit on a later tick either;
    // the prey is invisible to the hunting path. Here we just confirm
    // the rabbit is still alive after the fox's full tick.
    fox->move();
    fox->interact();
    REQUIRE(bush_rabbit->state() != Animal::State::Dead);
}

// --- interact_hungry (brief §3.2) -------------------------------------------

TEST_CASE("Fox::interact_hungry kills same-cell rabbit and replenishes energy",
          "[fox][interact-hungry]") {
    Grid grid(3, 3);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(1, 1), 0.5F,
                                           0.5F, 0.0F, 0);
    auto fox =
        std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(1, 1), 0.3F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(rabbit));
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(fox));

    fox->seek();
    fox->interact();

    REQUIRE(rabbit->state() == Animal::State::Dead);
    REQUIRE(fox->energy() == 1.0F);
}

TEST_CASE("Fox::interact_hungry no-op when no rabbit on the fox's cell",
          "[fox][interact-hungry]") {
    // Fox is Hungry but seek found a rabbit on another cell. By
    // interact phase the rabbit has not moved onto the fox's cell;
    // interact must not touch anything.
    Grid grid(5, 5);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(3, 1), 0.5F,
                                           0.5F, 0.0F, 0);
    auto fox =
        std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(1, 1), 0.3F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(3, 1), std::weak_ptr<Animal>(rabbit));
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(fox));

    fox->seek();
    const float energy_before = fox->energy();
    fox->interact();  // fox is still at (1,1), rabbit at (3,1)

    REQUIRE(rabbit->state() != Animal::State::Dead);
    REQUIRE(fox->energy() == energy_before);
}

TEST_CASE("Second fox does not double-eat an already-dead rabbit",
          "[fox][interact-hungry]") {
    // One rabbit, two foxes, all same cell. First fox eats (rabbit
    // becomes Dead, energy 1.0). Second fox's interact queries the
    // cell through find_alive_animal_at; the Dead rabbit is filtered
    // out, so the second fox takes no kill and its energy stays at
    // the pre-interact value. This is the brief p.18 "a fox can't
    // eat a rabbit that is already dead" rule on the consumer side.
    Grid grid(3, 3);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit = std::make_shared<Rabbit>(grid, pool, births, hungry_genes(), coords(1, 1), 0.5F,
                                           0.5F, 0.0F, 0);
    auto fox_a =
        std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(1, 1), 0.3F, 0.5F, 0.0F, 0);
    auto fox_b =
        std::make_shared<Fox>(grid, pool, births, hungry_genes(), coords(1, 1), 0.3F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(rabbit));
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(fox_a));
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(fox_b));

    fox_a->seek();
    fox_b->seek();
    fox_a->interact();
    const float fox_b_energy_before = fox_b->energy();
    fox_b->interact();

    REQUIRE(rabbit->state() == Animal::State::Dead);
    REQUIRE(fox_a->energy() == 1.0F);
    REQUIRE(fox_b->energy() == fox_b_energy_before);
}

// --- Libidinous (shared through Animal base lift, §3) -----------------------

TEST_CASE("Two libidinous foxes produce a fox newborn through the lifted base",
          "[fox][libidinous][interact]") {
    // Parallel to the rabbit libidinous interact tests in TestRabbit,
    // proving Animal::interact_libidinous dispatches make_offspring
    // to Fox::make_offspring when both parents are foxes. Species
    // filter in find_libidinous_animal_at prevents cross-species
    // pairing.
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto a = std::make_shared<Fox>(grid, pool, births, libidinous_genes(), coords(2, 2), 1.0F, 0.0F,
                                   1.0F, 0);
    auto b = std::make_shared<Fox>(grid, pool, births, libidinous_genes(), coords(2, 2), 1.0F, 0.0F,
                                   1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(a));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(b));

    a->seek();
    b->seek();
    REQUIRE(a->state() == Animal::State::Libidinous);
    REQUIRE(b->state() == Animal::State::Libidinous);

    a->interact();

    REQUIRE(births.size() == 1);
    REQUIRE(births.front()->species() == Species::Fox);
    REQUIRE(births.front()->position() == coords(2, 2));
}

TEST_CASE("Fox and rabbit on same cell do not pair (species filter)",
          "[fox][libidinous][interact]") {
    Grid grid(5, 5);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto fox = std::make_shared<Fox>(grid, pool, births, libidinous_genes(), coords(2, 2), 1.0F,
                                     0.0F, 1.0F, 0);
    auto rabbit = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes(), coords(2, 2),
                                           1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(fox));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(rabbit));

    fox->seek();
    rabbit->seek();
    fox->interact();
    rabbit->interact();

    REQUIRE(births.empty());
}
