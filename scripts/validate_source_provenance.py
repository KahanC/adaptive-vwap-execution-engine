"""Validate frozen research sources and documented post-freeze changes."""

import hashlib
import json
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def validate():
    manifest_path = (
        ROOT / "research/held_out_source_fingerprints.json"
    )

    record_path = (
        ROOT / "research/post_freeze_changes.json"
    )

    manifest = json.loads(manifest_path.read_text())
    record = json.loads(record_path.read_text())
    changes = record["changes"]

    require(
        record["schema_version"] == 1,
        "Unsupported provenance schema",
    )

    require(
        record["original_manifest_sha256"]
        == sha256(manifest_path.read_bytes()),
        "Original frozen manifest has changed",
    )

    require(
        len(manifest) == record["frozen_source_count"],
        "Frozen source count mismatch",
    )

    require(
        set(changes).issubset(manifest),
        "Unknown source in provenance record",
    )

    unchanged = 0
    modified = set()

    for name, expected in manifest.items():
        original = subprocess.check_output(
            [
                "git",
                "show",
                f'{record["reference_commit"]}:{name}',
            ],
            cwd=ROOT,
        )

        require(
            sha256(original) == expected,
            f"Historical fingerprint mismatch: {name}",
        )

        current = (ROOT / name).read_bytes()
        actual = sha256(current)

        if actual == expected:
            unchanged += 1
            continue

        require(
            name in changes,
            f"Undocumented modification: {name}",
        )

        entry = changes[name]

        require(
            entry["original_sha256"] == expected,
            f"Original fingerprint mismatch: {name}",
        )

        require(
            entry["current_sha256"] == actual,
            f"Current fingerprint mismatch: {name}",
        )

        require(
            entry["original_commit"]
            == record["reference_commit"],
            f"Historical reference mismatch: {name}",
        )

        require(
            entry["research_methodology_changed"] is False,
            f"Research methodology modification: {name}",
        )

        classification = entry["classification"]

        if classification == "whitespace_only":
            require(
                original.split() == current.split(),
                f"Non-whitespace modification: {name}",
            )

        elif classification == "build_infrastructure":
            require(
                name == "CMakeLists.txt",
                f"Unexpected infrastructure source: {name}",
            )

        else:
            raise RuntimeError(
                f"Unknown modification classification: {name}"
            )

        modified.add(name)
        print(f"PASS: Documented modification: {name}")

    require(
        modified == set(changes),
        "Provenance modification inventory mismatch",
    )

    require(
        unchanged == record["unchanged_source_count"],
        "Unchanged source count mismatch",
    )

    require(
        len(modified) == record["modified_source_count"],
        "Modified source count mismatch",
    )

    print(f"PASS: {len(manifest)} historical sources authenticated")
    print(f"PASS: {unchanged} frozen sources unchanged")
    print(f"PASS: {len(modified)} documented modifications")
    print("PASS: Original research provenance preserved")


if __name__ == "__main__":
    validate()
