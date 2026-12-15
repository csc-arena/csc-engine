#!/usr/bin/env python3
import argparse
import fcntl
from pathlib import Path
import subprocess


def game(data, lexicon, rules, words, samples, out, seed, engine_starts, spectator=None, pause_ms=0):
    starter = "engine" if engine_starts else "quackle"
    record = str(seed) if spectator else f"{seed}-{starter}-first"
    path = out / f"{record}.gcg"
    done = out / f"{record}.done"
    if path.exists() or done.exists():
        raise RuntimeError(f"refusing to overwrite {path} or {done}")
    command = ["build/referee", str(data), lexicon, str(seed), str(int(engine_starts)), str(path), rules]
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
                    result = f"Game {seed} ({starter} first): {own}–{other} ({int(own) - int(other):+d}), {turns} turns"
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


def summary(label, spreads):
    print(f"{label}: {len(spreads)} games, {sum(s > 0 for s in spreads)} wins, "
          f"{sum(s == 0 for s in spreads)} ties, average spread {sum(spreads) / len(spreads):+.2f}", flush=True)


def main():
    parser = argparse.ArgumentParser(description="Play a batch against Quackle Championship Player")
    parser.add_argument("--data", type=Path, default=Path("../quackle/data"))
    parser.add_argument("--lexicon", choices=("csw24", "nwl23"), default="csw24")
    parser.add_argument("--rules", choices=("wespa", "naspa"))
    parser.add_argument("--words", type=Path)
    parser.add_argument("--samples", type=int, default=12)
    parser.add_argument("--games", type=int, help="number of games (even for paired play; default: 2)")
    parser.add_argument("--seed", type=int, default=1, help="first pair's seed; later pairs increment by one")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--spectator", type=Path, help="write spectator state for a single game")
    parser.add_argument("--pause-ms", type=int, default=0, help="spectator delay before each turn")
    args = parser.parse_args()
    if args.games is None:
        args.games = 1 if args.spectator else 2
    if args.games < 1 or args.samples < 0:
        parser.error("games must be positive; samples must be nonnegative")
    if not args.spectator and args.games % 2:
        parser.error("paired batches require an even --games count")
    if args.pause_ms < 0 or (args.pause_ms and not args.spectator) or (args.spectator and args.games != 1):
        parser.error("spectator mode requires one game and a nonnegative pause")
    if not 0 <= args.seed <= 0xffffffff - (args.games - 1) // 2:
        parser.error("all seeds must be 32-bit unsigned integers")
    args.rules = args.rules or ("wespa" if args.lexicon == "csw24" else "naspa")
    args.words = args.words or Path(f"build/{args.lexicon}.txt")
    args.out = args.out or Path("games") / args.lexicon
    if not args.words.is_file():
        parser.error(f"missing word list {args.words}; run make build/{args.lexicon}.txt")
    args.out.mkdir(parents=True, exist_ok=True)
    plan = [(args.seed, args.seed % 2 == 1)] if args.spectator else [
        (seed, engine_starts) for seed in range(args.seed, args.seed + args.games // 2)
        for engine_starts in (True, False)
    ]
    with Path("build/batch.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            parser.error("another benchmark batch is running")
        spreads = {True: [], False: []}
        for seed, engine_starts in plan:
            spread = game(args.data, args.lexicon, args.rules, args.words, args.samples, args.out,
                          seed, engine_starts, args.spectator, args.pause_ms)
            spreads[engine_starts].append(spread)
    summary("Batch", spreads[True] + spreads[False])
    for starter, results in zip(("Engine first", "Quackle first"), (spreads[True], spreads[False])):
        if results:
            summary(starter, results)


if __name__ == "__main__":
    main()
