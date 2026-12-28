"""Run with python -B tests/test_staging.py [path-to-HKS-luacheck]."""
import itertools
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration"))
import stage


def check(tree, selected, checker):
    browser = Path("client") / stage.BROWSER
    files = [browser / "pc_index_browser.lua", browser.parent / "lui_inject_server_browser.cpp",
             Path("ports/ppc/browser.lua")]
    for path in files:
        (tree / path).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(stage.ROOT / path, tree / path)
    stage.add_examples(tree, selected)
    lua, native, ppc = [(tree / path).read_text(encoding="utf-8") for path in files]
    combined = lua + native + ppc
    for marker in ("UNC example:", "demo_recordPrivateMatch", "ub_tilt_lean", "ub_perf_mode", "ub_theater_record", "UnboundRecordHost"):
        assert marker not in combined, marker
    for source in (lua, ppc):
        assert "UNC SERVER BROWSER" in source and "UNC MATCHMAKING LOBBY" in source
    assert "NetDirectIndex_Heatmap(" in native and "T6Index.Heatmap()" in lua
    assert "T6Index.UnlockTokens" in native and "T6Index.ZombieProgress" in native
    for group, needles in {
        "achievements": ["LUI.createMenu.UNCAchievements", "UNC_ClaimAchievementTokens", 'uncRead("ach_mp")'],
        "player-cards": ["IX.setupEmblemBackgrounds =", "IX.cardCallingCard =", "EmblemSet_DiagLookup("],
        "leaderboards": ["IX.recordLeaderboard =", "UNC_LeaderboardFileRead", "local function openZombieBarracks", "frontButton(m,\"BARRACKS\",openZombieBarracks)"],
        "globe": ["IX.attachHeatmap = function", "LUI_RasterizeUNCHeatmap("],
        "kennel": ["Content_KennelReady()"],
    }.items():
        for needle in needles:
            assert (needle in combined) == (group in selected), (selected, needle)
    for group, path in {
        "achievement-popups": "client/Game/Client/Executable/include/client_achievement_toast.h",
        "globe": "client/assets/globe/pc/zone/all/unc_globe.ff",
        "leaderboards": browser / "unc_leaderboards/leaderboardzombie.lua",
    }.items():
        assert (tree / path).is_file() == (group in selected), (selected, path)
    if checker:
        for path in (files[0], files[2]):
            result = subprocess.run([checker, str(tree / path)], capture_output=True)
            # The pinned PC browser already wraps this stock scoreboard global.
            output = result.stdout + result.stderr
            warnings = [line for line in output.splitlines() if line.startswith(b"SETGLOBAL")]
            if result.returncode:
                assert path == files[0] and result.returncode == 4 and warnings == [
                    b"SETGLOBAL (fatal under LUI strict globals): CreateScoreBoardBody"
                ], (selected, path, output)
            assert b"OK: code" in result.stdout + result.stderr, (selected, path)


if __name__ == "__main__":
    groups = [*stage.EXAMPLES, "kennel"]
    for mask in itertools.product((False, True), repeat=len(groups)):
        with tempfile.TemporaryDirectory() as tmp:
            check(Path(tmp), set(itertools.compress(groups, mask)), sys.argv[1] if len(sys.argv) > 1 else None)
    print(f"Checked {2 ** len(groups)} staging combinations")
