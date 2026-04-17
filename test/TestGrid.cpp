#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>
#include <memory>

#include "Grid.hpp"
#include "Rabbit.hpp"

// ============================================================
// Grid construction and basic cell access
// ============================================================

TEST_CASE("Default grid is all Ground", "[grid][cell]") {
    Grid grid(5, 5);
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

// ============================================================
// Section 1.1: Grass counter
// ============================================================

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
    REQUIRE(grid.count_available_grass() == 3);

    grid.setLandTypeAt(coords(0, 0), LandType::Water);
    REQUIRE(grid.count_available_grass() == 2);
}

TEST_CASE("Counter invariant: setting same type does not double-count", "[grid][grass-counter]") {
    Grid grid(5, 5);

    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);

    // Setting Grass on an already-Grass cell should not increment again
    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);
}

// ============================================================
// Section 1.1: Grass eating
// ============================================================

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
    REQUIRE(grid.count_available_grass() == 1);

    grid.mark_grass_eaten(coords(0, 0));
    REQUIRE(grid.count_available_grass() == 0);
}

// ============================================================
// Section 1.1: Regrowth and step()
// ============================================================

TEST_CASE("step regrows grass after regrow_delay ticks", "[grid][step]") {
    Grid grid(5, 5, 3);  // regrow delay = 3
    grid.setLandTypeAt(coords(2, 2), LandType::Grass);
    grid.mark_grass_eaten(coords(2, 2));

    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 0);

    grid.step();  // timer: 3 -> 2
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    grid.step();  // timer: 2 -> 1
    REQUIRE(grid.getLandTypeAt(coords(2, 2)) == LandType::Ground);
    grid.step();  // timer: 1 -> 0 -> regrow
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

    grid.step();  // timer: 3 -> 2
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
    grid.step();  // timer: 1 -> 0 -> regrow (only 1 step needed with delay=1)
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

    // Second eat; should work, not throw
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
    grid.step();  // tick 1: tile 0 timer 3->2

    // Eat second tile at tick 1 (one step later)
    grid.mark_grass_eaten(coords(1, 0));
    grid.step();  // tick 2: tile 0 timer 2->1, tile 1 timer 3->2
    grid.step();  // tick 3: tile 0 timer 1->0->regrow, tile 1 timer 2->1

    // Tile 0 regrew after 3 steps, tile 1 still regrowing
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Grass);
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Ground);
    REQUIRE(grid.count_available_grass() == 1);  // only tile 0 is back

    grid.step();  // tick 4: tile 1 timer 1->0->regrow
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Grass);
    REQUIRE(grid.count_available_grass() == 2);  // both back
}

TEST_CASE("1x1 grid: single cell lifecycle", "[grid][step]") {
    Grid grid(1, 1, 2);

    grid.setLandTypeAt(coords(0, 0), LandType::Grass);
    REQUIRE(grid.count_available_grass() == 1);

    grid.mark_grass_eaten(coords(0, 0));
    REQUIRE(grid.count_available_grass() == 0);

    grid.step();  // timer: 2 -> 1
    grid.step();  // timer: 1 -> 0 -> regrow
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

// ============================================================
// Boundary conditions and out-of-bounds
// ============================================================

TEST_CASE("Out-of-bounds coords throw for cell-accessing methods", "[grid][boundary]") {
    Grid grid(5, 5);

    // getLandTypeAt: positive and negative out-of-bounds
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(5, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, 5)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(-1, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, -1)), std::out_of_range);

    // setLandTypeAt: positive and negative out-of-bounds
    REQUIRE_THROWS_AS(grid.setLandTypeAt(coords(5, 0), LandType::Water), std::out_of_range);
    REQUIRE_THROWS_AS(grid.setLandTypeAt(coords(-1, 0), LandType::Water), std::out_of_range);

    // mark_grass_eaten: positive and negative out-of-bounds
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(5, 0)), std::out_of_range);
    REQUIRE_THROWS_AS(grid.mark_grass_eaten(coords(-1, 0)), std::out_of_range);
}

TEST_CASE("getLegalMoves checks neighbours not origin", "[grid][boundary]") {
    Grid grid(5, 5);

    // getLegalMoves doesn't validate the starting position; it only checks
    // whether each adjacent cell (start + moveVector) is in bounds and not
    // forbidden. So an out-of-bounds start can still have in-bounds neighbours.

    // (-1, 0) has neighbour (0, 0) which is in bounds
    std::vector<coords> moves = grid.getLegalMoves(coords(-1, 0), {});
    REQUIRE_FALSE(moves.empty());

    // Far out-of-bounds (e.g., (10, 10) on a 5x5 grid); all neighbours also OOB
    moves = grid.getLegalMoves(coords(10, 10), {});
    REQUIRE(moves.empty());
}

TEST_CASE("plotNextMove does not crash with out-of-bounds start", "[grid][boundary]") {
    Grid grid(5, 5);

    // plotNextMove delegates to getLegalMoves. If start has legal neighbours,
    // it picks the best one. If not, it returns start. Either way, no crash.
    coords result = grid.plotNextMove(coords(10, 10), coords(2, 2), {});
    REQUIRE(result == coords(10, 10));  // no legal moves -> returns start
}

