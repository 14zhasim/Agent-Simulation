#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>
#include <type_traits>

#include "Genes.hpp"
#include "Simulation.hpp"

// Simulation holds a Grid by value and every Animal binds a Grid& to that
// member. A copy or move would leave Animal references dangling against
// the moved-from Simulation's storage.
static_assert(!std::is_copy_constructible_v<Simulation>,
              "Simulation must delete its copy constructor");
static_assert(!std::is_copy_assignable_v<Simulation>,
              "Simulation must delete its copy assignment operator");
static_assert(!std::is_move_constructible_v<Simulation>,
              "Simulation must delete its move constructor");
static_assert(!std::is_move_assignable_v<Simulation>,
              "Simulation must delete its move assignment operator");

namespace {
/// Genes values comfortable for the Simulation-level tests: action_delay
/// large enough that the uniform_int draw in add_rabbit has a non-trivial
/// range, thresholds at 0.5 so rabbits transition through states at
/// roughly predictable times over a short tick window.
Genes make_test_genes() {
    Genes g{};
    g.action_delay = 15.0F;
    g.energy_threshold = 0.5F;
    g.thirst_threshold = 0.5F;
    g.libido_threshold = 0.5F;
    g.libido_change_per_tick = 0.08F;
    g.restlessness = 0.5F;
    return g;
}
}  // namespace

TEST_CASE("population is zero on a fresh Simulation", "[simulation][population]") {
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng);

    REQUIRE(sim.population(Species::Rabbit) == 0);
    REQUIRE(sim.population(Species::Fox) == 0);
}

TEST_CASE("add_rabbit grows the rabbit population by one", "[simulation][add-rabbit]") {
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng);

    sim.add_rabbit(coords(2, 2), make_test_genes());

    REQUIRE(sim.population(Species::Rabbit) == 1);
}

TEST_CASE("add_rabbit handles multiple calls", "[simulation][add-rabbit]") {
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng);

    sim.add_rabbit(coords(0, 0), make_test_genes());
    sim.add_rabbit(coords(1, 1), make_test_genes());
    sim.add_rabbit(coords(2, 2), make_test_genes());

    REQUIRE(sim.population(Species::Rabbit) == 3);
}

TEST_CASE("add_rabbit does not affect the fox population", "[simulation][population]") {
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng);

    sim.add_rabbit(coords(2, 2), make_test_genes());
    sim.add_rabbit(coords(3, 3), make_test_genes());

    REQUIRE(sim.population(Species::Fox) == 0);
}

TEST_CASE("add_rabbit registers the rabbit with the grid view", "[simulation][add-rabbit]") {
    // Crosses the Simulation <-> Grid boundary: add_rabbit must call
    // grid_.register_animal so per-cell queries like getTotalRabbitsAt
    // see the new rabbit.
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng);

    sim.add_rabbit(coords(2, 3), make_test_genes());

    REQUIRE(sim.grid().getTotalRabbitsAt(coords(2, 3)) == 1);
}

TEST_CASE("tick preserves the per-cell and total rabbit invariant", "[simulation][tick]") {
    // The invariant: at any tick boundary, the sum of getTotalRabbitsAt
    // over every cell equals population(Rabbit). This test calls move_phase()
    // which calls relocate_animal() as animals move, and the end-of-tick sweep
    // not leaving orphan entries behind when rabbits die. Fifty ticks is
    // short enough to keep the test fast but long enough that some
    // rabbits typically transition through state changes and some may
    // die of thirst.
    Rng rng(42);
    Grid grid(8, 8);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);

    for (int i = 0; i < 5; ++i) {
        sim.add_rabbit(coords(i, i), make_test_genes());
    }

    for (int tick_index = 0; tick_index < 50; ++tick_index) {
        sim.run(1);

        std::size_t sum_cells = 0;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                sum_cells += static_cast<std::size_t>(sim.grid().getTotalRabbitsAt(coords(x, y)));
            }
        }
        REQUIRE(sum_cells == sim.population(Species::Rabbit));
    }
}

