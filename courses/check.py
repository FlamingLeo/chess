"""Checks the opening courses with Maia-3 and Stockfish, or shows the likely moves from a position, for writing them.

Run with the Python that Maia-3 is installed with (it has python-chess), isolated, with stockfish on the PATH:
    python -I check.py [courses.txt]
    python -I check.py tree white|black <depth> <moves in SAN...>

The check goes through each line's moves. A move of the course's side is a problem if Stockfish (depth 18, on one
thread from an empty hash table, so that runs agree) finds it more than 0.4 pawns worse than the best move (more than
the course's allowance in ALLOWED), unless the side stays a pawn ahead and loses at most one; the moves all lines
of a course start with, the opening itself, are shown but not counted. An opponent move is a problem if Maia-3 gives it less than 5% at both 1200 and 1600. The side's move has to be the same wherever a position comes back, and each line has to end
with the side's move. It prints each move's numbers, each line's lichess name, and the number of problems.

The tree shows, from the position after the moves, the opponent's likely replies (at least 10% at 1600, the
likeliest BRANCHES of them, 3 unless set in the environment) and for the side the moves Maia-3 finds likely at 2000
and Stockfish's best three with their scores, following the likeliest within 0.3 of the best.
"""
import os
import re
import shutil
import sys
from collections import deque

import chess
import chess.engine
import torch
from maia3.dataset import get_historical_tokens, get_legal_moves_mask, tokenize_board
from maia3.model_registry import resolve_checkpoint_path
from maia3.uci import load_model, parse_args
from maia3.utils import get_all_possible_moves, mirror_move

HERE = os.path.dirname(os.path.abspath(__file__))
DEPTH = 18
BRANCHES = int(os.environ.get("BRANCHES", "3"))
# the most a side's move may lose in courses whose set-up is sound but not Stockfish's first choice: the Stonewall's
# ...d5 against c4 with Nc3 and against Bf4
ALLOWED = {"Stonewall Dutch": 0.8}

torch.set_num_threads(2)
cfg = parse_args(["--model", "maia3-79m", "--use-uci-history", "--local-files-only", "--device", "cpu"])
cfg.checkpoint_path = resolve_checkpoint_path(cfg.model_spec, local_files_only=True)
model = load_model(cfg)
names = get_all_possible_moves()
index = {move: i for i, move in enumerate(names)}
engine = chess.engine.SimpleEngine.popen_uci(shutil.which("stockfish"))
engine.configure({"Threads": 1, "Hash": 128})


def key(board):
    return " ".join(board.fen().split()[:4])


# lichess's opening names by position
book = {}
for letter in "abcde":
    for row in open(os.path.join(HERE, "..", "openings", letter + ".tsv"), encoding="utf-8"):
        eco, name, pgn = row.rstrip("\n").split("\t")
        if eco != "eco":
            board = chess.Board()
            for token in pgn.split():
                if not token[0].isdigit():
                    board.push_san(token)
            book[key(board)] = name


def chances(boards, ratings):
    """Maia-3's chances of the likely moves in the last of `boards` (the positions from the start), by rating"""
    history = deque((tokenize_board(b) for b in boards), maxlen=cfg.history)
    board = boards[-1]
    tokens = get_historical_tokens(history, cfg, base=0.0, inc=0.0, clk_left_before=0.0, clk_ponder=0.0).unsqueeze(0)
    mask = get_legal_moves_mask(board, index).unsqueeze(0)
    out = {}
    with torch.no_grad():
        for rating in ratings:
            elos = torch.full((1,), rating, dtype=torch.long)
            logits, _, _ = model(tokens, elos, elos)
            p = torch.softmax(logits.float().masked_fill(~mask, float("-inf")), dim=-1)[0]
            out[rating] = {chess.Move.from_uci(names[i] if board.turn == chess.WHITE else mirror_move(names[i])): float(p[i])
                           for i in torch.nonzero(p >= 0.005).flatten().tolist()}
    return out


def scores(board, side, moves=None):
    """Stockfish's scores for `side` in pawns of its best three moves, or of the given ones"""
    # each search from an empty hash table (a new game), so that scores do not depend on the searches before
    infos = engine.analyse(board, chess.engine.Limit(depth=DEPTH), multipv=len(moves) if moves else 3, root_moves=moves, game=object())
    return {info["pv"][0]: info["score"].pov(side).score(mate_score=10000) / 100 for info in infos}


