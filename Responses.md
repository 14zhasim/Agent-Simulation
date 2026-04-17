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