TEST_CASE("placeNTiles throws when requesting more than available Ground", "[grid][boundary]") {
    std::mt19937 rng(42);
    Grid grid(3, 3);  // 9 Ground tiles

    // Requesting 10 tiles on a 9-cell grid; should throw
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

    // Empty grid is valid but has no cells; any coordinate is out of bounds
    REQUIRE_THROWS_AS(grid.getLandTypeAt(coords(0, 0)), std::out_of_range);
    REQUIRE(grid.count_available_grass() == 0);
}

// ============================================================
// Section 1.3: placeWater (contiguous water placement)
// ============================================================

TEST_CASE("placeWater places requested number of water tiles", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(10, 10);

    grid.placeWater(15, rng);

    // Count water tiles through the public API
    int water_count = 0;
    for (int x = 0; x < 10; ++x) {
        for (int y = 0; y < 10; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Water) {
                ++water_count;
            }
        }
    }
    REQUIRE(water_count == 15);
}

TEST_CASE("placeWater creates contiguous water body", "[grid][water]") {
    std::mt19937 rng(42);
    // Use a small controlled grid so we can check every water tile
    Grid grid(5, 5);

    grid.placeWater(8, rng);

    // Every water tile must have at least one water neighbour (4-connected).
    // Use search with radius 1 to find a water neighbour for each water tile.
    for (int x = 0; x < 5; ++x) {
        for (int y = 0; y < 5; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) != LandType::Water) {
                continue;
            }
            // Check the 4 cardinal neighbours directly through getLandTypeAt
            bool has_water_neighbour = false;
            if (x > 0 && grid.getLandTypeAt(coords(x - 1, y)) == LandType::Water) {
                has_water_neighbour = true;
            }
            if (x < 4 && grid.getLandTypeAt(coords(x + 1, y)) == LandType::Water) {
                has_water_neighbour = true;
            }
            if (y > 0 && grid.getLandTypeAt(coords(x, y - 1)) == LandType::Water) {
                has_water_neighbour = true;
            }
            if (y < 4 && grid.getLandTypeAt(coords(x, y + 1)) == LandType::Water) {
                has_water_neighbour = true;
            }
            // Single-tile ponds are trivially contiguous
            int water_count = 0;
            for (int cx = 0; cx < 5; ++cx) {
                for (int cy = 0; cy < 5; ++cy) {
                    if (grid.getLandTypeAt(coords(cx, cy)) == LandType::Water) {
                        ++water_count;
                    }
                }
            }
            if (water_count > 1) {
                REQUIRE(has_water_neighbour);
            }
        }
    }
}

TEST_CASE("placeWater only overwrites Ground tiles", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(10, 10);

    // Place specific non-Ground tiles first
    grid.setLandTypeAt(coords(0, 0), LandType::Bush);
    grid.setLandTypeAt(coords(1, 0), LandType::Grass);

    grid.placeWater(20, rng);

    // These tiles must not have been overwritten
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Bush);
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Grass);
}

TEST_CASE("Multiple placeWater calls create independent ponds", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(20, 20);

    grid.placeWater(10, rng);

    // Count water after first call
    int water_after_first = 0;
    for (int x = 0; x < 20; ++x) {
        for (int y = 0; y < 20; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Water) {
                ++water_after_first;
            }
        }
    }
    REQUIRE(water_after_first == 10);

    grid.placeWater(10, rng);

    // Count water after second call
    int water_after_second = 0;
    for (int x = 0; x < 20; ++x) {
        for (int y = 0; y < 20; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Water) {
                ++water_after_second;
            }
        }
    }
    REQUIRE(water_after_second == 20);
}

TEST_CASE("placeWater returns early when frontier exhausted", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(5, 5);

    // Surround a 3x3 Ground area with Bush, leaving only 9 Ground tiles
    for (int x = 0; x < 5; ++x) {
        for (int y = 0; y < 5; ++y) {
            if (x == 0 || x == 4 || y == 0 || y == 4) {
                grid.setLandTypeAt(coords(x, y), LandType::Bush);
            }
        }
    }
    // Inner 3x3 area is Ground (9 tiles), ask for 20
    grid.placeWater(20, rng);

    // Verify inner area is all water (frontier exhausted, placed 9)
    for (int x = 1; x <= 3; ++x) {
        for (int y = 1; y <= 3; ++y) {
            REQUIRE(grid.getLandTypeAt(coords(x, y)) == LandType::Water);
        }
    }
    // Verify Bush border is untouched
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Bush);
    REQUIRE(grid.getLandTypeAt(coords(4, 4)) == LandType::Bush);
}

TEST_CASE("placeWater with num_tiles = 1", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(5, 5);

    grid.placeWater(1, rng);

    // Exactly one water tile somewhere on the grid
    int water_count = 0;
    for (int x = 0; x < 5; ++x) {
        for (int y = 0; y < 5; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Water) {
                ++water_count;
            }
        }
    }
    REQUIRE(water_count == 1);
}

TEST_CASE("placeWater with num_tiles = 0 is a no-op", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(5, 5);

    grid.placeWater(0, rng);

    // No water tiles placed
    for (int x = 0; x < 5; ++x) {
        for (int y = 0; y < 5; ++y) {
            REQUIRE(grid.getLandTypeAt(coords(x, y)) == LandType::Ground);
        }
    }
}

