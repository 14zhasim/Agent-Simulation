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