def expand(boards, side, depth, start):
    board = boards[-1]
    pad = "  " * (len(boards) - 1 - start)
    if depth == 0 or board.is_game_over():
        return
    number = f"{board.fullmove_number}{'.' if board.turn == chess.WHITE else '...'}"
    if board.turn != side:
        c = chances(boards, [1200, 1600])
        replies = sorted(c[1600].items(), key=lambda kv: -kv[1])
        followed = [m for m, p in replies if p >= 0.10][:BRANCHES] or [replies[0][0]]
        for m in followed:
            after = board.copy()
            after.push(m)
            name = book.get(key(after))
            print(f"{pad}{number} {board.san(m)}  1600:{c[1600][m]:.0%} 1200:{c[1200].get(m, 0):.0%}" + (f"  [{name}]" if name else ""))
            expand(boards + [after], side, depth - 1, start)
        others = [f"{board.san(m)} {p:.0%}" for m, p in replies if m not in followed][:4]
        if others:
            print(f"{pad}   (also {', '.join(others)})")
        return
    c = chances(boards, [2000])[2000]
    likely = [m for m, p in sorted(c.items(), key=lambda kv: -kv[1]) if p >= 0.05][:4]
    candidates = list(dict.fromkeys(likely + list(scores(board, side))))
    judged = scores(board, side, candidates)
    top = max(judged.values())
    chosen = max((m for m in candidates if judged.get(m, -99) >= top - 0.3), key=lambda m: c.get(m, 0))
    after = board.copy()
    after.push(chosen)
    name = book.get(key(after))
    listed = ", ".join(f"{board.san(m)} {judged.get(m, float('nan')):+.2f} ({c.get(m, 0):.0%})" for m in candidates)
    print(f"{pad}{number} {board.san(chosen)}   <- {listed}" + (f"  [{name}]" if name else ""))
    expand(boards + [after], side, depth - 1, start)


def tree(side, depth, sans):
    board = chess.Board()
    boards = [board.copy()]
    for san in sans:
        board.push_san(san)
        boards.append(board.copy())
    print("from", " ".join(sans), f"[{book.get(key(board), '')}]")
    expand(boards, chess.WHITE if side == "white" else chess.BLACK, depth, len(boards) - 1)


def read(path):
    """the courses as (name, side, [(line name, moves text without notes)])"""
    courses, field = [], None
    for row in open(path, encoding="utf-8"):
        text = row.strip()
        if not text or row.startswith("#"):
            continue
        if row[0].isspace():
            if field == "moves":
                name, moves = courses[-1][2][-1]
                courses[-1][2][-1] = (name, moves + " " + text)
            continue
        field, _, value = text.partition(" ")
        if field == "course":
            courses.append([value, chess.WHITE, []])
        elif field == "side":
            courses[-1][1] = chess.WHITE if value == "white" else chess.BLACK
        elif field == "line":
            courses[-1][2].append((value, ""))
        elif field == "moves":
            courses[-1][2][-1] = (courses[-1][2][-1][0], value)
    return [(name, side, [(line, re.sub(r"\{[^}]*\}", " ", moves)) for line, moves in lines]) for name, side, lines in courses]


def check(path):
    problems = 0
    for course, side, lines in read(path):
        print(f"== {course} ({'white' if side == chess.WHITE else 'black'})")
        own = {}
        # the moves all lines start with
        played = [[token for token in moves.split() if not token[0].isdigit()] for _, moves in lines]
        opening = 0
        while len(played) > 1 and all(len(p) > opening and p[opening] == played[0][opening] for p in played):
            opening += 1
        for title, moves in lines:
            board = chess.Board()
            boards = [board.copy()]
            report, name = [], ""
            for ply, token in enumerate(t for t in moves.split() if not t[0].isdigit()):
                move = board.parse_san(token)
                number = f"{board.fullmove_number}{'.' if board.turn == chess.WHITE else '...'}"
                if board.turn == side:
                    k = key(board)
                    if own.setdefault(k, move) != move:
                        report.append(f"   {number} {token}  <-- elsewhere {board.san(own[k])} here")
                        problems += 1
                    best = scores(board, side)
                    top = max(best.values())
                    got = best[move] if move in best else scores(board, side, [move])[move]
                    loss = top - got
                    flag = f"  <-- loses {loss:.2f}" if loss > ALLOWED.get(course, 0.4) and not (got >= 1.0 and loss <= 1.0) else ""
                    if flag and ply < opening:
                        flag = f"  (loses {loss:.2f}, the opening's move)"
                    else:
                        problems += bool(flag)
                    likely = chances(boards, [2000])[2000].get(move, 0)
                    report.append(f"   {number} {token}  {got:+.2f} (best {top:+.2f}) 2000:{likely:.0%}{flag}")
                else:
                    c = chances(boards, [1200, 1600])
                    flag = "  <-- rare" if c[1600].get(move, 0) < 0.05 and c[1200].get(move, 0) < 0.05 else ""
                    problems += bool(flag)
                    report.append(f"   {number} {token}  1600:{c[1600].get(move, 0):.0%} 1200:{c[1200].get(move, 0):.0%}{flag}")
                board.push(move)
                boards.append(board.copy())
                name = book.get(key(board), name)
            if board.turn == side:
                report.append("   <-- ends with the opponent's move")
                problems += 1
            print(f"-- {title}: {name}")
            print("\n".join(report))
    print(f"problems: {problems}")


try:
    if sys.argv[1:2] == ["tree"]:
        tree(sys.argv[2], int(sys.argv[3]), sys.argv[4:])
    else:
        check(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "courses.txt"))
finally:
    engine.quit()