TEST_CASE("placeWater seed in corner only adds in-bounds neighbours", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(3, 3);

    // Fill all but corner (0,0) with Bush so seed must be the corner
    grid.setLandTypeAt(coords(1, 0), LandType::Bush);
    grid.setLandTypeAt(coords(2, 0), LandType::Bush);
    grid.setLandTypeAt(coords(0, 1), LandType::Bush);
    grid.setLandTypeAt(coords(1, 1), LandType::Bush);
    grid.setLandTypeAt(coords(2, 1), LandType::Bush);
    grid.setLandTypeAt(coords(0, 2), LandType::Bush);
    grid.setLandTypeAt(coords(1, 2), LandType::Bush);
    grid.setLandTypeAt(coords(2, 2), LandType::Bush);

    grid.placeWater(5, rng);  // ask for 5, only 1 Ground available
    REQUIRE(grid.getLandTypeAt(coords(0, 0)) == LandType::Water);
    // All other tiles should still be Bush
    REQUIRE(grid.getLandTypeAt(coords(1, 0)) == LandType::Bush);
    REQUIRE(grid.getLandTypeAt(coords(0, 1)) == LandType::Bush);
}

TEST_CASE("placeWater returns early with disconnected Ground", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(10, 10);

    // Create a wall of Bush at column 5, splitting grid into two halves
    for (int y = 0; y < 10; ++y) {
        grid.setLandTypeAt(coords(5, y), LandType::Bush);
    }

    // Place water requesting more tiles than either half can hold
    grid.placeWater(60, rng);

    // The wall must be intact (water cannot cross it)
    for (int y = 0; y < 10; ++y) {
        REQUIRE(grid.getLandTypeAt(coords(5, y)) == LandType::Bush);
    }
    // Water should exist on one side only; count total
    int water_count = 0;
    for (int x = 0; x < 10; ++x) {
        for (int y = 0; y < 10; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Water) {
                ++water_count;
            }
        }
    }
    REQUIRE(water_count < 60);
    REQUIRE(water_count > 0);
}

TEST_CASE("placeWater with more tiles than total Ground", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(3, 3);  // 9 Ground tiles

    grid.placeWater(20, rng);  // ask for 20, only 9 available

    // All 9 tiles should be water
    for (int x = 0; x < 3; ++x) {
        for (int y = 0; y < 3; ++y) {
            REQUIRE(grid.getLandTypeAt(coords(x, y)) == LandType::Water);
        }
    }
}

TEST_CASE("placeWater skips non-Ground neighbours", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(5, 5);

    // Surround the centre with a mix of Bush and Grass
    grid.setLandTypeAt(coords(1, 2), LandType::Bush);
    grid.setLandTypeAt(coords(3, 2), LandType::Bush);
    grid.setLandTypeAt(coords(2, 1), LandType::Grass);
    grid.setLandTypeAt(coords(2, 3), LandType::Grass);

    grid.placeWater(10, rng);

    // Bush and Grass tiles must not have been overwritten
    REQUIRE(grid.getLandTypeAt(coords(1, 2)) == LandType::Bush);
    REQUIRE(grid.getLandTypeAt(coords(3, 2)) == LandType::Bush);
    REQUIRE(grid.getLandTypeAt(coords(2, 1)) == LandType::Grass);
    REQUIRE(grid.getLandTypeAt(coords(2, 3)) == LandType::Grass);
}

TEST_CASE("placeWater does not double-count frontier tiles", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(5, 5);  // 25 Ground tiles

    grid.placeWater(15, rng);

    // Exact count must match the request (no wasted picks from duplicates)
    int water_count = 0;
    for (int x = 0; x < 5; ++x) {
        for (int y = 0; y < 5; ++y) {
            if (grid.getLandTypeAt(coords(x, y)) == LandType::Water) {
                ++water_count;
            }
        }
    }
    REQUIRE(water_count == 15);
}

TEST_CASE("placeWater handles seed at grid edge", "[grid][water]") {
    std::mt19937 rng(42);
    Grid grid(5, 1);  // narrow 5x1 strip

    grid.placeWater(3, rng);

    int water_count = 0;
    for (int x = 0; x < 5; ++x) {
        if (grid.getLandTypeAt(coords(x, 0)) == LandType::Water) {
            ++water_count;
        }
    }
    REQUIRE(water_count == 3);
}

// ============================================================
// Section 1.4: search (grid radius search)
// ============================================================

