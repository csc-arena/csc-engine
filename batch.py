#!/usr/bin/env python3
import argparse
import fcntl
from pathlib import Path
import subprocess


def game(data, lexicon, words, samples, out, seed, engine_starts, spectator=None, pause_ms=0):
    path = out / f"{seed}.gcg"
    done = out / f"{seed}.done"
    if path.exists() or done.exists():
        raise RuntimeError(f"refusing to overwrite {path} or {done}")
    command = ["build/referee", str(data), lexicon, str(seed), str(int(engine_starts)), str(path)]
    if spectator is not None:
        command.extend([str(spectator), str(pause_ms)])
    with subprocess.Popen(
        ["build/engine", str(words), str(samples)],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1,
    ) as engine, subprocess.Popen(
        command,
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
    parser.add_argument("--seed", type=int, default=1, help="first game seed; subsequent seeds increment by one")
    parser.add_argument("--out", type=Path, default=Path("games"))
    parser.add_argument("--spectator", type=Path, help="write spectator state for a single game")
    parser.add_argument("--pause-ms", type=int, default=0, help="spectator delay before each turn")
    args = parser.parse_args()
    if args.games < 1 or args.samples < 0:
        parser.error("games must be positive; samples must be nonnegative")
    if args.pause_ms < 0 or (args.pause_ms and not args.spectator) or (args.spectator and args.games != 1):
        parser.error("spectator mode requires one game and a nonnegative pause")
    args.out.mkdir(parents=True, exist_ok=True)
    with Path("build/batch.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            parser.error("another benchmark batch is running")
        spreads = [
            game(args.data, args.lexicon, args.words, args.samples, args.out, seed, seed % 2 == 1,
                 args.spectator, args.pause_ms)
            for seed in range(args.seed, args.seed + args.games)
        ]
    print(f"Batch: {len(spreads)} games, {sum(s > 0 for s in spreads)} wins, "
          f"{sum(s == 0 for s in spreads)} ties, average spread {sum(spreads) / len(spreads):+.2f}")


if __name__ == "__main__":
    main()
