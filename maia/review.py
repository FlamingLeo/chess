"""Scores a chess game's moves with Maia-3 at each of the given ratings, for the game's review.

The chess game runs it on the Python that Maia-3 is installed with:
    python -I -c <this file> <threads> <ratings> <fen> [moves]
with the ratings comma-separated and the moves in UCI notation (e.g. e2e4). For each rating it gives both players that
rating and has Maia-3's 79M model say how likely each move is in each position before a move, as Maia-3's UCI engine
sees the position (with the positions before it). It prints:
    white <sum> ...            the sum of the log probabilities of White's moves, one per rating (likewise "black")
    chances <ply> <rating> <move>:<probability> ...
                               for the position after <ply> moves and the <rating>th rating (from 0), the moves with a
                               probability of at least 0.001 and the move played
A problem it knows goes to stderr as "error: <message>", with exit status 1.
"""

import math
import sys
from collections import deque


def fail(message):
    print(f"error: {message}", file=sys.stderr, flush=True)
    sys.exit(1)


def main(argv):
    threads, ratings, fen, moves = int(argv[0]), [int(r) for r in argv[1].split(",")], argv[2], argv[3:]

    import chess
    import torch
    from maia3.dataset import get_historical_tokens, get_legal_moves_mask, tokenize_board
    from maia3.model_registry import resolve_checkpoint_path
    from maia3.uci import load_model, parse_args
    from maia3.utils import get_all_possible_moves, mirror_move

    # the model as downloaded once with maia3-cache
    torch.set_num_threads(threads)
    cfg = parse_args(["--model", "maia3-79m", "--use-uci-history", "--local-files-only", "--device", "cpu"])
    try:
        cfg.checkpoint_path = resolve_checkpoint_path(cfg.model_spec, local_files_only=True)
    except Exception:
        fail("Maia-3's model is not downloaded. Download it once with: maia3-cache --model maia3-79m")
    model = load_model(cfg)
    index = {move: i for i, move in enumerate(get_all_possible_moves())}

    # each position before a move: its board with the ones before it, its legal moves, the move played, the mover
    board = chess.Board(fen)
    history = deque([tokenize_board(board)], maxlen=cfg.history)
    tokens, masks, played, white = [], [], [], []
    for uci in moves:
        move = chess.Move.from_uci(uci)
        if move not in board.legal_moves:
            fail(f"{uci} is not a legal move in {board.fen()}")
        tokens.append(get_historical_tokens(history, cfg, base=0.0, inc=0.0, clk_left_before=0.0, clk_ponder=0.0))
        masks.append(get_legal_moves_mask(board, index))
        played.append(index[uci if board.turn == chess.WHITE else mirror_move(uci)])
        white.append(board.turn == chess.WHITE)
        board.push(move)
        history.append(tokenize_board(board))
    if not moves:
        fail("the game has no moves")
    tokens, masks, played, white = torch.stack(tokens), torch.stack(masks), torch.tensor(played), torch.tensor(white)

    # each move's probability with both players at each rating; the log probabilities of the moves played summed by
    # side, and the likely moves by name, turned back for Black
    names = get_all_possible_moves()
    sums = {"white": [], "black": []}
    chances = []
    n = len(moves)
    with torch.no_grad():
        for r, rating in enumerate(ratings):
            elos = torch.full((n,), rating, dtype=torch.long)
            logits, _, _ = model(tokens, elos, elos)
            logp = torch.log_softmax(logits.float().masked_fill(~masks, float("-inf")), dim=-1)
            played_logp = logp[torch.arange(n), played]
            sums["white"].append(float(played_logp[white].sum()))
            sums["black"].append(float(played_logp[~white].sum()))
            likely = logp >= math.log(0.001)
            likely[torch.arange(n), played] = True
            for (ply, index), chance in zip(likely.nonzero().tolist(), logp[likely].exp().tolist()):
                chances.append((ply, r, names[index] if white[ply] else mirror_move(names[index]), chance))
    for side in ("white", "black"):
        print(side, *sums[side])
    rows = {}
    for ply, r, name, chance in chances:
        rows.setdefault((ply, r), []).append(f"{name}:{chance:.4g}")
    for (ply, r), entries in sorted(rows.items()):
        print("chances", ply, r, *entries)
    sys.stdout.flush()


if __name__ == "__main__":
    main(sys.argv[1:])
