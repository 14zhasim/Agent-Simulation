add_library(SimulationLib STATIC Animal.cpp CsvWriter.cpp Fox.cpp Grid.cpp
            Rabbit.cpp Simulation.cpp Statistics.cpp utils.cpp)
target_include_directories(SimulationLib PUBLIC "${CMAKE_SOURCE_DIR}/Simulation/include")