"""Prepare a clean review tree. Never writes to the supplied game checkout."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
REV = "aba263b9ea93cc9219d2aa359e2e1a130447f5bb"
BROWSER = Path("Game/Client/Executable/modules/lui_pc/server_browser")


def reference(repo, dest):
    git = ["git", "-C", str(repo)]
    paths = (ROOT / "integration/engine-files.txt").read_text().splitlines()
    if any(not p.startswith(("Engine/", "Game/")) and p != "BlackOps2.buildscript"
           or ".." in p or ":" in p or "\\" in p for p in paths):
        raise ValueError("Invalid path in engine-files.txt")
    # Read only committed blobs, never the developer's work in progress.
    subprocess.run(git + ["cat-file", "-e", REV + "^{commit}"], check=True)
    with subprocess.Popen(git + ["cat-file", "--batch"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as proc:
        for path in paths:
            proc.stdin.write(f"{REV}:{path}\n".encode())
            proc.stdin.flush()
            header = proc.stdout.readline().split()
            if len(header) != 3 or header[1] != b"blob":
                proc.stdin.close()
                raise ValueError(f"Missing source at {REV}: {path}")
            data = proc.stdout.read(int(header[2]))
            if len(data) != int(header[2]) or proc.stdout.read(1) != b"\n":
                raise IOError(f"Incomplete blob: {path}")
            target = dest / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("git cat-file failed")
    print(f"Read {len(paths)} engine references at {REV}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--engine", type=Path, help="Local T6 engine Git repository containing the reference revision")
    parser.add_argument("--with-achievement-popups", action="store_true",
                        help="Add the optional client HUD popup, medal and sound files")
    args = parser.parse_args()
    out = args.output.resolve()
    if out.exists() or ROOT in out.parents or (args.engine and args.engine.resolve() in out.parents):
        parser.error("Choose a new directory outside both repositories")
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        tree = Path(tmp) / "review"
        if args.engine:
            reference(args.engine, tree / "engine-reference")
        for folder in (".github", "client", "ports", "vendor", "project-kennel", "integration", "tests"):
            shutil.copytree(ROOT / folder, tree / folder,
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        for name in ("CMakeLists.txt", "README.md", "LICENSE", "THIRD_PARTY.md"):
            shutil.copyfile(ROOT / name, tree / name)
        addon = Path("optional/achievement-popups")
        (tree / addon).mkdir(parents=True)
        shutil.copyfile(ROOT / addon / "README.md", tree / addon / "README.md")
        if args.with_achievement_popups:
            source = ROOT / addon / "client"
            if not source.is_dir():
                parser.error("Run --with-achievement-popups from the full UNC-NetworkCode checkout")
            shutil.copytree(source, tree / "client", dirs_exist_ok=True)
        subprocess.run([sys.executable, "-I", str(tree / "client/tools/lui/server_browser/embed_lua.py")],
                       check=True)
        if not (tree / "client" / BROWSER / "lui_server_browser_lua.inc").stat().st_size:
            raise ValueError("Empty browser include")
        out.mkdir()
        for child in tree.iterdir():
            child.rename(out / child.name)
    print(out)


if __name__ == "__main__":
    main()
