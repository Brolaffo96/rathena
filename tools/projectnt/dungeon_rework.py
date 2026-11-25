"""Genera npc/custom/projectnt/mobs/ a partire da Dungeon_Rework.txt e dagli spawn originali.

Uso, dalla cartella principale:  python tools/projectnt/dungeon_rework.py

- I file originali non vengono toccati: si copiano con le modifiche applicate.
- npc/custom/projectnt/dungeon_rework.conf disattiva gli originali e carica le copie.
- "0 seconds" diventa 5000 ms: e' il minimo che rAthena applica agli spawn senza timer.
- Se il documento o gli spawn non coincidono piu', lo script si ferma senza scrivere nulla.
"""
import collections
import glob
import re
import sys
from pathlib import Path

SPEC = Path("tools/projectnt/Dungeon_Rework.txt")
OUT = Path("npc/custom/projectnt/mobs")
CONF = Path("npc/custom/projectnt/dungeon_rework.conf")

# Nome usato nel documento -> ID del mostro
ALIAS = {
    "Ogretooth / Tirfing": 1204, "Evil Cloud Hermit": 1412, "Wild Ginseng": 1413,
    "Hyegun": 1512, "Dancing Dragon": 1514, "Civil Servant": 1513, "Chung E": 1631,
    "Arclouse": 1194, "Bow Guardian": 1830, "Constant (variant 1)": 1738,
    "Constant (variant 2)": 1745, "Skeleton Prisoner": 1196, "Zombie Prisoner": 1197,
}
# Un solo mostro nel documento, due ID negli spawn
MULTI = {"Skogul": [1752, 1761], "Frus": [1753, 1762]}
# Mappe di Glast Heim: respawn a 0 anche per i mostri non elencati
GLAST = re.compile(r"^(glast_01|gl_(church|chyard|cas0\d|prison1?|knt0\d|in01|sew0\d|dun0\d|step))$")
# MVP e miniboss di Glast Heim, piu' Giant Whisper (timer proprio, come in Payon)
GLAST_KEEP = {1272, 1302, 1283, 1203, 1204, 1200, 1268, 1186}


def norm(s):
    return re.sub(r"[^a-z0-9]", "", re.sub(r"\[.*?\]|\(.*?\)", "", s).lower())


def read_spec():
    rows, mp, started = [], None, False
    for line in SPEC.read_text(encoding="utf-8-sig").splitlines():
        line = line.rstrip()
        if re.match(r"\d\d\. [A-Z]", line):
            started, mp = True, None
        m = re.match(r".* — (\w+)(?: \(F\d\))?$", line)
        if m and started:
            mp = m[1]
            continue
        if line.startswith("Notes:"):
            mp = None
        m = re.match(r"(.+?)\s{2,}(\d+)\s+([+-]?\d+)\s+(\d+)\s+(.+)$", line)
        if m and mp:
            row = (mp, m[1].strip(), int(m[2]), int(m[3]), int(m[4]), m[5].strip())
            assert row[2] + row[3] == row[4], row
            rows.append(row)
    return rows


def parse(line):
    if line.startswith("//"):
        return None
    p = line.rstrip("\r\n").split("\t")
    if len(p) < 4 or p[1] not in ("monster", "boss_monster"):
        return None
    pos, args = p[0].split(","), p[3].split(",")
    return {"map": pos[0], "pos": pos[1:], "type": p[1], "name": p[2],
            "id": int(args[0]), "n": int(args[1]), "rest": args[2:]}


def fmt(s):
    return "\t".join([",".join([s["map"]] + s["pos"]), s["type"], s["name"],
                      ",".join([str(s["id"]), str(s["n"])] + s["rest"])])


def whole(s):
    return s["pos"][0] == "0" and s["pos"][1] == "0"


def untimed(s):
    return not s["rest"] or s["rest"][0] in ("0", "5000")


