[🇫🇷 Français](README.fr.md) | [🇬🇧 English](README.md)

# Connect 4 — Strong Solver

A Connect 4 solver written in C. It computes the exact score of any position on the 7 × 6 board and plays perfectly. It follows Pascal Pons' tutorial, [Solving Connect 4: How to Build a Perfect AI](http://blog.gamesolver.org/solving-connect-four/), with a few improvements: multithreading, enhanced transposition cutoffs and an opening book.

## Score of a position

The score is given from the point of view of the player to move, assuming both players play perfectly:

- positive if they win: 22 minus the number of stones they have played when they win (the quicker the win, the higher the score);
- 0 for a draw;
- negative if they lose: the number of stones played by the winner, minus 22.

Weak mode (`weak`) only gives the result (−1, 0 or +1). It is much faster.

## Techniques

| Technique | Where | Why |
|---|---|---|
| 64-bit bitboards (one sentinel bit per column) | [game.h](include/game.h) | moves, alignment detection and keys in a few integer operations |
| Negamax with alpha-beta pruning | [solver.c](src/solver.c) | prunes the branches that cannot change the result |
| Successive null-window searches | [solver.h](include/solver.h) | each search answers "score > t?" and prunes far more than a wide window |
| Move ordering: number of threats created, then central columns | [move_ordering.c](src/move_ordering.c) | the first move tried is almost always the best one |
| Removal of directly losing moves | [game.h](include/game.h) | drops the moves that let the opponent win on their next move |
| Lock-free transposition table, lower and upper bounds | [transposition_table.h](include/transposition_table.h) | the same position is reached through many move orders |
| Canonical key (a position and its mirror share their entry) | [game.h](include/game.h) | half as many positions to solve |
| Enhanced transposition cutoffs | [solver.c](src/solver.c) | a child that is already known can cut the node without any search |
| Multithreading: ABDADA and Young Brothers Wait | [parallel_solver.h](include/parallel_solver.h) | the threads share the tree of a single search |
| Opening book | [opening_book.h](include/opening_book.h) | the first moves, the most expensive ones, are read instead of computed |

## Building

The project uses GCC and Make. `make help` lists every target and its variables.

```bash
make            # game (connect4) and solver (c4solver), optimized, in build/release/
make debug      # both in build/debug/, with -O0 and the address/undefined sanitizers
make clean      # removes build/
```

## Playing against the solver

```bash
make run-ai                         # you are YELLOW and play first
make run-ai ARGS="--second"         # the solver plays first, you are RED
make run-ai ARGS="--exact"          # show the exact score of every move (slower but still smooth)
make run-ai ARGS="-w"               # weak solver: win, draw or loss only
make run-ai ARGS="--no-book"        # without the opening book
make run-ai ARGS="-j 8"             # 8 threads (default: as many as cores)
make run                            # two human players
```

Options can be combined, e.g. `ARGS="--second -w -j 4"`. By default, the solver uses as many threads as the machine has cores.

With `-w`, the solver only computes the result of each move (+1 win, 0 draw, −1 loss), which is much faster. It still plays a winning move whenever there is one, but it no longer tells a quick win from a slow one: it therefore no longer tries to win as fast as possible, nor to delay its defeat.

On your turn, enter a column number (`0` to `6`). The solver shows its evaluation of every column: a positive score means the player to move wins, a negative score means they lose. Against the solver, you can also type `s`: the solver then shows the same evaluation for your own moves, and you choose afterwards.

By default, only the chosen move is solved exactly. The solver first solves a central column. It then checks each other move with a single null-window search ("does it beat the best score so far?"), and solves it exactly only if it does. A move that does not beat the best score is shown with an upper bound, e.g. `≤ -2`. This is 1.5 to 10 times faster, and the move played is the same. With `--exact`, every score is exact.

Without an opening book (missing file, or `--no-book`), the first moves can take from a few seconds to several minutes. With the book, they are instant (see below).

## Command-line solver

`build/release/c4solver` reads one position per line from standard input. A position is the sequence of played columns, numbered from 1 (e.g. `4453`). For each position, it writes:

```text
<position> <score> <nodes_explored> <time_in_microseconds>
```

