import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import signal
import subprocess


def snapshot(frame, log):
    lines = frame.splitlines()
    turn, bag, active = lines[0].split()
    players = []
    for name, line in zip(("Engine", "Quackle"), lines[1:3]):
        score, _, rack = line.partition(" ")
        players.append(dict(name=name, score=int(score), rack=rack))
    moves = []
    efforts = {}
    for line in log.splitlines():
        if line.startswith("#note Quackle search "):
            fields = dict(re.findall(r"(\w+)=([^ ]+)", line))
            efforts[int(fields["turn"])] = fields
        elif re.match(r"^>(Engine|Quackle):", line) and not re.search(r"\(", line):
            if len(moves) == int(turn):
                break
            player, move = line[1:].split(": ", 1)
            _, *play, points, _ = move.split()
            moves.append(dict(player=player, play=" ".join(play), points=int(points),
                              search=efforts.get(len(moves) + 1)))
    return dict(turn=int(turn), bag=int(bag), active=active, players=players,
                board=lines[3:], moves=moves)


def has_record(output, seed):
    return any((output / f"{seed}.{extension}").exists() for extension in ("gcg", "frame", "done"))


def main():
    parser = argparse.ArgumentParser(description="Watch one live audited Scrabble game")
    parser.add_argument("--seed", type=int, help="use a specific unused seed (default: first unused live seed from 4)")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--pause-ms", type=int, default=1800)
    args = parser.parse_args()
    if args.pause_ms < 0:
        parser.error("nonnegative pause is required")
    output = Path("games/live")
    output.mkdir(parents=True, exist_ok=True)
    seed = args.seed
    if seed is None:
        seed = next(seed for seed in range(4, 0x100000000) if not has_record(output, seed))
    if not 0 <= seed <= 0xFFFFFFFF:
        parser.error("a 32-bit unsigned seed is required")
    if has_record(output, seed):
        parser.error("this seed already has a live record; choose a new seed")
    log = output / f"{seed}.gcg"
    frame = output / f"{seed}.frame"
    html = Path(__file__).with_name("watch.html").read_bytes()
    process = None

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path == "/":
                body, content_type = html, "text/html; charset=utf-8"
            elif self.path == "/state":
                state = {}
                if frame.exists():
                    state = snapshot(frame.read_text(), log.read_text())
                if process is not None and process.poll() not in (None, 0):
                    state["error"] = "The match stopped. See the match runner output."
                body, content_type = json.dumps(state).encode(), "application/json"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    with ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        print(f"Watch seed {seed} at http://127.0.0.1:{server.server_port}/", flush=True)
        process = subprocess.Popen([
            "python3", "batch.py", "--seed", str(seed), "--out", str(output),
            "--lexicon", "nwl23",
            "--spectator", str(frame), "--pause-ms", str(args.pause_ms),
        ])
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            if process.poll() is None:
                process.send_signal(signal.SIGINT)
            process.wait()


if __name__ == "__main__":
    main()
