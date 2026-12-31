"""Compares two lists of frame checksums, line by line."""

import sys

first, second = ([line.split() for line in open(name)] for name in sys.argv[1:3])
same = min(len(first), len(second))
different = [i for i in range(same) if first[i][2:] != second[i][2:]]
print(f"{len(first)} and {len(second)} frames, {len(different)} differ among the first {same}")
if different:
    print("first difference at frame", different[0], first[different[0]], second[different[0]])
sys.exit(bool(different) or len(first) != len(second))