def apply_rows(rows, files):
    by_map = collections.defaultdict(list)
    for f, lines in files.items():
        for i, line in enumerate(lines):
            s = parse(line)
            if s:
                by_map[s["map"]].append((f, i, s))
    changed, removed, added = {}, set(), collections.defaultdict(list)
    combined = {}
    for mp, name, orig, change, final, timer in rows:
        if name == "Ktullanux (MVP)":
            continue  # evocato da una quest, nessuno spawn
        names = {s["id"]: s["name"] for _, _, s in by_map[mp]}
        m = re.search(r"\[(\d+)\]", name)
        if m:
            ids = [int(m[1])]
        elif name in MULTI:
            ids = MULTI[name]
        elif name in ALIAS:
            ids = [ALIAS[name]]
        else:
            ids = [i for i in names if norm(names[i]) == norm(name)]
        key = (mp, tuple(ids))
        old = combined.get(key)
        if old:  # stesso mostro diviso in due righe del documento
            assert old[4] == timer
            combined[key] = (name, old[1] + orig, old[2] + change, old[3] + final, timer)
        else:
            assert ids, (mp, name)
            combined[key] = (name, orig, change, final, timer)
    for (mp, ids), (name, orig, change, final, timer) in combined.items():
        groups = [g for g in by_map[mp] if g[2]["id"] in ids]
        assert sum(g[2]["n"] for g in groups) == orig, (mp, name, orig, groups)
        if timer == "Removed":
            removed |= {(f, i) for f, i, _ in groups}
            continue
        if not groups:
            f = next(f for f, _, _ in by_map[mp])
            last = max(i for g, i, _ in by_map[mp] if g == f)
            added[(f, last)].append({"map": mp, "pos": ["0", "0"], "type": "monster", "name": name,
                                     "id": ids[0], "n": final, "rest": ["5000", "0"]})
            continue
        new = [dict(s) for _, _, s in groups]
        if change > 0:
            big = [k for k, s in enumerate(new) if whole(s) and s["id"] == ids[0]]
            if big:  # gruppo su tutta la mappa, meglio se senza timer
                k = max(big, key=lambda k: (untimed(new[k]), new[k]["n"]))
                new[k]["n"] += change
            else:  # solo punti fissi: si distribuisce in modo uniforme
                for k in range(change):
                    new[k % len(new)]["n"] += 1
        for _ in range(-change if change < 0 else 0):
            max(new, key=lambda s: s["n"])["n"] -= 1
        for s in new:
            assert s["n"] > 0 and s["type"] == "monster" or change == 0, (mp, name)
            if timer == "0 seconds":
                assert s["type"] == "monster", s
                s["rest"] = ["5000", "0"] + s["rest"][2:]
        for (f, i, s), t in zip(groups, new):
            if s != t:
                changed[(f, i)] = t
    listed = {(mp, i) for mp, ids in combined for i in ids}
    for mp, groups in by_map.items():
        if GLAST.match(mp):
            for f, i, s in groups:
                if (mp, s["id"]) not in listed and s["id"] not in GLAST_KEEP and not untimed(s):
                    assert s["type"] == "monster"
                    changed[(f, i)] = {**s, "rest": ["5000", "0"] + s["rest"][2:]}
    out = {}
    for f, lines in files.items():
        res = []
        for i, line in enumerate(lines):
            if (f, i) not in removed:
                res.append(fmt(changed[(f, i)]) if (f, i) in changed else line)
            res += [fmt(s) for s in added.get((f, i), [])]
        out[f] = res
    return out, combined, changed, removed


def verify(files, out, combined):
    """Controllo indipendente sul risultato."""
    def groups(fs):
        d = collections.defaultdict(list)
        for lines in fs.values():
            for s in filter(None, map(parse, lines)):
                d[(s["map"], s["id"])].append(s)
        return d
    a, b = groups(files), groups(out)
    seen = set()
    for (mp, ids), (name, orig, change, final, timer) in combined.items():
        got = [s for i in ids for s in b.get((mp, i), [])]
        assert sum(s["n"] for s in got) == final, (mp, name, final, got)
        if timer == "0 seconds":
            assert all(s["rest"][:2] == ["5000", "0"] for s in got), (mp, name)
        elif change == 0:
            assert got == [s for i in ids for s in a[(mp, i)]], (mp, name)
        elif timer != "Removed":
            old = [s for i in ids for s in a[(mp, i)]]
            assert [s["rest"] for s in old] == [s["rest"] for s in got], (mp, name)
        seen |= {(mp, i) for i in ids}
    for k in set(a) | set(b):
        if k in seen:
            continue
        if GLAST.match(k[0]) and k[1] not in GLAST_KEEP:
            assert [s["n"] for s in a[k]] == [s["n"] for s in b[k]], k
            assert all(untimed(s) for s in b[k]), k
        else:
            assert a[k] == b[k], k
    # gli spawn di tipo boss_monster (MVP) devono essere identici
    for k, v in a.items():
        if any(s["type"] == "boss_monster" for s in v):
            assert v == b[k], k


def main():
    rows = read_spec()
    maps = {r[0] for r in rows}
    files = {}
    for f in sorted(glob.glob("npc/pre-re/mobs/**/*.txt", recursive=True)):
        f = Path(f).as_posix()
        lines = Path(f).read_text(encoding="utf-8").splitlines()
        if any(s["map"] in maps or GLAST.match(s["map"]) for s in filter(None, map(parse, lines))):
            files[f] = lines
    out, combined, changed, removed = apply_rows(rows, files)
    verify(files, out, combined)
    OUT.mkdir(parents=True, exist_ok=True)
    conf = ["// Project NT: rework dei dungeon. File generato da tools/projectnt/dungeon_rework.py",
            "// Disattiva gli spawn originali e carica le nostre copie."]
    for f, lines in out.items():
        head = ["// Project NT: copia modificata di " + f,
                "// Generata da tools/projectnt/dungeon_rework.py", ""]
        with open(OUT / Path(f).name, "w", encoding="utf-8", newline="\r\n") as h:
            h.write("\n".join(head + lines) + "\n")
        conf += ["delnpc: " + f, "npc: " + (OUT / Path(f).name).as_posix()]
    with open(CONF, "w", encoding="utf-8", newline="\r\n") as h:
        h.write("\n".join(conf) + "\n")
    print(f"{len(rows)} righe, {len(maps)} mappe, {len(files)} file: "
          f"{len(changed)} spawn cambiati, {len(removed)} rimossi. Verifica superata.")
    if "-v" in sys.argv:
        for (f, i), s in changed.items():
            print(files[f][i], "=>", fmt(s))


if __name__ == "__main__":
    main()
