"""Reconcile the ESPN snapshot with the catalog, ROM table and rendered pixels."""
import csv
import json
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from team_colors import LEAGUES, generate, group, luminance, read_csv

TEAM_BLACK = "282828"


def led(code, floor=120):
    if code == "000000":
        return TEAM_BLACK
    rgb = bytes.fromhex(code)
    peak = max(rgb)
    if peak >= floor:
        return code
    return bytes(int(v * floor / peak + .5) for v in rgb).hex().upper()


def rgb565(code):
    r, g, b = bytes.fromhex(code)
    return f"{(r >> 3) * 2048 + (g >> 2) * 32 + (b >> 3):04X}"


def main():
    for path, data in generate().items():
        assert path.read_text("utf8") == data, f"Stale {path}, run tools/team_colors.py"
    catalog = json.loads((ROOT / "remote/teams.json").read_text("utf8"))
    known = {(l, i) for l in LEAGUES for i, _, _ in catalog[l]}
    palette = {(r["group"], r["id"]): r for r in read_csv("palette.csv")}
    snapshot = read_csv("espn.csv")
    keys = {(r["league"], r["id"]) for r in snapshot}
    assert len(keys) == len(snapshot) and known <= keys
    assert palette.keys() <= {(group(l), i) for l, i in keys}
    portal = json.loads((ROOT / "web/colors.json").read_text("utf8"))
    for league, team in known:
        rgb = bytes.fromhex(portal[league][team])
        assert (luminance(rgb) + .05) / (luminance(bytes.fromhex("080e1a")) + .05) >= 7
    lines = [f'{LEAGUES.index(r["league"])} {r["id"]} "{r["abbr"]}" '
             f'{r["primary"] or "-"} {r["secondary"] or "-"}\n' for r in snapshot]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "colors.exe"
        subprocess.run(["g++", "-std=c++17", "-O2", "-Itest", "-Iinclude",
                        "test/test_team_colors.cpp", "-o", str(exe)], cwd=ROOT, check=True)
        output = subprocess.check_output([str(exe)], text=True, input="".join(lines)).splitlines()
    assert len(output) == len(snapshot)
    report = []
    counts = Counter()
    for r, line in zip(snapshot, output):
        league, team = r["league"], r["id"]
        source = palette.get((group(league), team))
        p, a, lp, la, fp, fa, name = line.split()
        listed = (league, team) in known
        if source:
            assert (p, a) == (source["primary"], source["secondary"]), r
            expected = (led(a), led(p)) if p == "000000" else (led(p), led(a))
            assert (lp, la) == expected, (r, expected, lp, la)
        else:
            assert not listed and (lp, la) == ("D0D0D0", TEAM_BLACK), r
        assert (fp, fa) == (rgb565(lp), rgb565(la)), r
        assert name == rgb565(led(lp, 160)), r
        counts["neutral" if not source else "listed" if listed else "extra"] += 1
        report.append([league, team, r["team"], "yes" if listed else "no",
                       r["primary"], r["secondary"], p if source else "", a if source else "",
                       lp, la, fp, fa, name, source["evidence"] if source else "unresolved",
                       source["reference"] if source else ""])
    if len(sys.argv) > 1:
        with Path(sys.argv[1]).open("w", newline="", encoding="utf8") as f:
            w = csv.writer(f, lineterminator="\n")
            w.writerow("league id team catalog feed_primary feed_secondary source_primary source_secondary "
                       "led_primary led_secondary rgb565_primary rgb565_secondary rgb565_name evidence reference".split())
            w.writerows(report)
    print(f"{len(snapshot)} pairs x 4 states, both rows passed. {dict(counts)}")


if __name__ == "__main__":
    main()