```bash
build/release/c4solver < positions.txt              # sequential
build/release/c4solver -j 8 < positions.txt         # 8 threads
build/release/c4solver -w < positions.txt           # weak mode: win, draw or loss
build/release/c4solver --no-book < positions.txt    # without the opening book
```

With several threads, the result is identical to the sequential solver. The threads are created once, and are only woken up when a position needs more than a thousand nodes. Easy positions therefore cost no more than with the sequential solver.

## Opening book

The book stores the exact score of every non-final position with up to `D` stones. A position and its mirror are stored only once. It is saved to `opening_book.bin`, a file ignored by git.

```bash
make book                    # depth 7, as many threads as cores
make book DEPTH=6 THREADS=8  # another depth, 8 threads
```

**Usage.** If `opening_book.bin` exists in the current directory, `c4solver` and `connect4 --ai` load it at startup. Positions it contains then get their score without any search, either at the root or in the middle of a search. `c4solver --no-book` ignores it.

**Depth.** Solving time drops sharply between 6 and 7 stones: beyond 7 stones, a position is solved in about 0.1 s. With `D = 7`, the first move the AI really has to compute therefore takes only a fraction of a second. The book then holds 38,203 positions and takes 299 KB. Each extra level multiplies its size by about 3, for a barely noticeable gain.

**Generation**, in three steps:

1. **Enumeration** of the positions at depth `D`, leaving out positions that are already won.
2. **Solving.** Each thread runs a sequential solver on its own positions, and they all share **a single transposition table**. With thousands of small searches, this parallelism is almost perfect. The parallel solver, by contrast, splits each search between the threads, which wastes most of their time. On 18 threads, generation is about 18 times faster. Two details complete this scheme:
   - positions are processed in depth-first order: neighbouring positions are solved at the same time and share their subtrees in the table;
   - the first probe is centred on the score of the previous position, which is often the same, cutting the number of probes from 4–6 down to 2.
3. **Deduction** of the shallower depths by negamax, without any search.

The file is written only once everything has been computed (to a `.tmp` file, then renamed). An interrupted generation therefore never leaves an incomplete file, but it starts over from scratch. Each position takes 8 bytes: the 49-bit key followed by the 7-bit score, in a sorted array read by binary search.

## Benchmark