TEST_CASE("search finds closest tile matching predicate", "[grid][search]") {
    Grid grid(10, 10);
    grid.setLandTypeAt(coords(3, 5), LandType::Water);
    grid.setLandTypeAt(coords(7, 5), LandType::Water);

    // Search from (5,5); (3,5) is distance 2, (7,5) is distance 2
    // Both are equidistant; we just check one is returned
    auto result = grid.search(coords(5, 5), 5, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE(result.has_value());
    bool is_valid = (result.value() == coords(3, 5) || result.value() == coords(7, 5));
    REQUIRE(is_valid);
}

TEST_CASE("search returns nullopt when no tile matches", "[grid][search]") {
    Grid grid(10, 10);  // all Ground

    auto result = grid.search(coords(5, 5), 5, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE_FALSE(result.has_value());
}

TEST_CASE("search can find nearest Water tile", "[grid][search]") {
    Grid grid(10, 10);
    grid.setLandTypeAt(coords(2, 2), LandType::Water);  // distance from (5,5) = sqrt(18)
    grid.setLandTypeAt(coords(4, 5), LandType::Water);  // distance from (5,5) = 1

    auto result = grid.search(coords(5, 5), 5, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE(result.has_value());
    REQUIRE(result.value() == coords(4, 5));  // closer one
}

TEST_CASE("search can find nearest Grass tile", "[grid][search]") {
    Grid grid(10, 10);
    grid.setLandTypeAt(coords(8, 8), LandType::Grass);  // distance from (5,5) = sqrt(18)
    grid.setLandTypeAt(coords(6, 5), LandType::Grass);  // distance from (5,5) = 1

    auto result = grid.search(coords(5, 5), 5, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Grass;
    });

    REQUIRE(result.has_value());
    REQUIRE(result.value() == coords(6, 5));  // closer one
}

TEST_CASE("search returns centre when it matches predicate", "[grid][search]") {
    Grid grid(10, 10);
    grid.setLandTypeAt(coords(5, 5), LandType::Water);

    auto result = grid.search(coords(5, 5), 3, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE(result.has_value());
    REQUIRE(result.value() == coords(5, 5));
}

TEST_CASE("search with radius 0 only checks centre", "[grid][search]") {
    Grid grid(10, 10);
    grid.setLandTypeAt(coords(5, 5), LandType::Water);
    grid.setLandTypeAt(coords(5, 6), LandType::Water);  // adjacent, but radius 0

    auto result = grid.search(coords(5, 5), 0, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE(result.has_value());
    REQUIRE(result.value() == coords(5, 5));  // only centre checked
}

TEST_CASE("search includes tile at exact edge of radius", "[grid][search]") {
    Grid grid(10, 10);
    // (5,5) to (8,5) has d^2 = 9 = 3^2, so it's on the boundary of radius 3
    grid.setLandTypeAt(coords(8, 5), LandType::Water);

    auto result = grid.search(coords(5, 5), 3, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE(result.has_value());
    REQUIRE(result.value() == coords(8, 5));
}

TEST_CASE("search excludes tile just outside radius", "[grid][search]") {
    Grid grid(10, 10);
    // (5,5) to (8,6) has d^2 = 9 + 1 = 10 > 9 = 3^2, so outside radius 3
    grid.setLandTypeAt(coords(8, 6), LandType::Water);

    auto result = grid.search(coords(5, 5), 3, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE_FALSE(result.has_value());
}

TEST_CASE("search near grid edge does not crash", "[grid][search]") {
    Grid grid(10, 10);
    grid.setLandTypeAt(coords(1, 0), LandType::Water);

    // Search from corner (0,0) with large radius; bounding box extends past edges
    auto result = grid.search(coords(0, 0), 5, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Water;
    });

    REQUIRE(result.has_value());
    REQUIRE(result.value() == coords(1, 0));
}

TEST_CASE("search with predicate always false returns nullopt", "[grid][search]") {
    Grid grid(10, 10);

    auto result = grid.search(coords(5, 5), 5, [](int /*x*/, int /*y*/) { return false; });

    REQUIRE_FALSE(result.has_value());
}

// --- Search optimisation ---------------------------------
// These cases pin down behaviours that the bounding-box scan did not
// distinguish: Euclidean ordering over Manhattan / row-major tie-breaks, early
// exit on first match, and exhaustive brute-force equivalence on a seeded
// layout.

TEST_CASE("search picks the Euclidean-closest tile when Manhattan ties",
          "[grid][search][optimised]") {
    Grid grid(10, 10);
    // From (5,5): (5,8) is Manhattan 3, Euclidean 3.00. (7,7) is Manhattan 4
    // but Euclidean sqrt(8) = 2.83, so (7,7) is strictly closer. A row-major
    // scan that tracks the first match with the lowest d_sq also picks (7,7),
    // so this test is really pinning down Euclidean semantics for future
    // readers rather than distinguishing the old impl from the new one.
    grid.setLandTypeAt(coords(5, 8), LandType::Grass);
    grid.setLandTypeAt(coords(7, 7), LandType::Grass);

    auto result = grid.search(coords(5, 5), 5, [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Grass;
    });

    REQUIRE(result.has_value());
    REQUIRE(*result == coords(7, 7));
}

TEST_CASE("search early-exits once a match is found", "[grid][search][optimised]") {
    // A single match at distance 1. A brute-force scan visits every cell in
    // the bounding box (~81 for radius 5), calling the predicate each time.
    // The sorted-offset impl stops on first match, capping the call count
    // much lower. The cap (10) flags regressions without over-constraining
    // the exact offset-ordering tie-break.
    Grid grid(11, 11);
    grid.setLandTypeAt(coords(5, 6), LandType::Grass);

    int calls = 0;
    auto result = grid.search(coords(5, 5), 5, [&](int x, int y) {
        ++calls;
        return grid.getLandTypeAt(coords(x, y)) == LandType::Grass;
    });

    REQUIRE(result.has_value());
    REQUIRE(*result == coords(5, 6));
    REQUIRE(calls <= 10);
}

namespace {

/**
 * Independent closest-grass brute force using only Grid's public API.
 * The helper is still simple enough to audit without re-implementing
 * the optimised search algorithm.
 */
std::optional<coords> brute_force_closest_grass(const Grid& grid, coords centre, int radius,
                                                int grid_size) {
    std::optional<coords> best;
    int best_d_sq = -1;
    for (int x = centre.first - radius; x <= centre.first + radius; ++x) {
        for (int y = centre.second - radius; y <= centre.second + radius; ++y) {
            if (x < 0 || x >= grid_size || y < 0 || y >= grid_size) {
                continue;
            }
            const int dx = x - centre.first;
            const int dy = y - centre.second;
            const int d_sq = dx * dx + dy * dy;
            if (d_sq > radius * radius) {
                continue;
            }
            if (grid.getLandTypeAt(coords(x, y)) != LandType::Grass) {
                continue;
            }
            if (best_d_sq < 0 || d_sq < best_d_sq) {
                best_d_sq = d_sq;
                best = coords(x, y);
            }
        }
    }
    return best;
}

/**
 * Run the brute-force-vs-optimised comparison for a single (centre, radius) pair.
 */
void require_search_matches_brute_force(const Grid& grid, coords centre, int radius,
                                        int grid_size) {
    auto is_grass = [&](int x, int y) {
        return grid.getLandTypeAt(coords(x, y)) == LandType::Grass;
    };
    const auto opt = grid.search(centre, radius, is_grass);
    const auto bf = brute_force_closest_grass(grid, centre, radius, grid_size);
    INFO("centre=(" << centre.first << "," << centre.second << ") r=" << radius);
    REQUIRE(opt.has_value() == bf.has_value());
    if (!opt) {
        return;
    }
    const int dx_o = opt->first - centre.first;
    const int dy_o = opt->second - centre.second;
    const int dx_b = bf->first - centre.first;
    const int dy_b = bf->second - centre.second;
    REQUIRE(dx_o * dx_o + dy_o * dy_o == dx_b * dx_b + dy_b * dy_b);
}

}  // namespace

TEST_CASE("search matches an independent brute-force baseline", "[grid][search][optimised]") {
    constexpr int kSize = 12;
    Grid grid(kSize, kSize);
    for (int x = 0; x < kSize; x += 3) {
        for (int y = 0; y < kSize; y += 4) {
            grid.setLandTypeAt(coords(x, y), LandType::Grass);
        }
    }

    for (coords c : {coords(2, 2), coords(5, 5), coords(11, 0), coords(0, 11)}) {
        for (int r : {1, 3, 6}) {
            require_search_matches_brute_force(grid, c, r, kSize);
        }
    }
}

// ===================================
// is_adjacent_to_water (brief §2.2.4)
// ===================================

TEST_CASE("is_adjacent_to_water returns true when any cardinal neighbour is water",
          "[grid][adjacent-water]") {
    // Brief §2.2.4: adjacency is the 4 cardinal directions. Test each of
    // them independently by placing a single Water tile at one
    // neighbour of (2, 2) per iteration.
    const coords centre(2, 2);
    const std::array<coords, 4> neighbours{coords(3, 2), coords(1, 2), coords(2, 3), coords(2, 1)};
    for (const auto& n : neighbours) {
        Grid grid(5, 5);
        grid.setLandTypeAt(n, LandType::Water);
        REQUIRE(grid.is_adjacent_to_water(centre));
    }
}

TEST_CASE("is_adjacent_to_water returns false when no cardinal neighbour is water",
          "[grid][adjacent-water]") {
    // All-Ground 5x5 grid: every cardinal neighbour of (2, 2) is Ground.
    Grid grid(5, 5);
    REQUIRE_FALSE(grid.is_adjacent_to_water(coords(2, 2)));
}

TEST_CASE("is_adjacent_to_water ignores diagonal water tiles", "[grid][adjacent-water]") {
    // Brief §2.2.4: "Adjacency should not include diagonals." Place Water
    // at the four diagonals of (2, 2); adjacency must still return false.
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(1, 1), LandType::Water);
    grid.setLandTypeAt(coords(3, 1), LandType::Water);
    grid.setLandTypeAt(coords(1, 3), LandType::Water);
    grid.setLandTypeAt(coords(3, 3), LandType::Water);
    REQUIRE_FALSE(grid.is_adjacent_to_water(coords(2, 2)));
}

TEST_CASE("is_adjacent_to_water at a grid corner treats OOB neighbours as non-water",
          "[grid][adjacent-water]") {
    // (0, 0) has only two in-bounds cardinal neighbours: (1, 0) and (0, 1).
    // Out of boundary neighbours (-1, 0) and (0, -1) must be silently skipped
    // without crashing. Place Water at the two in-bounds neighbours: adjacent.
    // Clear them on a second grid: not adjacent.
    Grid grid(3, 3);
    grid.setLandTypeAt(coords(1, 0), LandType::Water);
    grid.setLandTypeAt(coords(0, 1), LandType::Water);
    REQUIRE(grid.is_adjacent_to_water(coords(0, 0)));

    Grid empty(3, 3);
    REQUIRE_FALSE(empty.is_adjacent_to_water(coords(0, 0)));
}

TEST_CASE("is_adjacent_to_water returns true when multiple cardinal neighbours are water",
          "[grid][adjacent-water]") {
    // Four water neighbours of (2, 2). Confirms the implementation is a
    // short-circuit OR across the four cardinals, not a conjunction.
    Grid grid(5, 5);
    grid.setLandTypeAt(coords(1, 2), LandType::Water);
    grid.setLandTypeAt(coords(3, 2), LandType::Water);
    grid.setLandTypeAt(coords(2, 1), LandType::Water);
    grid.setLandTypeAt(coords(2, 3), LandType::Water);
    REQUIRE(grid.is_adjacent_to_water(coords(2, 2)));
}

// ============================================================
// register_animal: per-cell occupants view registration
// ============================================================

TEST_CASE("register_animal makes the rabbit visible at its cell", "[grid][register-animal]") {
    // Smallest happy path: one shared_ptr<Rabbit> registered at one
    // cell shows up exactly once in getTotalRabbitsAt.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    auto r =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));

    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 1);
}

TEST_CASE("register_animal supports multiple rabbits on the same cell", "[grid][register-animal]") {
    // Brief p.7 figure 2 shows multiple animals per cell. Two
    // separate shared_ptrs registered at the same cell must both count.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    auto r1 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(1, 1), 1.0F, 0.0F, 0.0F, 0);
    auto r2 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(1, 1), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(r1));
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(r2));

    REQUIRE(grid.getTotalRabbitsAt(coords(1, 1)) == 2);
}

TEST_CASE("register_animal works at a grid corner", "[grid][register-animal]") {
    // Boundary cell (0, 0). Catches off-by-one indexing in coordToIndex.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(3, 3);
    auto r =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(0, 0), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(0, 0), std::weak_ptr<Animal>(r));

    REQUIRE(grid.getTotalRabbitsAt(coords(0, 0)) == 1);
}

