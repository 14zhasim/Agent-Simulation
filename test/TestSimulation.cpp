#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "Grid.hpp"

TEST_CASE("Default grid is all Ground", "[grid][cell]") {
    Grid grid(5, 5);
    // All cells should be Ground after construction
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Ground);
    REQUIRE(grid.getLandTypeAt(coords(4, 4)) == LandType::Ground);
    REQUIRE(grid.getLandTypeAt(coords(2, 3)) == LandType::Ground);
}

TEST_CASE("setLandTypeAt and getLandTypeAt work for all enum values", "[grid][cell]") {
    Grid grid(5, 5);

    grid.setLandTypeAt(coords(0, 0), LandType::Water);
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Water);

    grid.setLandTypeAt(coords(1, 0), LandType::Bush);
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Bush);

    grid.setLandTypeAt(coords(2, 0), LandType::Grass);
    REQUIRE(grid.getLandTypeAt(coords(2, 0)) == LandType::Grass);

    // Ground already tested by default grid; also test overwriting back to Ground
    grid.setLandTypeAt(coords(0, 0), LandType::Ground);
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Ground);

    // Other cells remain unchanged
    REQUIRE(grid.getLandTypeAt(coords(4, 4)) == LandType::Ground);
}

TEST_CASE("Grid constructs with correct dimensions", "[grid][cell]") {
    Grid grid(3, 4);
    // Last valid cell
    REQUIRE(grid.getLandTypeAt(coords(2, 3)) == LandType::Ground);
    // Out-of-bounds should throw (through the coordToIndex bounds check)
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(3, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, 4)), std::out_of_range);
}

TEST_CASE("count_available_grass tracks placement", "[grid][grass-counter]") {
    std::mt19937 rng(42);
    Grid grid(10, 10);

    REQUIRE(grid.count_available_grass() == 0);

    grid.placeNTiles(5, LandType::Grass, rng);
    REQUIRE(grid.count_available_grass() == 5);
}

TEST_CASE("count_available_grass decrements when grass overwritten", "[grid][grass-counter]") {
    Grid grid(5, 5);

    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    grid.setLandTypeAt(coords(1, 0), LandType::Grass);
    grid.setLandTypeAt(coords(2, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 3);  // 3 grass placed from the above

    grid.setLandTypeAt(coords(0, 0), LandType::Water);
    REQUIRE(grid.count_available_grass() == 2);  // 1 overwritten → 2 remaining
}

TEST_CASE("Counter invariant: setting same type does not double-count", "[grid][grass-counter]") {
    Grid grid(5, 5);

    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);

    // Setting Grass on an already-Grass cell should not increment again
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);
}

TEST_CASE("mark_grass_eaten changes grass to ground", "[grid][grass-eat]") {
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);

    grid.mark_grass_eaten(coords(2, 2));
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
}

TEST_CASE("mark_grass_eaten decrements counter", "[grid][grass-eat]") {
    std::mt19937 rng(42);
    Grid grid(10, 10);
    grid.placeNTiles(5, LandType::Grass, rng);

    // Find and eat one grass tile
    for (int x = 0; x < 10; ++x) {
        for (int y = 0; y < 10; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Grass) {
                grid.mark_grass_eaten(coords(x, y));
                REQUIRE(grid.count_available_grass() == 4);
                return;  // exit after first eat
            }
        }
    }
}

TEST_CASE("mark_grass_eaten throws on non-grass tiles", "[grid][grass-eat]") {
    Grid grid(5, 5);

    // Ground tile should throw
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(0, 0)), std::invalid_argument);

    // Water tile should throw
    grid.setLandTypeAt(coords(1, 1), LandType::Water);
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(1, 1)), std::invalid_argument);

    // Bush tile should throw
    grid.setLandTypeAt(coords(2, 2), LandType::Bush);
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(2, 2)), std::invalid_argument);
}

