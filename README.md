# Independent Scrabble engine

A C++20 Scrabble player and a headless match runner for Quackle's **Championship Player** (`TorontoPlayer`). The player does not link Quackle. It reads an uppercase word list and chooses moves with its own trie-based move generation, crossword scoring, rack-leave heuristic, and sampled two-reply lookahead. Endgame racks are inferred from the unseen tiles once the bag is empty.

Quackle supplies the opponent, administers the board and tile draws, and verifies the submitted move and score without returning alternatives or allowing retries. The runner gives the engine only the standard board, its rack, bag size, and the combined unseen tile multiset. The opponent's actual rack, bag order, move candidates and evaluations are not inputs. NWL23 is the only shared playing data: the match runner exports bare words from the same dictionary Quackle uses, with no frequency, playability, or strategy data.

## Build and run

Requirements: CMake (for headless libquackle), Make, a C++20 compiler, and Python 3. No Qt is needed. From this repository:

```sh
git clone https://github.com/quackle/quackle ../quackle
git -C ../quackle checkout c2f6538287d078bf131d6e8dbe367e81ba2e6094
cmake -S ../quackle -B ../quackle/build -DCMAKE_BUILD_TYPE=Release
cmake --build ../quackle/build -j4
make -j2 all build/nwl23.txt
make test
python3 batch.py --seed 1 --games 2 --jobs 2
```

Use `--out` for a separate directory when replaying a seed. Odd seeds start with the independent engine and even seeds start with Quackle. The seed controls referee tile randomness; Quackle's timed multithreaded search does not guarantee identical results on replay. The runner leaves a GCG transcript and result for each completed game and reports average point spread as engine score minus Quackle score. The opponent uses its default Championship Player search budget, with three simulation threads per game. A game can take several minutes. The optional `--samples` controls our engine's lookahead sample count (default 12; 0 plays the static heuristic).

## Engine protocol

Invoke `build/engine WORD_LIST SAMPLES`. Send one line with bag count, rack tiles, and unseen tiles (use `-` for an empty unseen set), followed by 15 lines of 15 board characters. A dot is empty, uppercase denotes a regular tile, and lowercase denotes a blank with the given assignment. A rack or unseen blank is `?`.

The response is `ACTION ROW COL DIRECTION TILES SCORE`: action `M` (place), `X` (exchange), or `P` (pass), with zero-based coordinates and `H` or `V`. On placement, dots in `TILES` represent already occupied squares, and lowercase is a newly placed blank. Passes use `-` for `TILES`.
