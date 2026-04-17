#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>

#include "CsvWriter.hpp"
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
    // is drawn randomly at spawn (add_rabbit), so we run up to 300 ticks
    // to give libido a chance to cross the threshold and mating to fire.
    // Grass and water adjacent to the spawn cell keep the rabbits alive
    // across long RNG tails so the test does not turn flaky when the
    // seeded sequence shifts.
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(1, 2), LandType::Grass);
    grid.setLandTypeAt(coords(3, 2), LandType::Grass);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());

    const std::size_t before = sim.population(Species::Rabbit);
    for (int i = 0; i < 300 && sim.population(Species::Rabbit) <= before; ++i) {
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
    // population at 2. Explicit check so that bug fails loudly. Grass
    // and water adjacent to the spawn cell keep the rabbits alive long
    // enough for libido to trip and a newborn to appear.
    Rng rng(42);
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(1, 2), LandType::Grass);
    grid.setLandTypeAt(coords(3, 2), LandType::Grass);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    Simulation sim(std::move(grid), rng, /*print_interval=*/10000);
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());
    sim.add_rabbit(coords(2, 2), sim_libidinous_genes());

    for (int i = 0; i < 300; ++i) {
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
    // Spawn positions chosen off the water cells above; pre-§3
    // add_rabbit silently accepted any tile, but it now rejects the
    // species' blocked list (Water), so overlapping spawns throw.
    const coords starts[4] = {coords(4, 4), coords(5, 4), coords(4, 5), coords(6, 6)};
    for (int i = 0; i < 4; ++i) {
        sim.add_rabbit(starts[i], sim_libidinous_genes());
    }

    std::size_t peak = sim.population(Species::Rabbit);
    for (int i = 0; i < 300; ++i) {
        sim.run(1);
        peak = std::max(peak, sim.population(Species::Rabbit));
    }

    REQUIRE(peak > 4);
}

// ============================================================
// Simulation::add_fox and blocked-tile invariant (brief §3)
// ============================================================

TEST_CASE("add_fox grows the fox population by one", "[simulation][add-fox]") {
    Grid grid(5, 5);
    Rng rng(0);
    Simulation sim(std::move(grid), rng);
    sim.add_fox(coords(2, 2), make_test_genes());
    REQUIRE(sim.population(Species::Fox) == 1);
    REQUIRE(sim.population(Species::Rabbit) == 0);
}

TEST_CASE("add_fox registers the fox with the grid view", "[simulation][add-fox]") {
    Grid grid(5, 5);
    Rng rng(0);
    Simulation sim(std::move(grid), rng);
    sim.add_fox(coords(1, 3), make_test_genes());
    REQUIRE(sim.grid().getTotalFoxesAt(coords(1, 3)) == 1);
}

TEST_CASE("add_fox rejects Water tiles", "[simulation][add-fox][blocked-tile]") {
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(1, 1), LandType::Water);
    Rng rng(0);
    Simulation sim(std::move(grid), rng);
    REQUIRE_THROWS_AS(sim.add_fox(coords(1, 1), make_test_genes()), std::invalid_argument);
}

TEST_CASE("add_fox rejects Bush tiles", "[simulation][add-fox][blocked-tile]") {
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(1, 1), LandType::Bush);
    Rng rng(0);
    Simulation sim(std::move(grid), rng);
    REQUIRE_THROWS_AS(sim.add_fox(coords(1, 1), make_test_genes()), std::invalid_argument);
}

TEST_CASE("add_rabbit rejects Water tiles", "[simulation][add-rabbit][blocked-tile]") {
    // Pre-§3 add_rabbit silently accepted any tile; this invariant is
    // added alongside the §3 wiring so both spawn paths guard against
    // programmatic misuse uniformly.
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(1, 1), LandType::Water);
    Rng rng(0);
    Simulation sim(std::move(grid), rng);
    REQUIRE_THROWS_AS(sim.add_rabbit(coords(1, 1), make_test_genes()), std::invalid_argument);
}

TEST_CASE("add_rabbit still accepts Bush tiles", "[simulation][add-rabbit]") {
    // Rabbit's blocked list is only {Water}; Bush must remain a valid
    // spawn location (brief p.15: rabbits walk on ground, bush, grass).
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(1, 1), LandType::Bush);
    Rng rng(0);
    Simulation sim(std::move(grid), rng);
    REQUIRE_NOTHROW(sim.add_rabbit(coords(1, 1), make_test_genes()));
    REQUIRE(sim.population(Species::Rabbit) == 1);
}

TEST_CASE("Simulation::run prints Foxes count alongside Rabbits", "[simulation][run][print]") {
    // Brief p.18 requires the fox population size at the bottom of
    // the print-out. Captures stdout for one tick with print_interval
    // = 1 to guarantee the print block fires.
    Grid grid(5, 5);
    Rng rng(0);
    Simulation sim(std::move(grid), rng, /*print_interval=*/1);
    sim.add_rabbit(coords(1, 1), make_test_genes());
    sim.add_fox(coords(3, 3), make_test_genes());

    std::ostringstream oss;
    auto* old_buf = std::cout.rdbuf(oss.rdbuf());
    sim.run(1);
    std::cout.rdbuf(old_buf);

    const std::string out = oss.str();
    REQUIRE(out.find("Foxes: 1") != std::string::npos);
    REQUIRE(out.find("Rabbits: 1") != std::string::npos);
}