TEST_CASE("tick advances grass regrowth timers", "[simulation][tick]") {
    // Grid(regrow_delay=1): mark a tile eaten, run one tick, assert it is
    // Grass again. Confirms grid_.step() fires inside Simulation::tick().
    Rng rng(42);
    Grid grid(5, 5, /*regrow_delay=*/1);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    grid.mark_grass_eaten(coords(2, 2));
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);

    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.run(1);

    REQUIRE(sim.grid().getLandTypeAt(coords(2, 2)) == LandType::Grass);
}

// --- §2.4 mating end-to-end through sim.run() ------------------------------

namespace {
Genes sim_libidinous_genes() {
    return Genes{/*action_delay=*/5.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.5F,
                 /*libido_change_per_tick=*/0.01F,
                 /*restlessness=*/0.2F};
}
}  // namespace

TEST_CASE("sim.run grows the rabbit population when two rabbits can mate",
          "[simulation][tick][mating]") {
    // Two rabbits on the same cell with libidinous-friendly genes. libido
    // is drawn randomly at spawn (add_rabbit), so we run up to 30 ticks
    // to give libido a chance to cross the threshold and mating to fire.
    // When it does, population strictly grows.
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());

    const std::size_t before = sim.population(Species::Rabbit);
    for (int i = 0; i < 30 && sim.population(Species::Rabbit) <= before; ++i) {
        sim.run(1);
    }

    REQUIRE(sim.population(Species::Rabbit) > before);
}

TEST_CASE("newborn is registered with Grid and visible through getTotalRabbitsAt",
          "[simulation][tick][mating]") {
    // At every tick boundary, sum of getTotalRabbitsAt over all cells
    // equals population(Rabbit). The end_of_tick merge must register each
    // newborn with grid_ so this invariant holds even after births.
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());

    for (int i = 0; i < 30; ++i) {
        sim.run(1);
        std::size_t sum_cells = 0;
        for (int y = 0; y < 5; ++y) {
            for (int x = 0; x < 5; ++x) {
                sum_cells += static_cast<std::size_t>(sim.grid().getTotalRabbitsAt(coords(x, y)));
            }
        }
        REQUIRE(sum_cells == sim.population(Species::Rabbit));
    }
}

TEST_CASE("a single libidinous rabbit produces no newborns over many ticks",
          "[simulation][tick][mating]") {
    // No partner means no mating regardless of how long we run.
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());

    for (int i = 0; i < 50; ++i) {
        sim.run(1);
        REQUIRE(sim.population(Species::Rabbit) <= 1);
    }
}

TEST_CASE("Dead-sweep order: newborns are not swept on the tick of birth",
          "[simulation][tick][mating]") {
    // Newborns spawn with energy 0.6 (non-Dead). Merge-after-sweep keeps
    // them alive; a regression that swapped the order would keep
    // population at 2. Explicit check so that bug fails loudly.
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());

    for (int i = 0; i < 30; ++i) {
        sim.run(1);
        if (sim.population(Species::Rabbit) >= 3) {
            break;
        }
    }
    REQUIRE(sim.population(Species::Rabbit) >= 3);
}

TEST_CASE("population grows over 100 ticks with 4 libidinous rabbits and food",
          "[simulation][tick][mating][integration]") {
    // Pond-adjacent grass-rich grid keeps rabbits alive long enough to
    // mate. Peak population across 100 ticks must exceed the founding 4.
    Rng rng(42);
    Grid grid(12, 12);
    grid.setLandTypeAt(coords(5, 5), LandType::Water);
    grid.setLandTypeAt(coords(5, 6), LandType::Water);
    grid.setLandTypeAt(coords(6, 5), LandType::Water);
    grid.setLandTypeAt(coords(4, 5), LandType::Grass);
    grid.setLandTypeAt(coords(5, 4), LandType::Grass);
    grid.setLandTypeAt(coords(4, 4), LandType::Grass);
    grid.setLandTypeAt(coords(6, 6), LandType::Grass);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    for (int i = 0; i < 4; ++i) {
        sim.add_rabbit(coords(5, 5 - i % 2), sim_libidinous_genes());
    }

    std::size_t peak = sim.population(Species::Rabbit);
    for (int i = 0; i < 100; ++i) {
        sim.run(1);
        peak = std::max(peak, sim.population(Species::Rabbit));
    }

    REQUIRE(peak > 4);
}