// ============================================================
// relocate_animal: per-cell occupants view relocation
// ============================================================

TEST_CASE("relocate_animal moves the rabbit between cells", "[grid][relocate-animal]") {
    // One atomic call. Before: 1 at (2,2), 0 at (2,3).
    // After: 0 at (2,2), 1 at (2,3).
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    auto r =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));

    grid.relocate_animal(coords(2, 2), coords(2, 3), std::weak_ptr<Animal>(r));

    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 0);
    REQUIRE(grid.getTotalRabbitsAt(coords(2, 3)) == 1);
}

TEST_CASE("relocate_animal with old==new leaves the count unchanged", "[grid][relocate-animal]") {
    // Defensive case: caller (Simulation::move_phase) only fires this when
    // before != after, but if old==new ever did slip through, the count
    // must stay at 1, not double or zero.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    auto r =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));

    grid.relocate_animal(coords(2, 2), coords(2, 2), std::weak_ptr<Animal>(r));

    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 1);
}

TEST_CASE("relocate_animal moves only the named rabbit, leaving others",
          "[grid][relocate-animal]") {
    // Two rabbits share cell (1, 1). Relocate r1 to (1, 2). Expected:
    // (1, 1) drops 2 -> 1, (1, 2) goes 0 -> 1. Verifies the owner_before
    // identity check picks out exactly one entry.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    auto r1 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(1, 1), 1.0F, 0.0F, 0.0F, 0);
    auto r2 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(1, 1), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(r1));
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(r2));

    grid.relocate_animal(coords(1, 1), coords(1, 2), std::weak_ptr<Animal>(r1));

    REQUIRE(grid.getTotalRabbitsAt(coords(1, 1)) == 1);
    REQUIRE(grid.getTotalRabbitsAt(coords(1, 2)) == 1);
}

