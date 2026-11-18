"""Picks the game's puzzles from lichess's puzzle database (lichess_db_puzzle.csv.zst, CC0).

Usage: python3 select.py lichess_db_puzzle.csv.zst puzzles.qz

The most-played well-liked puzzles of each 100-point rating band, the same number from each, plus the most-played
ones of each theme and opening so that rare ones have some. Writes them as tab-separated lines (id, FEN, moves,
rating, rating deviation, themes, opening tags) compressed the way Qt's qUncompress reads.
"""
import csv, heapq, io, struct, subprocess, sys, zlib, collections

PER_BAND = 3500                 # from each 100-point band
PER_THEME = 300                 # the most played of each theme, opening family and variation
PER_FAMILY, PER_VARIATION = 50, 5


def rows(path):
    with subprocess.Popen(['zstd', '-dc', path], stdout=subprocess.PIPE) as zstd:
        yield from csv.DictReader(io.TextIOWrapper(zstd.stdout, encoding='utf-8', newline=''))


def key(r):
    # a popularity (likes minus dislikes as a share of the votes, in percent) of at least 85 and a settled rating
    # first, then the most played; None below 80, a deviation of 100 or 100 plays
    pop, rd, plays = int(r['Popularity']), int(r['RatingDeviation']), int(r['NbPlays'])
    if pop < 80 or rd > 100 or plays < 100:
        return None
    return (pop >= 85 and rd <= 90, plays)


def keep(heaps, name, size, k, pid):
    heap = heaps[name]
    if len(heap) < size:
        heapq.heappush(heap, (k, pid))
    elif (k, pid) > heap[0]:
        heapq.heapreplace(heap, (k, pid))


def main(source, target):
    bands, themes, families, variations = (collections.defaultdict(list) for _ in range(4))
    for r in rows(source):
        k = key(r)
        if k is None:
            continue
        pid = r['PuzzleId']
        keep(bands, int(r['Rating']) // 100, PER_BAND, k, pid)
        for t in r['Themes'].split():
            keep(themes, t, PER_THEME, k, pid)
        tags = r['OpeningTags'].split()
        if tags:
            keep(families, tags[0], PER_FAMILY, k, pid)
        if len(tags) > 1:
            keep(variations, tags[1], PER_VARIATION, k, pid)
    chosen = set()
    for heaps in (bands, themes, families, variations):
        for heap in heaps.values():
            chosen.update(pid for _, pid in heap)
    lines = []
    for r in rows(source):
        if r['PuzzleId'] in chosen:
            lines.append('\t'.join([r['PuzzleId'], r['FEN'], r['Moves'], r['Rating'], r['RatingDeviation'], r['Themes'], r['OpeningTags']]))
    # in FEN order, which compresses best
    lines.sort(key=lambda line: line.split('\t')[1])
    text = ('\n'.join(lines) + '\n').encode()
    packed = struct.pack('>I', len(text)) + zlib.compress(text, 9)
    with open(target, 'wb') as f:
        f.write(packed)
    print(f'{len(lines)} puzzles, {len(text)} bytes, {len(packed)} compressed', file=sys.stderr)


if __name__ == '__main__':
    main(*sys.argv[1:3])
