add_executable(TestSimulation TestSimulation.cpp TestGrid.cpp)
target_link_libraries(TestSimulation PUBLIC SimulationLib Catch2 Catch2::Catch2WithMain)
