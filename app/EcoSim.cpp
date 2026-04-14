#include <exception>
#include <iostream>
#include <random>

#include "Grid.hpp"
#include "SimConfig.hpp"

int main(int argc, char** argv) {
    bool show_help = false;
    SimConfig cfg;
    try {
        cfg = parse_args(argc, argv, show_help);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n"
                  << "Run with -h for usage.\n";
        return 1;
    }

    if (show_help) {
        print_help(std::cout);
        return 0;
    }

    // Necessary (but not sufficient) feasibility check: reject obvious
    // over-requests up front with a clear message before any partial grid
    // mutation. Non-obvious failures (e.g. pond fragmentation squeezing later
    // ponds) are still caught by the exception handler below.
    const std::size_t total_requested =
        cfg.num_grass + cfg.num_bush + cfg.num_ponds * cfg.pool_size;
    const std::size_t total_cells = cfg.grid_width * cfg.grid_height;
    if (total_requested > total_cells) {
        std::cerr << "Error: requested " << total_requested << " tiles on a " << cfg.grid_width
                  << "x" << cfg.grid_height << " grid (" << total_cells
                  << " cells). Reduce -g/-b/-p/-s.\n";
        return 1;
    }

    std::random_device rd;
    std::mt19937 rng(rd());

    try {
        Grid grid(cfg.grid_width, cfg.grid_height);

        // Ponds first so each pond gets first pick of contiguous Ground space
        // and is most likely to fill to its requested size. Separate pond
        // calls may produce visually-merged water bodies if their seed tiles
        // happen to land adjacent; the brief does not require pond separation
        // and flood-fill within each call remains contiguous, so this outcome is
        // accepted.
        for (std::size_t i = 0; i < cfg.num_ponds; ++i) {
            grid.placeWater(cfg.pool_size, rng);
        }
        grid.placeNTiles(cfg.num_grass, LandType::Grass, rng);
        grid.placeNTiles(cfg.num_bush, LandType::Bush, rng);

        grid.printGrid();
    } catch (const std::exception& e) {
        std::cerr << "Error setting up grid: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
