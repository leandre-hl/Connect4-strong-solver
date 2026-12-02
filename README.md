[🇫🇷 Français](README.fr.md) | [🇬🇧 English](README.md)

# Connect Four — Strong AI Solver

A Connect Four solver written in C, following Pascal Pons's tutorial [Solving Connect 4: how to build a perfect AI](http://blog.gamesolver.org/solving-connect-four/).

## Current status

- **Done:** 7 × 6 board representation using 64-bit bitboards (with one sentinel bit per column).
- **Done:** bitboard move generation, position updates and win detection.
- **Done:** negamax search.
- **Done:** alpha-beta pruning, with both strong-score and weak (win/draw/loss) modes.
- **Available:** command-line solver and benchmark runner using Pascal Pons's test protocol.

The solver currently searches legal moves recursively. Negamax changes the point of view at each ply, so a child's score is negated; alpha-beta passes the window `[-beta, -alpha]` to the child and cuts off a branch when `alpha >= beta`.

## Roadmap

1. ~~Implement the `Position` bitboard representation.~~
2. ~~Implement negamax and alpha-beta search.~~
3. Improve search performance by adding move ordering, a transposition table, iterative deepening and null-window search, losing-move pruning, move sorting and lower bounds.
4. Add a command-line player using the solver.

## Project structure

```text
connect4/
├── Makefile
├── bench/
│   ├── bench.sh
│   └── data/              (test sets, downloaded by `make data`)
├── include/
│   ├── game.h
│   ├── solver.h
│   └── user_interface.h
└── src/
    ├── game.c
    ├── main_play.c
    ├── main_solver.c
    ├── solver.c
    └── user_interface.c
```

- `src/game.c`: bitboard representation, legal moves, position updates and win detection.
- `src/solver.c`: negamax with alpha-beta pruning.
- `src/main_solver.c`: command-line interface for the benchmark protocol.
- `src/user_interface.c` and `src/main_play.c`: terminal board display and two-player game.
- `bench/bench.sh`: runs test sets, checks scores, displays performance statistics and optionally writes CSV files.
- `Makefile`: build and benchmark targets.

## Build and run

The project uses GCC and Make.

```bash
make            # build the game and solver in optimized Release mode
make solver     # build only the solver
make run        # build and play a two-player game
make debug      # build both programs with -O0 and address/undefined-behavior sanitizers
make clean      # remove the build/ directory
```

The solver executable is `build/release/c4solver`.

## Benchmark

The benchmark follows Pascal Pons's test protocol. Each test file contains positions as sequences of played columns (`1` = leftmost column, e.g. `4453`) and their expected scores. The solver reads one position per line on standard input and prints:

```text
<position> <score> <explored_nodes> <time_in_microseconds>
```

The runner checks the returned score against the expected score. In strong mode, the score must match exactly; in weak mode, only its sign (win, draw or loss) is checked.

### Make targets

```bash
make data                                      # download the six test sets into bench/data/
make bench                                    # run all available test sets
make bench LIMIT=100                          # run only the first 100 positions in each set
make bench SET=End-Easy LIMIT=100              # run 100 positions from one test set
make bench SET=Begin-Hard                      # run the complete Begin-Hard set
make bench WEAK=1                              # check only win/draw/loss (passes -w to solver)
make bench STEP=2 LABEL="alpha-beta"           # record the tutorial step and a free-form label
make bench RESULTS=bench/alpha-beta.csv        # choose the summary CSV file
make bench PERPOS=bench/per_position.csv       # also save the result of every position
```

`SET` accepts these names (or the corresponding file names):

| Alias | Test file |
|---|---|
| `End-Easy` | `Test_L3_R1` |
| `Middle-Easy` | `Test_L2_R1` |
| `Middle-Medium` | `Test_L2_R2` |
| `Begin-Easy` | `Test_L1_R1` |
| `Begin-Medium` | `Test_L1_R2` |
| `Begin-Hard` | `Test_L1_R3` |

`LIMIT` applies to each selected set, not to the total number of positions. Without `SET`, all six sets are run. The test data can be downloaded again with `make data`.

### Understanding the output

The summary table reports, for each set:

- **Done:** number of positions processed / number expected.
- **Errors:** number of positions whose score is incorrect (or whose output position is misaligned).
- **Mean time:** average solving time per position.
- **Mean nb pos:** average number of explored search nodes per position.
- **K pos/s:** search throughput in thousands of nodes per second (despite the abbreviated column name, this is a node rate).

A successful run processes every selected position and reports zero errors. The process exit status is non-zero if a score is wrong, output is incomplete, or extra output is produced.

The default summary file is `bench/results.csv`. Each benchmark run appends one row per test set; the file uses `;` as its separator and can be opened in Excel or LibreOffice. `PERPOS` writes a separate file with one row per position, including expected and actual scores, node count and runtime.

### Running the benchmark script directly

You can also bypass Make and call the runner directly:

```bash
bench/bench.sh -h
bench/bench.sh -n 100 End-Easy
bench/bench.sh -w -n 100 Begin-Hard
bench/bench.sh -s build/release/c4solver -o bench/results.csv -e 2 -l "alpha-beta"
```

Useful options: `-n` limits the number of positions per set, `-t` sets a time limit in seconds per set, `-w` enables weak mode, `-o` selects the summary CSV, `-p` writes per-position results, `-e` records the tutorial step and `-l` records a label.
