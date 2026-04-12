#include "Simulation.hpp"

Simulation::Simulation(Grid &grid) : grid(grid){};

void Simulation::run(int timesteps) {
    for (int i = 0; i < timesteps; i++) {
        grid.step();
        if (i % printInterval == 0) {
            grid.printGrid();
            std::cout << "Grass: " << grid.count_available_grass() << std::endl;
        }
    }
}
