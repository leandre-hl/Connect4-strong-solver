[🇫🇷 Français](README.fr.md) | [🇬🇧 English](README.md)

# Connect 4 — Strong Solver

A Connect 4 solver written in C, following Pascal Pons' tutorial [Solving Connect 4: How to Build a Perfect AI](http://blog.gamesolver.org/solving-connect-four/).

## Current Status

- **Completed:** 7 × 6 board representation using 64-bit bitboards (with one sentinel bit per column).
- **Completed:** Move generation, position updates and win detection using bitboards.
- **Completed:** Negamax search.
- **Completed:** Alpha-beta pruning, with exact score (`strong`) and win/draw/loss (`weak`) modes.
- **Available:** Command-line solver and benchmark runner compatible with Pascal Pons' test protocol.

The solver recursively explores legal moves. Negamax changes perspective after each ply, so the child's score is negated. Alpha-beta passes the window `[-beta, -alpha]` to the child and stops exploring a branch when `alpha >= beta`.

## Roadmap

1. ~~Negamax and bitboards~~
2. ~~Alpha-beta pruning~~
3. ~~Basic move ordering~~
4. ~~Upper bound transposition table~~
5. ~~Null window search~~
6. ~~Avoid direct losing moves~~
7. ~~Better move ordering~~
8. ~~Improved transposition tables~~
9. ~~Lower-bound transposition table~~
10. ~~Multithreading~~
11. ~~Mirror positions~~ (dropped because it does not help)
12. ~~Better parallelism (Young Brothers Wait)~~
13. ~~Threat heuristics (even/odd threats)~~
14. ~~Better implementation of the AI's best move, without evaluating every move~~
15. ~~Low-level optimizations~~
16. ~~Only explore half the moves when pos is symmetric~~
17. ~~Threat parity move ordering~~ (dropped because it does not help)
18. Opening book


## Project Structure

```text
connect4/
├── Makefile               (build rules and benchmark targets)
├── bench/
│   ├── bench.sh           (runs test sets, checks scores, displays performance statistics and can generate CSV files)
│   └── data/              (test sets, downloaded with `make data`)
├── include/
│   ├── ai_player.h
│   ├── game.h
│   ├── move_ordering.h
│   ├── parallel_solver.h
│   ├── solver.h
│   └── user_interface.h
└── src/
    ├── ai_player.c        (computer opponent built on the solver)
    ├── game.c             (bitboard representation, legal moves, position updates and win detection)
    ├── main_play.c
    ├── main_solver.c      (command-line interface following the benchmark protocol)
    ├── move_ordering.c
    ├── parallel_solver.c  (multithreaded solver)
    ├── solver.c
    └── user_interface.c   (terminal board display and two-player game)
```

## Building and Running

The project uses GCC and Make.

```bash
make            # builds the game and solver in optimized Release mode
make solver     # builds only the solver
make run        # builds and starts a two-player game
make run-ai     # builds and starts a game against the solver
make debug      # builds both programs with -O0 and address/undefined behavior sanitizers
make clean      # removes the build/ directory
```

The solver executable is `build/release/c4solver`.

## Multithreading

The solver can use several threads (ABDADA with Young Brothers Wait over a shared lock-free transposition table; see [parallel_solver.h](include/parallel_solver.h)). The result is identical to the sequential solver. The threads are created once and only woken up when a position needs more than a thousand nodes, so easy positions cost no more than with the sequential solver.

```bash
build/release/c4solver < positions.txt          # sequential (default)
build/release/c4solver -j 8 < positions.txt     # 8 threads
build/release/c4solver -w -j 8 < positions.txt  # weak mode, 8 threads
make bench SET=Begin-Medium LIMIT=20 THREADS=8  # benchmark with 8 threads
```

## Playing against the solver

```bash
make run-ai                         # you are YELLOW and play first
make run-ai ARGS="--second"         # the solver plays first, you are RED
make run-ai ARGS="-j 8"             # the solver uses 8 threads
make run-ai ARGS="--exact"          # show the exact score of every move (slower)
make run                            # two human players
```

