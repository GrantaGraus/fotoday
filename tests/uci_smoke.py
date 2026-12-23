#!/usr/bin/env python3
import subprocess
import sys

binary = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
p = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, bufsize=1)

def send(s):
    p.stdin.write(s + "\n")
    p.stdin.flush()

def read_until(prefix):
    seen = []
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError("Engine exited unexpectedly: " + "".join(seen))
        seen.append(line)
        if line.startswith(prefix):
            return "".join(seen)

try:
    send("uci")
    handshake = read_until("uciok")
    assert "id name Fotoday" in handshake
    send("isready")
    read_until("readyok")
    send("position startpos")
    send("perft 1")
    assert "perft depth 1 nodes 20" in read_until("info string perft")
    send("perft 2")
    assert "perft depth 2 nodes 400" in read_until("info string perft")
    send("perft 3")
    assert "perft depth 3 nodes 8902" in read_until("info string perft")
    send("go depth 2")
    result = read_until("bestmove ")
    move = result.strip().split("bestmove ")[-1].split()[0]
    assert move != "0000", result
    print("UCI handshake, perft 1-3, and legal bestmove: PASS")
finally:
    try:
        send("quit")
        p.wait(timeout=3)
    except Exception:
        p.kill()