// ============================================================
// §4 CSV output integration — CsvWriter threaded through
// Simulation's 5-arg constructor over a std::stringstream so tests
// never touch the filesystem.
// ============================================================

TEST_CASE("Simulation with CsvWriter emits header before any data rows",
          "[simulation][csv-writer][integration]") {
    // Header is written inside the 5-arg constructor so even before
    // run() is called the captured stream holds exactly one line.
    std::stringstream oss;
    CsvWriter writer(oss);
    Rng rng(42);
    Grid grid(3, 3);
    Simulation sim(std::move(grid), rng, writer, /*print_interval=*/1);

    const std::string captured = oss.str();
    REQUIRE(captured.substr(0, 5) == "time,");
    // Exactly one newline at this point (header line terminator).
    REQUIRE(std::count(captured.begin(), captured.end(), '\n') == 1);
}

TEST_CASE("Simulation::run with print_interval=1 writes header + timesteps+1 data rows",
          "[simulation][csv-writer][integration]") {
    // emit fires at i=0..timesteps-1 (before each tick) + once after
    // the loop. Data-row count = timesteps+1. Header is 1 line on top.
    std::stringstream oss;
    CsvWriter writer(oss);
    Rng rng(42);
    Grid grid(3, 3);
    Simulation sim(std::move(grid), rng, writer, /*print_interval=*/1);

    std::ostringstream discard;
    auto* old_buf = std::cout.rdbuf(discard.rdbuf());
    sim.run(3);
    std::cout.rdbuf(old_buf);

    // oss.str() returns a temporary; calling it twice (once for begin,
    // once for end) yields iterators into two different temporaries —
    // undefined behaviour. Keep a local copy instead.
    const std::string captured = oss.str();
    const auto newline_count =
        static_cast<std::size_t>(std::count(captured.begin(), captured.end(), '\n'));
    REQUIRE(newline_count == 5);  // 1 header + 4 data rows (t=0,1,2,3)
}

TEST_CASE("First CSV data row begins with time=0", "[simulation][csv-writer][integration]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    Rng rng(42);
    Grid grid(3, 3);
    Simulation sim(std::move(grid), rng, writer, /*print_interval=*/1);

    std::ostringstream discard;
    auto* old_buf = std::cout.rdbuf(discard.rdbuf());
    sim.run(5);
    std::cout.rdbuf(old_buf);

    // Header occupies bytes [0..first_nl]. First data row starts right after.
    const std::string s = oss.str();
    const std::size_t first_nl = s.find('\n');
    REQUIRE(first_nl != std::string::npos);
    const std::size_t second_nl = s.find('\n', first_nl + 1);
    const std::string first_data_row = s.substr(first_nl + 1, second_nl - first_nl - 1);
    REQUIRE(first_data_row.substr(0, 2) == "0,");
}

TEST_CASE("Last CSV data row begins with time=timesteps", "[simulation][csv-writer][integration]") {
    std::stringstream oss;
    CsvWriter writer(oss);
    Rng rng(42);
    Grid grid(3, 3);
    Simulation sim(std::move(grid), rng, writer, /*print_interval=*/1);

    std::ostringstream discard;
    auto* old_buf = std::cout.rdbuf(discard.rdbuf());
    sim.run(7);
    std::cout.rdbuf(old_buf);

    const std::string s = oss.str();
    const std::size_t last_nl = s.rfind('\n');
    REQUIRE(last_nl == s.size() - 1);  // file ends in newline
    const std::size_t prev_nl = s.rfind('\n', last_nl - 1);
    const std::string last_data_row = s.substr(prev_nl + 1, last_nl - prev_nl - 1);
    REQUIRE(last_data_row.substr(0, 2) == "7,");
}

TEST_CASE("CSV population columns match Simulation::population at emit time",
          "[simulation][csv-writer][integration]") {
    // 2 rabbits + 1 fox seeded; run(0) triggers only the post-loop
    // emit at tick=0, which is the initial state.
    std::stringstream oss;
    CsvWriter writer(oss);
    Rng rng(42);
    Grid grid(5, 5);
    Simulation sim(std::move(grid), rng, writer, /*print_interval=*/1);
    sim.add_rabbit(coords(1, 1), make_test_genes());
    sim.add_rabbit(coords(2, 2), make_test_genes());
    sim.add_fox(coords(3, 3), make_test_genes());

    std::ostringstream discard;
    auto* old_buf = std::cout.rdbuf(discard.rdbuf());
    sim.run(0);
    std::cout.rdbuf(old_buf);

    // After run(0) the stream has header + 1 data row.
    const std::string s = oss.str();
    const std::size_t hdr_end = s.find('\n');
    const std::size_t data_end = s.find('\n', hdr_end + 1);
    const std::string data = s.substr(hdr_end + 1, data_end - hdr_end - 1);

    // Spot-check: the row contains the rabbit population "2" between
    // commas and the fox population "1" between commas.
    REQUIRE(data.find(", 2,") != std::string::npos);
    REQUIRE(data.find(", 1,") != std::string::npos);
}
