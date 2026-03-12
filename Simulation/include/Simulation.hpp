#pragma once

#include "Grid.hpp"

class Simulation
{
public:
  Simulation(Grid &grid);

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
