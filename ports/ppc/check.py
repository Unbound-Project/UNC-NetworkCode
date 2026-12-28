"""Run the RPL host fixtures and check the PowerPC object format with Zig."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

SRC = Path(__file__).resolve().parent
EXTRA = {
    "port_probe": ["port_probe.c", "voice_wire.c"],
    "unc": ["endpoint.c", "mm_catalog.c"],
    "host_index": ["endpoint.c"],
    "ddl_bridge": ["ddl_v30.c", "host_settings_template.c"],
    "host_runtime": ["host_usercmd.c"],
    "party": ["schema.c"],
    "host_party": ["schema.c"],
    "host_snapshot": ["schema.c"],
    "codec": ["endpoint.c", "schema.c", "test_native_host_passthrough.c", "host_usercmd.c"],
    "lifecycle": ["endpoint.c", "schema.c", "test_native_host_passthrough.c"],
    "transport": ["test_native_host_passthrough.c"],
    "clientfields": ["test_native_host_passthrough.c"],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig")
    parser.add_argument("--scratch", type=Path)
    parser.add_argument("--bearssl", type=Path, help="BearSSL 0.6 source directory")
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    zig = shutil.which(args.zig)
    if not zig:
        parser.error("Point --zig at a Zig 0.13.0 executable")
    zig = Path(zig).resolve()
    if args.bearssl and not (args.bearssl / "inc/bearssl.h").is_file():
        parser.error("Expected inc/bearssl.h in --bearssl")
    with tempfile.TemporaryDirectory(dir=args.scratch, prefix="unc-ppc-") as folder:
        work = Path(folder).resolve()
        shutil.copyfile(SRC / "pc_settings_fixture.bin", work / "pc_settings_fixture.bin")
        env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(work / "cache"),
                   ZIG_LOCAL_CACHE_DIR=str(work / "local"), TEMP=str(work), TMP=str(work))

        def run(cmd):
            subprocess.run(cmd, cwd=work, env=env, check=True, timeout=180)

        def fixture(path):
            exe = work / (path.stem + (".exe" if os.name == "nt" else ""))
            extra = [SRC / name for name in EXTRA.get(path.stem[5:], [])]
            targets = [None]
            if path.stem in ("test_port_probe", "test_unc", "test_host_index", "test_atlas"):
                targets.extend(["UNC_PPC_PS3", "UNC_PPC_X360"])
            for target in targets:
                flags = ["-DUNC_PPC_TARGET=" + target] if target else []
                run([zig, "cc", "-O2", "-UNDEBUG", *flags, path, *extra, "-o", exe])
                args = [SRC / "platform-icons/atlas/menu_unc_platforms.ub"] if path.stem == "test_atlas" else []
                run([exe, *args])

        def compile_ppc(path):
            obj = work / (path.name + ".o")
            flags = ["-DUB_PERF", "-DUB_NET_IO"]
            if path.name == "motd_tls.c":
                flags += ["-I", SRC / "tls_shim", "-I", args.bearssl.resolve() / "inc"]
            run([zig, "cc", "-target", "powerpc-freestanding-eabi", "-mcpu=750",
                 "-O2", "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
                 "-fno-vectorize", "-fno-slp-vectorize", *flags, "-c", path, "-o", obj])
            header = obj.read_bytes()[:20]
            if header[:6] != b"\x7fELF\x01\x02" or header[18:20] != b"\0\x14":
                raise ValueError(f"Expected ELF32 big-endian PowerPC for {path.name}")

        tests = sorted(p for p in SRC.glob("test_*.c") if p.name != "test_native_host_passthrough.c")
        sources = sorted(p for p in SRC.iterdir() if p.suffix in (".c", ".S")
                         and not p.name.startswith("test_"))
        if not args.bearssl:
            sources.remove(SRC / "motd_tls.c")
            print("Skipping motd_tls.c. Supply --bearssl to compile the TLS adapter.")
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            list(pool.map(compile_ppc, sources))
            print(f"Verified {len(sources)} PowerPC objects", flush=True)
            list(pool.map(fixture, tests))
        print(f"Passed {len(tests)} host fixtures")


if __name__ == "__main__":
    main()
