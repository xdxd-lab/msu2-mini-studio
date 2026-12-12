"""Reconstruct seven historical trees in a temporary bare Git repository."""
import csv
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
COMBINED = "8af7bef9c5ab8f120c799ed870d8a047d09e96ea"
OVERLAY = HERE.parents[1] / "2026-12-10/legacy-artifacts/source-overlays/source-02"
PROBE = ("docs/RESOURCE_PROBE_zh-TW.md", "msu2_macos_app/scripts/resource_probe.sh",
         "msu2_macos_app/tests/controller_resource_probe.cpp")
STATUS = "docs/STATUS_zh-TW.md"


def verify(work):
    objects = subprocess.check_output(
        ["git", "-C", str(HERE), "rev-parse", "--git-path", "objects"], text=True
    ).strip()
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env["GIT_ALTERNATE_OBJECT_DIRECTORIES"] = str((HERE / objects).resolve())

    def git(*args, data=None):
        return subprocess.check_output(["git", *args], cwd=work, env=env, input=data)

    def put(path, content):
        oid = git("hash-object", "-w", "--stdin", data=content).decode().strip()
        mode = "100755" if path.endswith(".sh") else "100644"
        git("update-index", "--add", "--cacheinfo", mode, oid, path)

    git("init", "--quiet", "--bare")
    with (HERE / "trees.csv").open(encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))
    order = ["early", "integrate", "flash", "long", "level", "disconnect", "duration"]
    if [r["id"] for r in rows] != order:
        raise ValueError("missing or reordered tree records")

    for row in rows:
        key = row["id"]
        if key in ("early", "integrate"):
            git("read-tree", row["parent"])
            for path in ("docs/README.md", *PROBE):
                put(path, (OVERLAY / (path + ".txt" if path.endswith(".md") else path)).read_bytes())
            lines = git("show", ":" + STATUS).splitlines(keepends=True)
            index, = [i for i, line in enumerate(lines) if line.startswith(b"| 06 |")]
            lines[index] = (HERE / "status-06.txt").read_bytes()
            put(STATUS, b"".join(lines))
        elif key in ("flash", "long"):
            git("read-tree", COMBINED + "^")
            paths = ("msu2_macos_app/tests/test_flash.cpp",) if key == "flash" else PROBE
            entries = git("ls-tree", "-z", COMBINED, "--", *paths)
            git("update-index", "-z", "--index-info", data=entries)
        else:
            # Walk back from long. Each delta depends on the verified preceding index.
            git("apply", "--cached", "--unidiff-zero", str(HERE / f"to-{key}.patch.txt"))
        tree = git("write-tree").decode().strip()
        count = git("ls-tree", "-rz", tree).count(bytes([0]))
        if tree != row["tree"] or count != int(row["entries"]):
            raise ValueError(f"{key}: unexpected tree {tree} or entry count {count}")
        print(key, tree, count, "PASS")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        verify(temp)
