#include <omp.h>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <vector>

#include "CsvWriter.hpp"
#include "Fox.hpp"
#include "Genes.hpp"
#include "Grid.hpp"
#include "Rabbit.hpp"
#include "SimConfig.hpp"
#include "Simulation.hpp"
#include "utils.hpp"

namespace {

Genes random_seed_genes(Rng& rng) {
    std::uniform_real_distribution<float> uniform01(0.0F, 1.0F);
    std::normal_distribution<float> libido_change(0.08F, 0.01F);
    std::normal_distribution<float> action_delay(15.0F, 3.0F);

    Genes g{};
    g.energy_threshold = uniform01(rng);
    g.thirst_threshold = uniform01(rng);
    g.libido_threshold = uniform01(rng);
    g.restlessness = uniform01(rng);
    g.libido_change_per_tick = std::max(0.0001F, libido_change(rng));
    g.action_delay = std::max(0.5F, action_delay(rng));
    return g;
}

}  // namespace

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
    // mutation. Non-obvious failures (e.g. pond fragmentation squeezing
    // later ponds) are still caught by the exception handler below.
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

        // Ponds first so each pond gets first pick of contiguous Ground
        // space and is most likely to fill to its requested size.
        for (std::size_t i = 0; i < cfg.num_ponds; ++i) {
            grid.placeWater(cfg.pool_size, rng);
        }
        grid.placeNTiles(cfg.num_grass, LandType::Grass, rng);
        grid.placeNTiles(cfg.num_bush, LandType::Bush, rng);

        // Pre-compute spawn positions on the local grid while it is
        // still mutable; the grid moves into Simulation next. Each
        // species draws from its own blocked list (brief §3.1,
        // §3.2), so rabbits can now spawn on grass and bush while
        // foxes are restricted to ground and grass.
        std::vector<coords> rabbit_positions;
        rabbit_positions.reserve(cfg.num_rabbits);
        for (std::size_t i = 0; i < cfg.num_rabbits; ++i) {
            rabbit_positions.push_back(grid.getRandomValidTile(Rabbit::kBlockedTiles, rng));
        }
        std::vector<coords> fox_positions;
        fox_positions.reserve(cfg.num_foxes);
        for (std::size_t i = 0; i < cfg.num_foxes; ++i) {
            fox_positions.push_back(grid.getRandomValidTile(Fox::kBlockedTiles, rng));
        }

        const std::filesystem::path out_dir = "outputs/section_4";
        std::filesystem::create_directories(out_dir);
        const std::filesystem::path out_path = out_dir / cfg.output_file;
        std::ofstream out_file(out_path);
        if (!out_file) {
            std::cerr << "Error: could not open " << out_path << " for writing\n";
            return 1;
        }
        CsvWriter writer(out_file);

        Simulation sim(std::move(grid), rng, writer, cfg.output_interval,
                       cfg.visualisation_delay_ms);

        // Draw genes into a named variable before the call so the
        // evaluation order of the two RNG-consuming draws (genes here,
        // transient levels inside add_rabbit / add_fox) is
        // deterministic under a fixed seed.
        for (std::size_t i = 0; i < cfg.num_rabbits; ++i) {
            const Genes g = random_seed_genes(rng);
            sim.add_rabbit(rabbit_positions[i], g);
        }
        for (std::size_t i = 0; i < cfg.num_foxes; ++i) {
            const Genes g = random_seed_genes(rng);
            sim.add_fox(fox_positions[i], g);
        }

        const double t_start = omp_get_wtime();
        sim.run(cfg.timesteps);
        const double t_end = omp_get_wtime();
        std::cout << "Simulation run time: " << (t_end - t_start) << " s" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
