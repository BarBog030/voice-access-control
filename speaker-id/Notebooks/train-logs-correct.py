"""Normalize historical training log rows without machine-specific paths."""
import argparse
import csv
from pathlib import Path


def clean_log(source: Path, destination: Path):
    rows = []
    with source.open(newline="") as handle:
        for row in csv.reader(handle):
            if len(row) != 3 or not row[0].isdigit():
                continue
            rows.append((int(row[0]), float(row[1]), int(row[2])))
    if not rows:
        raise ValueError("The source contains no training log rows")
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(("step", "loss", "active_triplets"))
        writer.writerows((rows[0][0] + index, loss, count)
                         for index, (_, loss, count) in enumerate(rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    clean_log(args.source, args.destination)