TEST_CASE("relocate_animal silently handles an expired weak_ptr", "[grid][relocate-animal]") {
    // If the source shared_ptr is destroyed before relocate runs, the
    // weak_ptr is expired. The call must not throw; the destination cell
    // ends up with an unusable entry that getTotalRabbitsAt filters out.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    std::weak_ptr<Animal> w;
    {
        auto r =
            std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
        grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));
        w = r;
    }  // r destroyed here; w is now expired

    REQUIRE_NOTHROW(grid.relocate_animal(coords(2, 2), coords(2, 3), w));
    REQUIRE(grid.getTotalRabbitsAt(coords(2, 3)) == 0);
}

// ============================================================
// getTotalRabbitsAt: per-cell rabbit count (brief p.16)
// ============================================================

TEST_CASE("getTotalRabbitsAt returns 0 for an empty cell", "[grid][total-rabbits-at]") {
    Grid grid(5, 5);
    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 0);
}

TEST_CASE("getTotalRabbitsAt returns 1 for a single registered rabbit",
          "[grid][total-rabbits-at]") {
    // Smallest non-empty case under the dedicated tag for grouping.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    auto r =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));

    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 1);
}

TEST_CASE("getTotalRabbitsAt returns the correct count for multiple rabbits",
          "[grid][total-rabbits-at]") {
    // Three rabbits at the same cell. Confirms no double counting and
    // no truncation.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    std::vector<std::shared_ptr<Rabbit>> rabbits;
    for (int i = 0; i < 3; ++i) {
        rabbits.push_back(std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F,
                                                   0.0F, 0.0F, 0));
        grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(rabbits.back()));
    }

    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 3);
}

TEST_CASE("getTotalRabbitsAt filters out expired weak_ptrs", "[grid][total-rabbits-at]") {
    // Models a dead animal: Simulation has erased the shared_ptr but the
    // weak_ptr is still in Grid's occupants. lock() returns null; the
    // count must drop accordingly.
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    {
        auto r =
            std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
        grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));
        REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 1);
    }  // r destroyed here

    REQUIRE(grid.getTotalRabbitsAt(coords(2, 2)) == 0);
}

// --- getNumRabbits / getNumFoxes ---