TEST_CASE("mark_grass_eaten throws on already-eaten grass", "[grid][grass-eat]") {
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    grid.mark_grass_eaten(coords(0, 0));

    // Tile is now Ground (regrowing), eating again should throw
    // because getLandTypeAt returns Ground, not Grass
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(0, 0)), std::invalid_argument);
}

TEST_CASE("Eating the last grass tile brings counter to zero", "[grid][grass-eat]") {
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);  // only 1 grass tile

    grid.mark_grass_eaten(coords(0, 0));
    REQUIRE(grid.count_available_grass() == 0);  // eaten → 0 remaining
}

TEST_CASE("step regrows grass after regrow_delay ticks", "[grid][step]") {
    Grid grid(5, 5, 3);  // regrow delay = 3
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    grid.mark_grass_eaten(coords(2, 2));

    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 0);

    grid.step();  // timer: 3 → 2
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    grid.step();  // timer: 2 → 1
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    grid.step();  // timer: 1 → 0 → regrow
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);
}

TEST_CASE("step with no regrowing cells leaves state unchanged", "[grid][step]") {
    std::mt19937 rng(42);
    Grid grid(5, 5);
    grid.placeNTiles(3, LandType::Grass, rng);
    std::size_t before = grid.count_available_grass();

    grid.step();
    REQUIRE(grid.count_available_grass() == before);
}

TEST_CASE("overwriting regrowing cell clears timer", "[grid][step]") {
    Grid grid(5, 5, 3);
    grid.setLandTypeAt(coords(1, 1), LandType::Grass);
    grid.mark_grass_eaten(coords(1, 1));

    grid.step();  // timer: 3 → 2
    // Overwrite with water, should clear the timer
    grid.setLandTypeAt(coords(1, 1), LandType::Water);

    // Step past the original regrow time
    grid.step();
    grid.step();
    grid.step();

    // Should still be water, not regrown to grass
    REQUIRE(grid.getLandTypeAt(coords(1, 1)) == LandType::Water);
}

TEST_CASE("configurable regrow delay", "[grid][step]") {
    Grid grid(5, 5, 1);  // regrow delay = 1 (minimum possible)
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    grid.mark_grass_eaten(coords(0, 0));

    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Ground);
    grid.step();  // timer: 1 → 0 → regrow (only 1 step needed with delay=1)
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Grass);
}

TEST_CASE("Grass is re-eatable after regrowth", "[grid][step]") {
    Grid grid(5, 5, 2);  // regrow delay = 2
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);

    // First eat
    grid.mark_grass_eaten(coords(0, 0));
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Ground);

    // Regrow: 2 steps
    grid.step();
    grid.step();
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Grass);

    // Second eat — should work, not throw
    grid.mark_grass_eaten(coords(0, 0));
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 0);
}

TEST_CASE("Multiple grass tiles regrow independently", "[grid][step]") {
    Grid grid(5, 5, 3);  // regrow delay = 3

    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    grid.setLandTypeAt(coords(1, 0), LandType::Grass);

    // Eat first tile at tick 0
    grid.mark_grass_eaten(coords(0, 0));
    grid.step();  // tick 1: tile 0 timer 3→2

    // Eat second tile at tick 1 (one step later)
    grid.mark_grass_eaten(coords(1, 0));
    grid.step();  // tick 2: tile 0 timer 2→1, tile 1 timer 3→2
    grid.step();  // tick 3: tile 0 timer 1→0→regrow, tile 1 timer 2→1

    // Tile 0 regrew after 3 steps, tile 1 still regrowing
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Grass);
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 1);  // only tile 0 is back

    grid.step();  // tick 4: tile 1 timer 1→0→regrow
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Grass);
    REQUIRE(grid.count_available_grass() == 2);  // both back
}

TEST_CASE("1x1 grid — single cell lifecycle", "[grid][step]") {
    Grid grid(1, 1, 2);

    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);

    grid.mark_grass_eaten(coords(0, 0));
    REQUIRE(grid.count_available_grass() == 0);

    grid.step();  // timer: 2 → 1
    grid.step();  // timer: 1 → 0 → regrow
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);
}