The benchmark follows [Pascal Pons' test protocol](http://blog.gamesolver.org/solving-connect-four/02-test-protocol/). Each test set holds 1,000 positions and their expected scores.

**The test sets are not included in the repository.** `make data` downloads them into `bench/data/`. They can also be fetched by hand from the [test protocol page](http://blog.gamesolver.org/solving-connect-four/02-test-protocol/), which links to each of them (e.g. `http://blog.gamesolver.org/data/Test_L3_R1`). The runner compares the computed score with the expected one: it must match exactly in strong mode, while only its sign is checked in weak mode.

**The opening book is ignored by default**: the timings then measure the search itself and stay comparable from one version to the next.

```bash
make data                                  # downloads the six test sets into bench/data/
make bench                                 # runs every test set
make bench SET=Begin-Hard LIMIT=100        # first 100 positions of a single set
make bench THREADS=8                       # multithreaded solver
make bench WEAK=1                          # weak mode
make bench USE_BOOK=1                      # with the opening book
make bench STEP=16 LABEL="comment"         # tutorial step and free comment, written to the CSV
make bench RESULTS=bench/other.csv         # another summary file
make bench PERPOS=bench/per_position.csv   # also records the result of each position
```

| `SET` | File | Positions |
|---|---|---|
| `End-Easy` | `Test_L3_R1` | end of the game |
| `Middle-Easy` | `Test_L2_R1` | middle of the game, end near |
| `Middle-Medium` | `Test_L2_R2` | middle of the game |
| `Begin-Easy` | `Test_L1_R1` | beginning of the game, end near |
| `Begin-Medium` | `Test_L1_R2` | beginning of the game |
| `Begin-Hard` | `Test_L1_R3` | beginning of the game, end far away |

`LIMIT` applies to each selected test set. The table shown gives, for each set:
- the number of positions processed;
- the number of errors;
- the mean time per position;
- the mean number of nodes explored;
- the throughput, in thousands of nodes per second.

The program returns a non-zero exit code if a score is wrong or the output is incomplete.

Each run appends one row per test set to `bench/results.csv`. Fields are separated by `;`, so the file opens directly in Excel or LibreOffice. The script can also be run without Make: `bench/bench.sh -h` lists its options.

## Project structure

```text
├── Makefile                 build, game, benchmark, opening book (make help)
├── bench/
│   ├── bench.sh             runs the test sets, checks the scores, writes the CSV files
│   ├── plot_progress.py     draws the performance chart (make plot)
│   ├── progress.{fr,en}.svg performance chart
│   └── data/                test sets, not included (make data)
├── include/                 one header per module, documenting its interface
└── src/
    ├── game.c               position <-> key or move sequence (the bitboards are in game.h)
    ├── move_ordering.c      move ordering
    ├── transposition_table.c
    ├── solver.c             alpha-beta search
    ├── parallel_solver.c    multithreaded solver
    ├── opening_book.c       opening book generation, saving and lookup
    ├── ai_player.c          the AI's move choice
    ├── user_interface.c     board display and move input
    ├── main_play.c          connect4 program (game)
    └── main_solver.c        c4solver program (benchmark protocol)
```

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
16. ~~Only explore half the moves when the position is symmetric~~
17. ~~Threat parity move ordering~~ (dropped because it does not help)
18. ~~Opening book~~

## Performance over time

![Mean time to solve a position at each step, for each test set](bench/progress.en.svg)

Each point is the mean time per position of the latest complete run of a step, in strong mode, as recorded in `bench/results.csv`. A test set only appears from the step where it became possible to solve it in a reasonable time. On Middle-Easy, the time per position went from 1.2 s with plain alpha-beta down to about 0.1 ms, a speed-up of about 10,000.

Three caveats:

- the numbers are those of the steps recorded in the CSV, which do not exactly follow the roadmap;
- Begin-Hard was only measured on its first 100 positions;
- the CSV does not record the number of threads. The jump at steps 10 to 12 on the easy sets probably comes from multithreaded runs, where starting the threads costs more than solving the position.

Run `make plot` to redraw the chart after new measurements.

<details>
<summary>Chart values (mean time per position)</summary>

| Step | End-Easy | Middle-Easy | Middle-Medium | Begin-Easy | Begin-Medium | Begin-Hard |
|---|---:|---:|---:|---:|---:|---:|
| 1. Negamax + bitboards | 248 µs | – | – | – | – | – |
| 2. Alpha-beta | 18.7 µs | 1.2 s | – | – | – | – |
| 3. Move ordering | 11.7 µs | 65.2 ms | 1.14 s | – | – | – |
| 4. Transposition table | 26.3 µs | 6.02 ms | 63.2 ms | – | – | – |
| 5. Null window | 24.7 µs | 575 µs | 56.4 ms | 13.5 ms | – | – |
| 6. Avoid losing moves | 20.6 µs | 363 µs | 35.2 ms | 4.67 ms | – | – |
| 7. Better move ordering | 20.5 µs | 94.9 µs | 3.7 ms | 326 µs | 92.7 ms | – |
| 8. Improved tables | 8.49 µs | 75.1 µs | 7.27 ms | 618 µs | 246 ms | – |
| 9. Lower bounds | 9.64 µs | 74.3 µs | 6.58 ms | 642 µs | – | – |
| 10. Multithreading | 326 µs | 341 µs | 2.48 ms | 474 µs | 76 ms | – |
| 11. Mirror positions | 393 µs | 531 µs | 3.54 ms | 649 µs | 94.1 ms | – |
| 12. Young Brothers Wait | 74.7 µs | 270 µs | 2.42 ms | 555 µs | 40.9 ms | 2.6 s |
| 13. Low-level optimizations | 7.01 µs | 56.1 µs | 1.15 ms | 154 µs | 26.1 ms | 1.33 s |
| 14. Half the moves if symmetric | 12 µs | 102 µs | 1.89 ms | 309 µs | 32.1 ms | 1.29 s |
| 15. Threat parity | 12.5 µs | 98.4 µs | 2.03 ms | 322 µs | 32.5 ms | – |
| 16. ETC cutoffs | 12.8 µs | 106 µs | 2.03 ms | 376 µs | 34.9 ms | 1.1 s |

</details>
