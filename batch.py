#!/usr/bin/env python3
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess


def game(data, lexicon, words, samples, out, seed, engine_starts):
    path = out / f"{seed}.gcg"
    done = out / f"{seed}.done"
    if path.exists() or done.exists():
        raise RuntimeError(f"refusing to overwrite {path} or {done}")
    with subprocess.Popen(
        ["build/engine", str(words), str(samples)],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1,
    ) as engine, subprocess.Popen(
        ["build/referee", str(data), lexicon, str(seed), str(int(engine_starts)), str(path)],
        stdin=engine.stdout, stdout=subprocess.PIPE, text=True, bufsize=1,
    ) as referee:
        try:
            engine.stdout.close()
            for first_line in referee.stdout:
                if first_line.startswith("RESULT "):
                    _, own, other, turns = first_line.split()
                    engine.stdin.close()
                    if referee.wait() or engine.wait():
                        raise RuntimeError(f"game {seed} subprocess failed")
                    result = f"Game {seed}: {own}–{other} ({int(own) - int(other):+d}), {turns} turns"
                    done.write_text(result + "\n")
                    print(result, flush=True)
                    return int(own) - int(other)
                state = first_line + "".join(referee.stdout.readline() for _ in range(15))
                engine.stdin.write(state)
                engine.stdin.flush()
            raise RuntimeError(f"game {seed} ended without a result (referee status {referee.wait()})")
        finally:
            if engine.poll() is None:
                engine.terminate()
            if referee.poll() is None:
                referee.terminate()


def main():
    parser = argparse.ArgumentParser(description="Play a batch against Quackle Championship Player")
    parser.add_argument("--data", type=Path, default=Path("../quackle/data"))
    parser.add_argument("--lexicon", default="nwl23")
    parser.add_argument("--words", type=Path, default=Path("build/nwl23.txt"))
    parser.add_argument("--samples", type=int, default=12)
    parser.add_argument("--games", type=int, default=1)
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--seed", type=int, default=1, help="first game seed; subsequent seeds increment by one")
    parser.add_argument("--out", type=Path, default=Path("games"))
    args = parser.parse_args()
    if args.games < 1 or args.jobs < 1 or args.samples < 0:
        parser.error("games and jobs must be positive; samples must be nonnegative")
    args.out.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = [
            pool.submit(game, args.data, args.lexicon, args.words, args.samples, args.out,
                        args.seed + i, (args.seed + i) % 2 == 1)
            for i in range(args.games)
        ]
        spreads = [future.result() for future in futures]
    print(f"Batch: {len(spreads)} games, {sum(s > 0 for s in spreads)} wins, "
          f"{sum(s == 0 for s in spreads)} ties, average spread {sum(spreads) / len(spreads):+.2f}")


if __name__ == "__main__":
    main()