TEST_CASE("Counter stays at zero while grass is regrowing", "[grid][step]") {
    Grid grid(5, 5, 3);
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    grid.mark_grass_eaten(coords(0, 0));

    // Counter should stay 0 during the 3-tick regrowth period
    REQUIRE(grid.count_available_grass() == 0);
    grid.step();
    REQUIRE(grid.count_available_grass() == 0);
    grid.step();
    REQUIRE(grid.count_available_grass() == 0);  // still 0 after 2 of 3 steps
    grid.step();
    REQUIRE(grid.count_available_grass() == 1);  // regrown on step 3
}

TEST_CASE("Out-of-bounds coords throw for cell-accessing methods", "[grid][boundary]") {
    Grid grid(5, 5);

    // getLandTypeAt — positive and negative out-of-bounds
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(5, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, 5)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(-1, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, -1)), std::out_of_range);

    // setLandTypeAt — positive and negative out-of-bounds
    REQUIRE_THROWS_AS(grid.setLandTypeAt(coords(5, 0), LandType::Water), std::out_of_range);
    REQUIRE_THROWS_AS(grid.setLandTypeAt(coords(-1, 0), LandType::Water), std::out_of_range);

    // mark_grass_eaten — positive and negative out-of-bounds
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(5, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(-1, 0)), std::out_of_range);
}

TEST_CASE("getLegalMoves checks neighbours not origin", "[grid][boundary]") {
    Grid grid(5, 5);

    // getLegalMoves doesn't validate the starting position — it only checks
    // whether each adjacent cell (start + moveVector) is in bounds and not
    // forbidden. So an out-of-bounds start can still have in-bounds neighbours.
    // This is the starter's intended design: the function answers "where can I
    // go?" not "am I in a valid position?"

    // (-1, 0) has neighbour (0, 0) which is in bounds
    std::vector<coords> moves = grid.getLegalMoves(coords(-1, 0), {});
    REQUIRE_FALSE(moves.empty());

    // Far out-of-bounds (e.g., (10, 10) on a 5x5 grid) — all neighbours also OOB
    moves = grid.getLegalMoves(coords(10, 10), {});
    REQUIRE(moves.empty());
}

TEST_CASE("plotNextMove does not crash with out-of-bounds start", "[grid][boundary]") {
    Grid grid(5, 5);

    // plotNextMove delegates to getLegalMoves. If start has legal neighbours,
    // it picks the best one. If not, it returns start. Either way, no crash.
    // We just verify it doesn't throw or segfault.
    coords result = grid.plotNextMove(coords(10, 10), coords(2, 2), {});
    REQUIRE(result == coords(10, 10));  // no legal moves → returns start
}

TEST_CASE("placeNTiles throws when requesting more than available Ground", "[grid][boundary]") {
    std::mt19937 rng(42);
    Grid grid(3, 3);  // 9 Ground tiles

    // Requesting 10 tiles on a 9-cell grid — should throw
    REQUIRE_THROWS_AS(grid.placeNTiles(10, LandType::Bush, rng), std::out_of_range);
}

TEST_CASE("placeNTiles with 0 tiles is a no-op", "[grid][boundary]") {
    std::mt19937 rng(42);
    Grid grid(3, 3);

    // Placing 0 tiles should not crash or change anything
    grid.placeNTiles(0, LandType::Bush, rng);

    // All cells still Ground
    for (int x = 0; x < 3; ++x) {
        for (int y = 0; y < 3; ++y) {
            REQUIRE(grid.getLandTypeAt(coords(x, y)) == LandType::Ground);
        }
    }
}

TEST_CASE("Grid(0, 0) constructs but any access throws", "[grid][boundary]") {
    Grid grid(0, 0);

    // Empty grid is valid but has no cells — any coordinate is out of bounds
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, 0)), std::out_of_range);
    REQUIRE(grid.count_available_grass() == 0);
}
