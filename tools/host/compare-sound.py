"""Compares two recordings (raw, 16-bit, mono, 44100 Hz): how alike are they in each second?

The music must be the same. The sound effects may differ a little, because the port converts them
to 44100 Hz while mixing, with a simpler method than SDL's.
"""

import array
import math
import sys

RATE = 44100
first, second = (array.array("h", open(name, "rb").read()) for name in sys.argv[1:3])
print(f"sound: {len(first) / RATE:.1f} s and {len(second) / RATE:.1f} s", end="")
scores = []
for at in range(0, min(len(first), len(second)) - RATE, RATE):
    a, b = first[at : at + RATE], second[at : at + RATE]
    aa, bb = sum(x * x for x in a), sum(x * x for x in b)
    if aa == 0 and bb == 0:
        continue
    alike = sum(x * y for x, y in zip(a, b)) / math.sqrt(max(aa, 1) * max(bb, 1))
    scores.append((alike, at // RATE, math.sqrt(aa / RATE), math.sqrt(bb / RATE)))
scores.sort()
exact = sum(score[0] > 0.999999 for score in scores)
print(f", {len(scores)} seconds with sound, {exact} identical, likeness at least {scores[0][0]:.4f}, median {scores[len(scores) // 2][0]:.4f}")
print("least alike (likeness, second, loudness of each):", [tuple(round(x, 3) for x in score) for score in scores[:3]])
print("loudest sample:", max(map(abs, first)), max(map(abs, second)))
