#!/usr/bin/env python3
"""Assembles the build tree for the Windows port.

  stage.py native <repo> <out>   upstream C++ (reference/) + windows/native overlay + small patches
  stage.py qml    <repo> <out>   the shell config (.config/quickshell/caelestia) + windows/overlay

Files are only rewritten when their content changes, so builds stay incremental.
The original sources are never edited. A patch whose target text has gone missing
is an error rather than a silent no-op.
"""
import re
import sys
from pathlib import Path


class Tree:
    def __init__(self, out: Path):
        self.out = out
        self.files: dict[str, bytes] = {}

    def add_dir(self, src: Path, prefix: str = "", skip=()):
        for path in src.rglob("*"):
            rel = path.relative_to(src).as_posix()
            if path.is_file() and not any(rel == s or rel.startswith(s + "/") for s in skip):
                self.files[prefix + rel] = path.read_bytes()

    def patch(self, name: str, *edits: tuple[str, str], count: int = 1):
        text = self.files[name].decode("utf-8").replace("\r\n", "\n")
        for old, new in edits:
            if text.count(old) < count:
                sys.exit(f"stage: patch target not found in {name}:\n{old}")
            text = text.replace(old, new)
        self.files[name] = text.encode("utf-8")

    def cut(self, name: str, start: str, end: str, new: str):
        """Replaces the text from `start` up to and including the next `end`."""
        text = self.files[name].decode("utf-8").replace("\r\n", "\n")
        a = text.find(start)
        b = text.find(end, a + len(start)) if a >= 0 else -1
        if b < 0:
            sys.exit(f"stage: cut target not found in {name}:\n{start}")
        self.files[name] = (text[:a] + new + text[b + len(end):]).encode("utf-8")

    def write(self):
        self.out.mkdir(parents=True, exist_ok=True)
        for rel, data in self.files.items():
            dest = self.out / rel
            if dest.is_file() and dest.read_bytes() == data:
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        for path in list(self.out.rglob("*")):
            if path.is_file() and path.relative_to(self.out).as_posix() not in self.files:
                path.unlink()


def stage_native(repo: Path, out: Path):
    from native_patches import apply

    tree = Tree(out)
    tree.add_dir(repo / "reference/caelestia-shell-2.7.0", "shell/")
    tree.add_dir(repo / "reference/caelestia-lib-0.1.0", "lib/")
    tree.add_dir(repo / "reference/m3shapes", "m3shapes/")
    # "core/x.hpp" is upstream's name for the headers in the module root
    for name in [n for n in tree.files if re.fullmatch(r"shell/[^/]+\.hpp", n)]:
        base = name.split("/")[1]
        tree.files[f"include/core/{base}"] = f'#pragma once\n#include "../../shell/{base}"\n'.encode()
    tree.add_dir(repo / "windows/native")
    apply(tree)
    tree.write()


def stage_qml(repo: Path, out: Path):
    from qml_patches import apply

    tree = Tree(out)
    tree.add_dir(repo / ".config/quickshell/caelestia")
    tree.add_dir(repo / "reference/fonts", "fonts/")
    tree.add_dir(repo / "windows/overlay")
    apply(tree)

    # Quickshell resolves "import qs.foo.bar" by itself. Plain Qt needs a qmldir per folder.
    dirs: dict[str, list[str]] = {}
    for rel in tree.files:
        if rel.endswith(".qml"):
            folder, _, name = rel.rpartition("/")
            dirs.setdefault(folder, []).append(name)
    for folder, names in dirs.items():
        lines = ["module " + ".".join(["qs", *filter(None, folder.split("/"))])]
        for name in sorted(names):
            stem = name[:-4]
            if not stem[0].isupper():
                continue
            text = tree.files[f"{folder}/{name}" if folder else name].decode("utf-8")
            singleton = re.search(r"^\s*pragma\s+Singleton\b", text, re.M)
            lines.append(f"{'singleton ' if singleton else ''}{stem} 1.0 {name}")
        tree.files[f"{folder}/qmldir" if folder else "qmldir"] = ("\n".join(lines) + "\n").encode()
    tree.write()


if __name__ == "__main__":
    mode, repo, out = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
    sys.path.insert(0, str(Path(__file__).parent))
    {"native": stage_native, "qml": stage_qml}[mode](repo, out)
