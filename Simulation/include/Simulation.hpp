#pragma once

#include "Grid.hpp"

class Simulation {
   public:
    // explicit prevents accidental implicit conversion; without it, C++ would
    // allow e.g. `Simulation sim = grid;` to silently construct a Simulation
    // from a Grid, which is almost never intentional.
    explicit Simulation(Grid &grid);

    /**
     * Run the simulation for a number of timesteps
     *
     * @param timesteps The number of timesteps to run the simulation for.
     */
    void run(int timesteps);

   private:
    Grid grid;
    int printInterval = 10;
};
