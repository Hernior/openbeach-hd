"""Fingerprint the exact tracked inputs of the HD Windows build, not its commit ID."""
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
# These L0 scripts/goldens are read by the game/test runner at runtime, not compiled.
RUNTIME_TEST = re.compile(rb"tests/l0_[^/]+\.(txt|golden)")


def fingerprint(tree: bytes, environment: bytes) -> str:
    digest = hashlib.sha256(environment + b"\0")
    for entry in tree.split(b"\0"):
        if not entry:
            continue
        metadata, path = entry.split(b"\t", 1)
        if path.startswith(b"docs/") or RUNTIME_TEST.fullmatch(path):
            # Preserve names/modes so adding/deleting a file invalidates the cache.
            metadata = metadata.rsplit(b" ", 1)[0]
        digest.update(metadata + b"\t" + path + b"\0")
    return digest.hexdigest()


def main() -> None:
    tree = subprocess.check_output(["git", "ls-tree", "-r", "-z", "HEAD"], cwd=REPO)
    # CMake's CTest files contain absolute paths. Do not share across runner images or workspaces.
    environment = "\n".join(
        [str(REPO), os.environ.get("ImageOS", ""), os.environ.get("ImageVersion", ""),
         sys.executable, sys.version]
    ).encode("utf-8")
    print(fingerprint(tree, environment))


if __name__ == "__main__":
    main()
