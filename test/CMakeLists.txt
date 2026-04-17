add_executable(TestSimulation TestSimulation.cpp TestGrid.cpp TestEcoSimArgs.cpp
               TestAnimal.cpp TestRabbit.cpp TestFox.cpp TestStatistics.cpp
               TestCsvWriter.cpp TestParallelism.cpp
               ${CMAKE_SOURCE_DIR}/app/SimConfig.cpp)
target_include_directories(TestSimulation PRIVATE ${CMAKE_SOURCE_DIR}/app)
target_link_libraries(TestSimulation PUBLIC SimulationLib Catch2 Catch2::Catch2WithMain)
