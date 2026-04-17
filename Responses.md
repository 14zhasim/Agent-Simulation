# Section 4 — Experiment Record

## Command used

```
./build/bin/EcoSim -N 30 -M 30 -r 30 -f 5 -g 100 -b 50 -p 3 -s 10 -t 3000 -i 100 -o drift.csv
```

## Parameters chosen

| Flag | Value | Rationale |
|------|-------|-----------|
| `-N 30 -M 30` | 900-cell grid | Large enough for distinct territories, small enough to stay fast |
| `-r 30` | 30 initial rabbits | Moderate starting population; avoids immediate extinction or overpopulation |
| `-f 5` | 5 initial foxes | Low enough not to immediately overwhelm the rabbits |
| `-g 100 -b 50` | 100 grass, 50 bush | Generous food supply so starvation is not the dominant death cause |
| `-p 3 -s 10` | 3 ponds, 10 tiles each | Provides water access across the grid without consuming too much ground |
| `-t 3000 -i 100` | 3000 steps, output every 100 | Long enough to observe multi-generation drift; 31 CSV rows produced |

The output CSV and plots are saved under `outputs/section_4/`.

---

# Section 5.2 — Distributed Memory Parallelism: Message Planning

The grid is divided into a 2×2 arrangement of four sub-domains:

```
Rank 0 (top-left)    | Rank 1 (top-right)
---------------------+---------------------
Rank 2 (bottom-left) | Rank 3 (bottom-right)
```

Each rank owns rows `[y_start, y_end)` and columns `[x_start, x_end)` of the global grid. Each rank has up to three neighbours: two shared edges and one shared corner diagonal.

## 1.1 — Status update and seek step

The status update (`passive_phase`) modifies each animal's energy, thirst, libido, and wait_time using only its own internal state and gene thresholds: no grid reads, no access to other animals' state. No messages are needed for this step.

The seek step requires communication. Animals call `Grid::search()` with a sense radius of up to 15 (foxes), so animals near a sub-domain boundary need terrain and occupancy data from neighbouring ranks. Before `seek_phase` begins, each rank pre-sends a boundary strip of depth 15 (the maximum sense radius across all species) to each of its neighbours using `MPI_Sendrecv`. After the exchange, seek proceeds entirely from local data — no further messages are needed during seek.

## 1.2 — Structuring a query with minimal data

A single cell's query in minimal form contains only the target cell's coordinates: two `int` values, **8 bytes**. The response carries the three fields that seek predicates test: `LandType` (serialised as `int`, 4 bytes), `rabbit_count` (`int`, 4 bytes), `fox_count` (`int`, 4 bytes) — **12 bytes** in total. Message tags distinguish these messages from other communication in the same tick.

In practice, round-trips per query are avoided entirely by using the pre-sent halo buffer described in 1.1. Each entry in the halo buffer is the same 12 byte triple. The seek predicate indexes the buffer by local cell coordinates in the same way it reads a local grid cell, so no additional code is needed to interpret the message.

## 1.3 — Move step

Animals move at most one cell per tick, so only the outermost row or column of each sub-domain can produce emigrants. After `move_phase`, each rank collects animals whose updated position falls within a neighbouring rank's territory and serialises each into an `AnimalData` struct. `AnimalData` is a type containing only `int` and `float` fields (species, position x/y, energy, thirst, libido, wait_time, state, the six gene values, and the seek target as a presence flag plus x/y coordinates). No pointers or heap allocations are sendable directly as `MPI_BYTE` with `sizeof(AnimalData)` bytes. Two rounds of `MPI_Sendrecv` handle the transfer: horizontal neighbours first (ranks 0-1 and 2-3), then vertical (ranks 0-2 and 1-3). After both rounds every animal resides on the rank that owns its current cell.

## 1.4 — Interaction step

After the move step's animal transfer, every animal is on a cell owned by its rank, so eating grass, hunting, and mating are purely local operations. Therefore, no additional messages are needed for these interactions.

The one edge case is water. An animal may be adjacent to a water tile that lies just across the boundary. The halo exchange from step 1.1 already supplies `LandType` data for those boundary cells. Since water is never consumed (unlike grass, it is an infinite resource), there is no write back required: the animal reads the water tile from the halo and satisfies its thirst locally. No additional messages are needed.

## 1.5 — Population statistics

Each rank computes local partial statistics: animal count per species, sum and sum-of-squares of each of the six heritable traits per species, and available grass tile count. These partial values are reduced to rank 0 using `MPI_Reduce` with `MPI_SUM`: 13 values per species (count + 6 sums + 6 sums-of-squares) across both species, plus one grass count, giving 27 values in total. Rank 0 then computes the global mean for each trait as `total_sum / total_count` and the standard deviation using the identity `σ = √(sum_sq / n − μ²)`. Only rank 0 writes to the output file.
