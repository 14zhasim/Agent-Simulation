add_library(SimulationLib STATIC Animal.cpp CsvWriter.cpp DistributedSimulation.cpp
            Fox.cpp Grid.cpp Rabbit.cpp Simulation.cpp Statistics.cpp utils.cpp)
target_include_directories(SimulationLib PUBLIC "${CMAKE_SOURCE_DIR}/Simulation/include")
target_link_libraries(SimulationLib PUBLIC OpenMP::OpenMP_CXX MPI::MPI_CXX)