TEST_CASE("getNumRabbits and getNumFoxes on empty grid are zero", "[grid][num-animals]") {
    Grid grid(4, 4);
    REQUIRE(grid.getNumRabbits() == 0);
    REQUIRE(grid.getNumFoxes() == 0);
}

TEST_CASE("getNumRabbits sums over all cells", "[grid][num-animals]") {
    Grid grid(5, 5);
    Rng rng(1);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r1 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(0, 0), 0.5F, 0.5F, 0.0F, 0);
    auto r2 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 3), 0.5F, 0.5F, 0.0F, 0);
    auto r3 =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(4, 4), 0.5F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(0, 0), std::weak_ptr<Animal>(r1));
    grid.register_animal(coords(2, 3), std::weak_ptr<Animal>(r2));
    grid.register_animal(coords(4, 4), std::weak_ptr<Animal>(r3));

    REQUIRE(grid.getNumRabbits() == 3);
    REQUIRE(grid.getNumFoxes() == 0);
}

TEST_CASE("getNumRabbits drops when animals expire", "[grid][num-animals]") {
    Grid grid(3, 3);
    Rng rng(1);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    {
        auto r =
            std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(1, 1), 0.5F, 0.5F, 0.0F, 0);
        grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(r));
        REQUIRE(grid.getNumRabbits() == 1);
    }  // rabbit dies here
    REQUIRE(grid.getNumRabbits() == 0);
}

// --- getTotalFoxesAt (§3 per-cell fox counter) ------------------------------

TEST_CASE("getTotalFoxesAt returns 0 on an empty cell", "[grid][total-foxes-at]") {
    Grid grid(3, 3);
    REQUIRE(grid.getTotalFoxesAt(coords(1, 1)) == 0);
}

TEST_CASE("getTotalFoxesAt ignores rabbits on the cell", "[grid][total-foxes-at]") {
    // Species filter: rabbit on cell must not bump the fox counter.
    Grid grid(3, 3);
    Rng rng(0);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto r =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(1, 1), 0.5F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(1, 1), std::weak_ptr<Animal>(r));

    REQUIRE(grid.getTotalFoxesAt(coords(1, 1)) == 0);
    REQUIRE(grid.getTotalRabbitsAt(coords(1, 1)) == 1);
}

// Tests with an actual Fox instance will come in next commit

// --- getRandomValidTile (§3 species-agnostic spawn helper) ------------------

TEST_CASE("getRandomValidTile respects Rabbit::kBlockedTiles",
          "[grid][random-valid-tile]") {
    // Pulls the blocked list from the species static so the test
    // tracks the source of truth. If the species' blocked list ever
    // changes, no hardcoded literal to update here.
    Grid grid(10, 10);
    Rng rng(42);
    grid.setLandTypeAt(coords(0, 0), LandType::Water);
    grid.setLandTypeAt(coords(1, 0), LandType::Bush);
    grid.setLandTypeAt(coords(2, 0), LandType::Grass);

    for (int i = 0; i < 50; ++i) {
        coords c = grid.getRandomValidTile(Rabbit::kBlockedTiles, rng);
        for (LandType blocked : Rabbit::kBlockedTiles) {
            REQUIRE(grid.getLandTypeAt(c) != blocked);
        }
    }
}

// TODO: analogous test for Fox::kBlockedTiles lands with the Fox class.

TEST_CASE("getRandomValidTile with empty blocked list permits any tile",
          "[grid][random-valid-tile]") {
    Grid grid(3, 3);
    Rng rng(1);
    // No cells blocked; any tile is valid. Assert the call
    // succeeds and returns an in-bounds coord.
    coords c = grid.getRandomValidTile({}, rng);
    REQUIRE(c.first >= 0);
    REQUIRE(c.first < 3);
    REQUIRE(c.second >= 0);
    REQUIRE(c.second < 3);
}

TEST_CASE("getRandomValidTile throws when no valid tiles exist", "[grid][random-valid-tile]") {
    Grid grid(2, 2);
    Rng rng(1);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            grid.setLandTypeAt(coords(x, y), LandType::Water);
        }
    }
    REQUIRE_THROWS_AS(grid.getRandomValidTile({LandType::Water}, rng), std::runtime_error);
}

// --- find_libidinous_animal_at (brief §2.4) ---------------------------------

namespace {
/// Genes forcing a rabbit with typical starting state (high energy, low
/// thirst, high libido) into the Libidinous state through seek(). Threshold
/// below starting libido = 1.0, above-threshold energy, below-threshold
/// thirst are all that's required.
Genes libidinous_genes_for_grid() {
    return Genes{/*action_delay=*/5.0F,
                 /*energy_threshold=*/0.1F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.5F,
                 /*libido_change_per_tick=*/0.01F,
                 /*restlessness=*/0.0F};
}

/// Genes routing a rabbit with low energy into Hungry (non-libidinous).
Genes non_libidinous_genes_for_grid() {
    return Genes{/*action_delay=*/5.0F,
                 /*energy_threshold=*/0.5F,
                 /*thirst_threshold=*/0.9F,
                 /*libido_threshold=*/0.99F,
                 /*libido_change_per_tick=*/0.0F,
                 /*restlessness=*/0.0F};
}

/// Promotes Animal::apply_mating so a test can drive a candidate mate into
/// the mated_this_tick state without going through the full interact path.
class LibidinousRabbitHarness : public Rabbit {
   public:
    using Animal::apply_mating;
    using Rabbit::Rabbit;
};
}  // namespace

