# EcoSim

An agent-based ecological simulation of rabbits and foxes on a 2D grid. Animals move, eat, drink, reproduce, and die according to heritable genetic traits; foxes hunt rabbits, and rabbits flee from foxes. The simulation tracks how populations and genetic traits evolve over time through natural selection and genetic drift.

## What this repository is for

This project implements a configurable predator-prey simulation suitable for exploring questions such as:

- How do rabbit and fox populations interact over hundreds or thousands of timesteps?
- Which heritable traits (energy threshold, action delay, restlessness, etc.) undergo genertic drift or are selected for under different environmental pressures?
- How does the balance of terrain (grass, bush, water) affect carrying capacity and population stability?

Population counts and per-trait statistics (mean and standard deviation) are written to a CSV file at a configurable interval, allowing downstream analysis and plotting.

## Requirements

| Dependency | Minimum version | Purpose |
|---|---|---|
| g++ | C++17-capable | Compilation |
| CMake | 3.21 | Build system |
| Catch2 | v3 | Unit tests (fetched automatically by CMake) |
| OpenMP | — | Shared-memory parallelism (required for build; see Parallelism below) |
| MPI | — | Distributed runs (optional; not yet wired into the build) |

On Ubuntu 22.04 all required tools are available via `apt`:

```bash
sudo apt-get install -y cmake g++ libopenmpi-dev
```

Catch2 is fetched automatically during the CMake configure step — no manual install needed.

## Building

From the repository root:

```bash
cmake -B build
cmake --build build
```

This produces two executables under `build/bin/`:

| Executable | Purpose |
|---|---|
| `./build/bin/EcoSim` | Main simulation application |
| `./build/bin/TestSimulation` | Catch2 unit test suite |

## Running the simulation

```
./build/bin/EcoSim [options]
```

Every flag takes exactly one value and flags may appear in any order. Running with no flags (or with `-h`) prints the help message and exits.

### Flags

| Flag | Description | Default |
|---|---|---|
| `-h` | Print help and exit | — |
| `-N <int>` | Grid width | 20 |
| `-M <int>` | Grid height | 20 |
| `-r <int>` | Initial rabbit population | 0 |
| `-f <int>` | Initial fox population | 0 |
| `-g <int>` | Grass tiles to scatter at start | 50 |
| `-b <int>` | Bush tiles to scatter at start | 30 |
| `-p <int>` | Number of water ponds | 3 |
| `-s <int>` | Tiles per pond | 10 |
| `-t <int>` | Total timesteps to simulate | 1000 |
| `-i <int>` | Timesteps between each output | 100 |
| `-d <int>` | Milliseconds to pause between outputs (for live viewing) | 0 |
| `-o <name>` | Output CSV filename (written to `outputs/section_4/<name>`) | `output.csv` |

### Examples

Minimal run — 20×20 grid, 10 rabbits, no foxes, 500 steps:

```bash
./build/bin/EcoSim -r 10 -t 500 -o minimal.csv
```

Predator-prey run on a larger grid:

```bash
./build/bin/EcoSim -N 30 -M 30 -r 30 -f 5 -g 100 -b 50 -p 3 -s 10 -t 3000 -i 100 -o drift.csv
```

Live monitoring (grid reprints every 200 steps with a 500 ms pause):

```bash
./build/bin/EcoSim -N 20 -M 20 -r 20 -f 3 -t 1000 -i 200 -d 500 -o live.csv
```

## Output

Each run writes a CSV file to `outputs/section_4/<output_file>`. The file has one header row followed by one data row per output interval (plus a final row at the last timestep).

Columns: `time`, `grass`, then for each species (rabbits, then foxes): population count and mean/standard deviation for each of the six heritable traits — action delay, libido growth, thirst threshold, energy threshold, libido threshold, and restlessness.

Trait statistics are written as `(mean, std)` tuples, for example:

