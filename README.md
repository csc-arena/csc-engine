# Independent Scrabble engine

A C++20 Scrabble player and a headless match runner for Quackle's **Championship Player** (`TorontoPlayer`). The player does not link Quackle. It reads an uppercase word list and chooses moves with its own trie-based move generation, crossword scoring, rack-leave heuristic, and sampled two-reply lookahead. Endgame racks are inferred from the unseen tiles once the bag is empty.

Quackle supplies the opponent, administers the board and tile draws, and verifies the submitted move and score without returning alternatives or allowing retries. The runner gives the engine only the standard board, its rack, bag size, and the combined unseen tile multiset. The opponent's actual rack, bag order, move candidates and evaluations are not inputs. The lexicon is the only shared playing data: the match runner exports bare words from the same dictionary Quackle uses, with no frequency, playability, or strategy data.

## Build and run

Requirements: Linux, CMake, Make, a C++20 compiler, Python 3, and Qt 5 Core development files for Quackle's `makegaddag`. The refereeing executable itself does not need Qt. From this repository:

```sh
git clone https://github.com/quackle/quackle ../quackle
git -C ../quackle checkout c2f6538287d078bf131d6e8dbe367e81ba2e6094
patch -d ../quackle -p1 < quackle-audit.patch
patch -d ../quackle -p1 < quackle-wespa.patch
cmake -S ../quackle -B ../quackle/build -DCMAKE_BUILD_TYPE=Release
cmake --build ../quackle/build -j4
make -j2 all build/csw24.txt build/nwl23.txt
cmake -S ../quackle/quacker -B ../quackle/build-qt -DCMAKE_BUILD_TYPE=Release -DQT_VERSION=5
cmake --build ../quackle/build-qt --target makegaddag -j4
(cd ../quackle/build-qt && for lexicon in csw24 nwl23; do
  ./makegaddag/makegaddag --alphabet=english \
    -f "../../scrabble-engine/build/$lexicon.txt" -o "../data/lexica/$lexicon.gaddag" || exit
done)
make test
python3 batch.py --seed 1 --games 2 --out games/csw24
```

The default is CSW24 with WESPA scoring; use `--lexicon nwl23 --rules naspa` for NWL23/NASPA. Both players use the same lexicon. The runner plays one game at a time and runs each seed twice, swapping who starts. `--games` counts individual games and must be even. Both games have identical opening racks by seat and use the same seeded draw randomness, independently of Quackle's search; later rack contents can differ as moves or exchanges change which tiles are drawn or returned. Quackle's timed search does not guarantee identical moves on replay. Use `--out` for a separate directory when replaying a seed. The optional `--samples` controls lookahead samples per round (default 12; 0 plays the static heuristic). With tiles in the bag, up to 24 moves start the search, with up to 10 continuing to the second round and four to the third. Lookahead checks a 30-second time budget after each shared sample.

CSW24 defaults to [WESPA Rules 5.1.4(a)(ii) and 5.2](https://www.wespa.org/docs/WESPA%20Rules-V5.1.pdf): transfer the unplayed rack value from the player holding it to the player going out. NWL23 defaults to [NASPA Rules V.A, V.B and V.G](https://www.scrabbleplayers.org/rules/player-rules-20170120.pdf): the player going out receives twice the other rack's value without a separate deduction. Under either ruleset, six consecutive passes, exchanges, or successful challenges end the game and each player loses their own rack value. A legal placement resets the count, even if it scores zero. Headless submissions are adjudicated immediately; there are no discretionary challenges or human tournament clocks.

Each GCG records the loaded GADDAG, player settings, and actual Quackle search effort by turn. The opponent uses the unmodified Championship Player candidate policy and its 66-second budget with Quackle's recommended performance worker count. The budget is not a minimum: Quackle returns early if it finishes its built-in candidate/iteration policy. Search notes count completed Monte Carlo candidate playouts (including pre-endgame's initial simulations), initial and simulated midgame candidates, pre-endgame candidate/rack cases, endgame candidates, and committed endgame plies. `max_simulation_plies=1001` is Quackle's play-to-completion horizon, not a count of played turns. The batch prints the average point spread (engine score minus Quackle score).

## Play in Quackle's native Qt app

After building the GADDAG as above, apply the native GUI patch on top of the two Quackle patches above and build the Qt 5 app (including Qt Widgets):

```sh
patch -d ../quackle -p1 < quackle-native.patch
cmake -S ../quackle/quacker -B ../quackle/build-qt -DCMAKE_BUILD_TYPE=Release -DQT_VERSION=5
cmake --build ../quackle/build-qt --target Quackle -j4
bash play-quackle.sh
```

On the VM display, the launcher opens Quackle and automatically starts a fresh Independent Engine vs. Championship Player game. No clicks are needed. It uses the official Scrabble board, CSW24 with a required matching GADDAG, WESPA scoring, and Championship Player's 66-second budget with its recommended performance workers. For NWL23/NASPA, use `bash play-quackle.sh --lexicon nwl23 --rules naspa`. The launcher holds the same exclusive match lock as the headless runner. Use **Game → Save As…** to keep a GCG from the app with the setup and per-turn search notes. Close Quackle before starting another match.

The adapter runs the independent executable once per turn using the same board/rack/unseen protocol and the same 12-sample setting as the benchmark. The executable's sampling RNG restarts each turn rather than carrying state across a match. Quackle validates the submitted move and score and stops on an error; it does not suggest or substitute a move for the engine.

## Watch a live match in a browser

From this repository, run `make watch` and open http://127.0.0.1:8765/ on the VM. This legacy browser viewer starts one NWL23/NASPA game on the first unused live-game seed (starting at 4), with a brief pause between moves so the board is easy to follow. To choose a specific seed or port, run `make watch WATCH_ARGS="--seed 12 --port 8766"`. The browser remains on the final score until the server is stopped. Game records and the latest spectator frame are saved under `games/live/`. Spectator data goes only to the loopback server, not into the engine's move protocol.

## Engine protocol

Invoke `build/engine WORD_LIST SAMPLES`. Send one line with bag count, rack tiles, and unseen tiles (use `-` for an empty unseen set), followed by 15 lines of 15 board characters. A dot is empty, uppercase denotes a regular tile, and lowercase denotes a blank with the given assignment. A rack or unseen blank is `?`.

The response is `ACTION ROW COL DIRECTION TILES SCORE`: action `M` (place), `X` (exchange), or `P` (pass), with zero-based coordinates and `H` or `V`. On placement, dots in `TILES` represent already occupied squares, and lowercase is a newly placed blank. Passes use `-` for `TILES`.