TEST_CASE("find_libidinous_animal_at returns the libidinous rabbit on a cell",
          "[grid][find-libidinous-animal]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_for_grid(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    auto mate = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_for_grid(),
                                         coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(mate));
    caller->seek();  // -> Libidinous
    mate->seek();    // -> Libidinous

    auto found = grid.find_libidinous_animal_at(coords(2, 2), Species::Rabbit, *caller);

    REQUIRE(found != nullptr);
    REQUIRE(found.get() == mate.get());
}

TEST_CASE("find_libidinous_animal_at returns nullptr on an empty cell",
          "[grid][find-libidinous-animal]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_for_grid(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    caller->seek();

    auto found = grid.find_libidinous_animal_at(coords(3, 3), Species::Rabbit, *caller);

    REQUIRE(found == nullptr);
}

TEST_CASE("find_libidinous_animal_at skips non-libidinous rabbits",
          "[grid][find-libidinous-animal]") {
    // Two rabbits on the cell: caller is Libidinous, other is Hungry (low
    // energy). Helper filters the non-libidinous one; no eligible mate.
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_for_grid(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    auto other = std::make_shared<Rabbit>(grid, pool, births, non_libidinous_genes_for_grid(),
                                          coords(2, 2), 0.2F, 0.0F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(other));
    caller->seek();  // -> Libidinous
    other->seek();   // -> Hungry

    auto found = grid.find_libidinous_animal_at(coords(2, 2), Species::Rabbit, *caller);

    REQUIRE(found == nullptr);
}

TEST_CASE("find_libidinous_animal_at excludes self", "[grid][find-libidinous-animal]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_for_grid(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(caller));
    caller->seek();

    auto found = grid.find_libidinous_animal_at(coords(2, 2), Species::Rabbit, *caller);

    REQUIRE(found == nullptr);
}

// --- find_alive_animal_at (§3 Grid helper) ----------------------------------

TEST_CASE("find_alive_animal_at returns the alive rabbit on a cell", "[grid][find-alive-animal]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 0.5F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(rabbit));

    auto found = grid.find_alive_animal_at(coords(2, 2), Species::Rabbit);
    REQUIRE(found != nullptr);
    REQUIRE(found.get() == rabbit.get());
}

TEST_CASE("find_alive_animal_at returns nullptr on an empty cell", "[grid][find-alive-animal]") {
    Grid grid(5, 5);
    auto found = grid.find_alive_animal_at(coords(3, 3), Species::Rabbit);
    REQUIRE(found == nullptr);
}

TEST_CASE("find_alive_animal_at filters by species", "[grid][find-alive-animal]") {
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 0.5F, 0.5F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(rabbit));

    REQUIRE(grid.find_alive_animal_at(coords(2, 2), Species::Fox) == nullptr);
    REQUIRE(grid.find_alive_animal_at(coords(2, 2), Species::Rabbit) != nullptr);
}

TEST_CASE("find_alive_animal_at skips expired weak_ptrs", "[grid][find-alive-animal]") {
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    Grid grid(5, 5);
    {
        auto r =
            std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 1.0F, 0.0F, 0.0F, 0);
        grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(r));
        REQUIRE(grid.find_alive_animal_at(coords(2, 2), Species::Rabbit) != nullptr);
    }  // r destroyed; weak_ptr expires

    REQUIRE(grid.find_alive_animal_at(coords(2, 2), Species::Rabbit) == nullptr);
}

TEST_CASE("find_alive_animal_at filters Dead animals", "[grid][find-alive-animal]") {
    // Rabbit is driven into Dead by setting thirst above the death
    // threshold and calling update() once; this avoids needing the
    // §3 apply_death mutator for this test.
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto rabbit =
        std::make_shared<Rabbit>(grid, pool, births, Genes{}, coords(2, 2), 0.5F, 1.5F, 0.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(rabbit));

    rabbit->update();  // thirst already >= 1.0 => marks Dead
    REQUIRE(rabbit->state() == Animal::State::Dead);
    REQUIRE(grid.find_alive_animal_at(coords(2, 2), Species::Rabbit) == nullptr);
}

TEST_CASE("find_libidinous_animal_at skips rabbits that already mated this tick",
          "[grid][find-libidinous-animal]") {
    // Two libidinous rabbits same cell; flag the candidate mate through the
    // test harness to simulate a mid-tick post-mating state. Query returns
    // nullptr because the only candidate is already flagged.
    Grid grid(5, 5);
    Rng rng(42);
    ThreadLocalRng pool(rng, 1);
    std::vector<std::shared_ptr<Animal>> births;
    auto caller = std::make_shared<Rabbit>(grid, pool, births, libidinous_genes_for_grid(),
                                           coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    auto mate = std::make_shared<LibidinousRabbitHarness>(
        grid, pool, births, libidinous_genes_for_grid(), coords(2, 2), 1.0F, 0.0F, 1.0F, 0);
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(caller));
    grid.register_animal(coords(2, 2), std::weak_ptr<Animal>(mate));
    caller->seek();
    mate->seek();
    mate->apply_mating();  // flag mate as already-mated

    auto found = grid.find_libidinous_animal_at(coords(2, 2), Species::Rabbit, *caller);

    REQUIRE(found == nullptr);
}
