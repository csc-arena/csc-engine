# Independent Scrabble engine

A C++20 Scrabble player and a headless match runner for Quackle's **Championship Player** (`TorontoPlayer`). The player does not link Quackle. It reads an uppercase word list and chooses moves with its own trie-based move generation, crossword scoring, rack-leave heuristic, and sampled two-reply lookahead. Endgame racks are inferred from the unseen tiles once the bag is empty.

Quackle supplies the opponent, administers the board and tile draws, and verifies the submitted move and score without returning alternatives or allowing retries. The runner gives the engine only the standard board, its rack, bag size, and the combined unseen tile multiset. The opponent's actual rack, bag order, move candidates and evaluations are not inputs. NWL23 is the only shared playing data: the match runner exports bare words from the same dictionary Quackle uses, with no frequency, playability, or strategy data.

## Build and run

Requirements: Linux, CMake, Make, a C++20 compiler, Python 3, and Qt 5 Core development files for Quackle's `makegaddag`. The refereeing executable itself does not need Qt. From this repository:

```sh
git clone https://github.com/quackle/quackle ../quackle
git -C ../quackle checkout c2f6538287d078bf131d6e8dbe367e81ba2e6094
patch -d ../quackle -p1 < quackle-audit.patch
cmake -S ../quackle -B ../quackle/build -DCMAKE_BUILD_TYPE=Release
cmake --build ../quackle/build -j4
make -j2 all build/nwl23.txt
cmake -S ../quackle/quacker -B ../quackle/build-qt -DCMAKE_BUILD_TYPE=Release -DQT_VERSION=5
cmake --build ../quackle/build-qt --target makegaddag -j4
(cd ../quackle/build-qt && ./makegaddag/makegaddag --alphabet=english \
  -f ../../scrabble-engine/build/nwl23.txt -o ../data/lexica/nwl23.gaddag)
make test
python3 batch.py --seed 3 --games 1 --out games/replay
```

Use `--out` for a separate directory when replaying a seed. The runner plays one game at a time, with the independent engine starting on odd seeds and Quackle starting on even seeds. The seed controls referee tile randomness; Quackle's timed multithreaded search does not guarantee identical results on replay. The optional `--samples` controls our engine's lookahead sample count (default 12; 0 plays the static heuristic).

For NWL23, the runner uses [NASPA Rules V.A, V.B and V.G](https://www.scrabbleplayers.org/rules/player-rules-20170120.pdf): the player going out receives twice the other rack's value without a separate deduction; at the six-zero ending each player loses their own rack value. Passes, exchanges and challenge losses count toward six; a legal placement resets the count, even if it scores zero. Both players' submissions are adjudicated immediately, so the match has no discretionary challenges or human tournament clock.

Each GCG records the loaded GADDAG, player settings, and actual Quackle search effort by turn. The opponent uses the unmodified Championship Player candidate policy and its 66-second budget with Quackle's recommended performance worker count. The budget is not a minimum: Quackle returns early if it finishes its built-in candidate/iteration policy. Search notes count completed Monte Carlo candidate playouts (including pre-endgame's initial simulations), initial and simulated midgame candidates, pre-endgame candidate/rack cases, endgame candidates, and committed endgame plies. `max_simulation_plies=1001` is Quackle's play-to-completion horizon, not a count of played turns. The batch prints the average point spread (engine score minus Quackle score).

## Play in Quackle's native Qt app

After building the audited NWL23 GADDAG as above, apply the native GUI patch on top of `quackle-audit.patch` and build the Qt 5 app (including Qt Widgets):

```sh
patch -d ../quackle -p1 < quackle-native.patch
cmake -S ../quackle/quacker -B ../quackle/build-qt -DCMAKE_BUILD_TYPE=Release -DQT_VERSION=5
cmake --build ../quackle/build-qt --target Quackle -j4
bash play-quackle.sh
```

On the VM display, the launcher opens Quackle and automatically starts a fresh Independent Engine vs. Championship Player game. No clicks are needed. It uses the official Scrabble board, NASPA endgame scoring, NWL23 with a required matching GADDAG, and Championship Player's 66-second budget with its recommended performance workers. The launcher holds the same exclusive match lock as the headless runner. Use **Game → Save As…** to keep a GCG from the app; Championship Player timing and search counts are printed to the terminal. Close Quackle before starting another match.

The adapter runs the independent executable once per turn using the same board/rack/unseen protocol and the same 12-sample setting as the benchmark. The executable's sampling RNG restarts each turn rather than carrying state across a match. Quackle validates the submitted move and score and stops on an error; it does not suggest or substitute a move for the engine.

## Watch a live match in a browser

From this repository, run `make watch` and open http://127.0.0.1:8765/ on the VM. This starts one audited game on the first unused live-game seed (starting at 4), with a brief pause between moves so the board is easy to follow. To choose a specific seed or port, run `make watch WATCH_ARGS="--seed 12 --port 8766"`. The browser remains on the final score until the server is stopped. Game records and the latest spectator frame are saved under `games/live/`. Spectator data goes only to the loopback server, not into the engine's move protocol.

## Engine protocol

Invoke `build/engine WORD_LIST SAMPLES`. Send one line with bag count, rack tiles, and unseen tiles (use `-` for an empty unseen set), followed by 15 lines of 15 board characters. A dot is empty, uppercase denotes a regular tile, and lowercase denotes a blank with the given assignment. A rack or unseen blank is `?`.

The response is `ACTION ROW COL DIRECTION TILES SCORE`: action `M` (place), `X` (exchange), or `P` (pass), with zero-based coordinates and `H` or `V`. On placement, dots in `TILES` represent already occupied squares, and lowercase is a newly placed blank. Passes use `-` for `TILES`.
