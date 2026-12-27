"""Validate a completed, unattended isolated menu run."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
lines = (root / "menu.log").read_text().splitlines()
expected = [
    "mount", "loading title", "title attached", "slots attached",
    "slots visible: true", "slot index 0", "slot index 1", "down: 1",
    "returned: true", "reopened: true", "slot index 0",
]
if [line for line in lines if not line.startswith("input ")] != expected:
    raise SystemExit(f"Unexpected navigation trace: {lines}")
boot = (root / "boot-results.log").read_text().split("SESSION ")[-1]
if "TEST isolated menu" not in boot or "GAME first GPU frame completed" not in boot or "OOM " in boot:
    raise SystemExit("No completed GPU frame or out of memory")
errors = (root / "boot-errors.log").read_text().strip()
if errors:
    raise SystemExit(errors[:800])
print("PASS isolated menu, D-pad down, B, A, first frame, clean error log")