```
time, grass, rabbit_population, rabbit_action_delay, ...
0, 100, 30, (15.0, 3.35), ...
100, 93, 29, (15.2, 3.97), ...
```

## Generating plots

The provided `GeneratePlots.py` script reads a CSV output file and produces one PNG plot per column (15 plots total), each showing how that property evolves over time with error bars representing one standard deviation.

### 1. Install matplotlib

```bash
sudo apt-get install -y python3-matplotlib
```

### 2. Run the simulation to produce a CSV

```bash
./build/bin/EcoSim -N 30 -M 30 -r 30 -f 5 -g 100 -b 50 -p 3 -s 10 -t 3000 -i 100 -o drift.csv
```

The CSV is written to `outputs/section_4/drift.csv`.

### 3. Generate the plots

```bash
python3 GeneratePlots.py outputs/section_4/drift.csv
mv *_plot.png outputs/section_4/
```

This moves all 15 PNGs into `outputs/section_4/` alongside the CSV.

### Interpreting the plots

Each trait plot shows the population mean as a line with ±1 standard deviation as error bars. Disappearing error bars indicate the population genetic diversity has collapsed — either through a population bottleneck (few survivors all share similar genes) or extinction (a single remaining animal has std = 0 by definition). This is expected behaviour under strong predation pressure, not a plotting error.

## Parallelism

The simulation uses OpenMP to parallelise the per-tick hot loops. The build links `OpenMP::OpenMP_CXX` to every target, so pragmas are active by default with no extra flags needed.

### Which loops are parallelised

| Loop | Clause | Why |
|---|---|---|
| `Grid::step` | `parallel for schedule(static) reduction(+:regrown)` | Per-cell regrowth is independent; the grass counter is a classic reduction target. |
| `Simulation::passive_phase` | `parallel for schedule(static)` | Each animal's passive update touches only its own transient state; balanced work. |
| `Simulation::seek_phase` | `parallel for schedule(dynamic)` | Per-animal cost is imbalanced (fox radius 15 scans ~710 tiles; rabbit radius 3 scans ~29), so dynamic scheduling balances load. |
| `Simulation::move_phase` | `parallel for schedule(static)` with per-thread relocation buffers merged serially after the barrier | Grid's per-cell occupants lists must be mutated single-threaded to avoid `std::vector` races. |

`interact_phase` and `end_of_tick` remain serial. They involve grass-eating, fox kills, and mating flag checks that need careful serialisation, and are a small fraction of total tick cost.

### Controlling thread count

OpenMP reads the standard environment variable:

```bash
OMP_NUM_THREADS=1 ./build/bin/EcoSim -r 30 -f 5 -t 1000 -o one.csv
OMP_NUM_THREADS=8 ./build/bin/EcoSim -r 30 -f 5 -t 1000 -o eight.csv
```

Run `nproc` to see how many cores the machine offers.

### Measuring speedup

Every run prints a per-phase wall-time breakdown and a whole-run time at the end:

```
Phase totals (s):
  Grid::step       0.41
  passive_phase    0.82
  seek_phase       7.15
  move_phase       2.04
  interact_phase   1.68
  end_of_tick      0.24
  threads          8
Simulation run time: 4.10 s
```

Running the same workload at two thread counts and comparing the `Simulation run time` line gives an end-to-end speedup figure. The per-phase breakdown shows where the gains come from.

Runs are reproducible at a fixed seed *and* a fixed thread count.

## Running the tests

```bash
./build/bin/TestSimulation
```

All tests should pass. To run a specific tagged subset:

```bash
./build/bin/TestSimulation "[statistics][aggregate]"
./build/bin/TestSimulation "[simulation][csv-writer]"
```

## Terrain types

| Tile | Symbol | Notes |
|---|---|---|
| Ground | `.` | Default tile; both species can walk here |
| Grass | `^` | Food source for rabbits; regrows after being eaten |
| Bush | `v` | Food source for rabbits; foxes cannot enter |
| Water | `~` | Drinking source; neither species can enter |
