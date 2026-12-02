"""Normalize generated SVG whitespace without changing figure geometry."""

import argparse
from pathlib import Path
import xml.etree.ElementTree as ET


def normalize(path: Path, check: bool = False) -> bool:
    original = path.read_bytes()

    normalized = b"\n".join(
        line.rstrip(b" \t\r")
        for line in original.split(b"\n")
    ).rstrip(b"\n") + b"\n"

    ET.fromstring(original)
    ET.fromstring(normalized)

    changed = original != normalized

    if changed and not check:
        path.write_bytes(normalized)

    status = (
        "NEEDS NORMALIZATION"
        if changed and check
        else "NORMALIZED"
        if changed
        else "PASS"
    )

    print(f"{status}: {path.name}")

    return not changed or not check


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "directory",
        nargs="?",
        type=Path,
        default=Path("figures"),
    )
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    paths = sorted(args.directory.glob("*.svg"))

    if not paths:
        parser.error("No SVG files found")

    results = [
        normalize(path, args.check)
        for path in paths
    ]

    if not all(results):
        raise SystemExit(1)

    print(f"PASS: {len(paths)} valid SVG assets")


if __name__ == "__main__":
    main()
