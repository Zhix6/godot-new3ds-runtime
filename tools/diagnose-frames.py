"""Run PocketPort and PortKit on the runtime's frame timing CSV."""
import argparse
import json
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--pocketport", required=True, type=Path)
    parser.add_argument("--portkit", required=True, type=Path)
    args = parser.parse_args()
    sys.path[:0] = [str(args.pocketport.resolve()), str(args.portkit.resolve())]
    from pocketport.performance import diagnose
    from portkit.profile import analyze_frames

    print(json.dumps({"pocketport": diagnose(args.csv, 30),
                      "portkit": analyze_frames(args.csv, 1000 / 30)}, indent=2))


if __name__ == "__main__":
    main()
