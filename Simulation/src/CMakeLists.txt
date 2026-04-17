add_library(SimulationLib STATIC Animal.cpp Fox.cpp Grid.cpp Rabbit.cpp Simulation.cpp utils.cpp)
target_include_directories(SimulationLib PUBLIC "${CMAKE_SOURCE_DIR}/Simulation/include")