Enter a column number (`0`-`6`) on your turn. After each move the solver shows its evaluation of every column (positive = the player to move wins, negative = loses). Against the solver, you can also type `s` instead of a column: the solver then shows the same evaluation for your own moves, and you can choose your move afterwards. The solver always uses the strong solver, so it plays perfectly, but the first moves of a game can take minutes to solve (much less with `-j 8`); later moves are fast.

To save time, only the chosen move is solved exactly. The solver first solves a central column, then checks each other move with a single null-window search ("does it beat the best score so far?"), and solves it exactly only if it does. A move that does not beat the best score is shown with an upper bound, e.g. `≤ -2`. This is 1.5 to 10 times faster than solving every move, and the chosen move is the same. With `--exact`, every score is exact.

## Benchmarking

The benchmark follows Pascal Pons' test protocol. Each file contains positions represented as sequences of played columns (`1` = leftmost column, e.g. `4453`), along with their expected scores. The solver reads one position per line from standard input and outputs:

```text
<position> <score> <nodes_explored> <time_in_microseconds>
```

The runner compares the computed score with the expected score. In strong mode, the score must match exactly; in weak mode, only its sign (win, draw or loss) is checked.

### Make Targets

```bash
make data                                      # downloads the six test sets into bench/data/
make bench                                     # runs all available test sets
make bench LIMIT=100                           # tests only the first 100 positions of each set
make bench SET=End-Easy LIMIT=100               # tests 100 positions from a single set
make bench SET=Begin-Hard                       # tests the entire Begin-Hard set
make bench WEAK=1                               # checks only win/draw/loss (passes -w to the solver)
make bench THREADS=8                            # runs the solver with 8 threads
make bench STEP=2 LABEL="alpha-beta"            # records the tutorial step and a custom label
make bench RESULTS=bench/alpha-beta.csv         # selects the summary CSV file
make bench PERPOS=bench/per_position.csv        # also records the results of each individual position
```

`SET` accepts the following aliases (or the corresponding test filenames):

| Alias | Test file |
|---|---|
| `End-Easy` | `Test_L3_R1` |
| `Middle-Easy` | `Test_L2_R1` |
| `Middle-Medium` | `Test_L2_R2` |
| `Begin-Easy` | `Test_L1_R1` |
| `Begin-Medium` | `Test_L1_R2` |
| `Begin-Hard` | `Test_L1_R3` |

`LIMIT` applies to each selected test set, not to the total number of positions. Without `SET`, all six test sets are run. Test data can be downloaded again using `make data`.

### Understanding the Results

The summary table displays the following metrics for each test set:

- **Done:** number of positions processed / total expected positions.
- **Errors:** number of incorrect scores (or output lines that do not match the expected positions).
- **Mean time:** average solving time per position.
- **Mean nb pos:** average number of search nodes explored per position.
- **K pos/s:** search throughput in thousands of nodes per second (despite the abbreviated column name, this is a node throughput metric).

A successful benchmark processes all selected positions and reports zero errors. The program returns a non-zero exit code if a score is incorrect, the output is incomplete or extra lines are produced.

The default summary file is `bench/results.csv`. Each run appends one row per test set; fields are separated by `;`, allowing the file to be opened in Excel or LibreOffice. `PERPOS` generates a separate file containing one row per position, including the expected and computed scores, node count and solving time.

### Running the Benchmark Script Directly

You can also bypass Make and invoke the script directly:

```bash
bench/bench.sh -h
bench/bench.sh -n 100 End-Easy
bench/bench.sh -w -n 100 Begin-Hard
bench/bench.sh -s build/release/c4solver -o bench/results.csv -e 2 -l "alpha-beta"
```

Useful options: `-n` limits the number of positions per test set, `-t` sets a time limit in seconds per test set, `-w` enables weak mode, `-o` selects the summary CSV file, `-p` records per-position results, `-e` specifies the tutorial step and `-l` adds a custom label.
