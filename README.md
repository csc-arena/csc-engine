# CSC Engine

A standalone C++20 crossword board game engine. It reads an uppercase word list and chooses moves with its own trie-based move generation, crossword scoring, rack-leave heuristic, and sampled two-reply lookahead. Endgame racks are inferred from the unseen tiles once the bag is empty.

With tiles in the bag, up to 24 moves start the search, with up to 10 continuing to the second round and four to the third. Lookahead checks a 30-second time budget after each shared sample (`SAMPLES=0` plays the static rack-leave heuristic).

## Build and test

Requirements: Make and a C++20 compiler (no external library dependencies).

```sh
make
make test
```

## Engine protocol

Invoke `build/engine WORD_LIST SAMPLES [SECONDS]`. The optional `SECONDS` lowers the 30-second lookahead budget for each move (at least one shared sample always completes), so a caller can keep the engine within a game clock. Send one line with bag count, rack tiles, and unseen tiles (use `-` for an empty unseen set), followed by 15 lines of 15 board characters. A dot is empty, uppercase denotes a regular tile, and lowercase denotes a blank with the given assignment. A rack or unseen blank is `?`.

The response is `ACTION ROW COL DIRECTION TILES SCORE`: action `M` (place), `X` (exchange), or `P` (pass), with zero-based coordinates and `H` or `V`. On placement, dots in `TILES` represent already occupied squares, and lowercase is a newly placed blank. Passes use `-` for `TILES`.

## Deploying engine updates

The hosted [csc-play](https://github.com/csc-arena/csc-play) Cloud Run deployment pins `engine.cpp` by commit SHA (`CSC_ENGINE_REF` in `csc-play/Dockerfile`). After merging changes to `engine.cpp` on `main`, update `CSC_ENGINE_REF` in `csc-play/Dockerfile` and re-run the **Deploy to Cloud Run** workflow to ship the new engine binary.

## Related repositories

- [csc-arena](https://github.com/csc-arena/csc-arena) — paired engine-vs-engine match arena and replay workbench.
- [csc-play](https://github.com/csc-arena/csc-play) — human-vs-engine web frontend and JSON API.
- [csc-arena-quackle-harness](https://github.com/csc-arena/csc-arena-quackle-harness) — Quackle Championship Player match runner, patches, native Qt launcher, and historical audit logs.
