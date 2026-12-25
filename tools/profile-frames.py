"""Analyze frame timing CSVs with the upstream 3DS PortKit profiler."""

import argparse
import json
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--portkit", type=Path, required=True)
    parser.add_argument("--fps", type=float, default=30)
    args = parser.parse_args()
    if args.fps <= 0:
        parser.error("--fps must be positive")
    sys.path.insert(0, str(args.portkit.resolve()))
    from portkit.profile import analyze_frames

    report = analyze_frames(args.csv, 1000 / args.fps)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
