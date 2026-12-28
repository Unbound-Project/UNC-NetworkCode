"""Prepare a clean review tree. Never writes to the supplied game checkout."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
REV = "aba263b9ea93cc9219d2aa359e2e1a130447f5bb"
BROWSER = Path("Game/Client/Executable/modules/lui_pc/server_browser")
SOCKET_HEADER = Path("client/Game/Client/Executable/modules/net_direct_pc/net_direct_socket.h")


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


EXAMPLES = {
    "achievements": "Achievement menus and local token redemption",
    "achievement-popups": "HUD notification, medal and sound",
    "leaderboards": "Local Zombies leaderboards",
    "player-cards": "Emblems and calling cards",
    "globe": "Population globe panel, textures and shaders",
}
MARKER = re.compile(r"^(?:--|//) UNC example: ([a-z-]+)/([a-z-]+[.](?:lua|inc))$", re.M)


def add_examples(tree, enabled):
    for name in sorted(enabled):
        source = ROOT / "optional" / name / "client"
        if source.is_dir():
            shutil.copytree(source, tree / "client", dirs_exist_ok=True)
        elif name in ("achievement-popups", "globe", "leaderboards"):
            raise ValueError(f"Missing {name} assets. Stage from the full UNC checkout.")

    def expand(match):
        group, filename = match.groups()
        if group == "kennel":
            return (ROOT / "project-kennel" / filename).read_text().rstrip() if group in enabled else ""
        if group not in EXAMPLES:
            raise ValueError(f"Unknown example {group}")
        if group not in enabled:
            return ""
        fragment = ROOT / "optional" / group / filename
        return fragment.read_text(encoding="utf-8").rstrip()

    browser = tree / "client" / BROWSER
    for path in (browser / "pc_index_browser.lua", browser.parent / "lui_inject_server_browser.cpp",
                 tree / "ports/ppc/browser.lua"):
        source = path.read_text(encoding="utf-8")
        path.write_bytes(MARKER.sub(expand, source).encode("utf-8"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--engine", type=Path, help="Local T6 engine Git repository containing the reference revision")
    for name, description in EXAMPLES.items():
        parser.add_argument("--with-" + name, action="append_const", const=name,
                            dest="examples", help=description)
    parser.add_argument("--with-kennel", action="store_true", help="Include the separate k9 playlist content")
    parser.add_argument("--with-client-timing", action="store_true",
                        help="Enable browser ping and UDP receive improvements in the staged client")
    args = parser.parse_args()
    out = args.output.resolve()
    if out.exists() or ROOT in out.parents or (args.engine and args.engine.resolve() in out.parents):
        parser.error("Choose a new directory outside both repositories")
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        tree = Path(tmp) / "review"
        if args.engine:
            reference(args.engine, tree / "engine-reference")
        for folder in (".github", "client", "ports", "vendor", "integration", "tests"):
            shutil.copytree(ROOT / folder, tree / folder,
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        for name in ("CMakeLists.txt", "README.md", "LICENSE", "THIRD_PARTY.md"):
            shutil.copyfile(ROOT / name, tree / name)
        for folder in ("optional", "project-kennel"):
            (tree / folder).mkdir()
            shutil.copyfile(ROOT / folder / "README.md", tree / folder / "README.md")
        popup = Path("optional/achievement-popups")
        (tree / popup).mkdir()
        shutil.copyfile(ROOT / popup / "README.md", tree / popup / "README.md")
        if args.with_kennel:
            if not (ROOT / "project-kennel/assets").is_dir():
                parser.error("Stage Kennel from the full UNC checkout")
            shutil.copytree(ROOT / "project-kennel", tree / "project-kennel", dirs_exist_ok=True,
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        else:
            # The standalone policy test uses only this header and fixture.
            shutil.copytree(ROOT / "project-kennel/Engine", tree / "project-kennel/Engine")
            test = "project-kennel/test_kennel_policy.cpp"
            shutil.copyfile(ROOT / test, tree / test)
        add_examples(tree, set(args.examples or []) | ({"kennel"} if args.with_kennel else set()))
        if args.with_client_timing:
            header = tree / SOCKET_HEADER
            source = header.read_bytes()
            default = b"#define UNC_CLIENT_TIMING 0"
            if source.count(default) != 1:
                raise ValueError("Expected one UNC_CLIENT_TIMING default in the staged socket header")
            header.write_bytes(source.replace(default, b"#define UNC_CLIENT_TIMING 1"))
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
