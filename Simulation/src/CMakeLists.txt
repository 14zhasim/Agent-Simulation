add_library(SimulationLib STATIC Grid.cpp Simulation.cpp utils.cpp)
target_include_directories(SimulationLib PUBLIC "${CMAKE_SOURCE_DIR}/Simulation/include")