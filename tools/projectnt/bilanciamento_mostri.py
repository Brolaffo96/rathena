"""Bilanciamento dei mostri (livello e EXP) dai fogli di un membro del gruppo (08/12/2026).

Legge i CSV in tools/projectnt/bilanciamento_mostri/ (colonne ID, Nome, Lv_NUOVO, BaseEXP_TARGET_1x,
JobEXP_TARGET_1x; le altre colonne sono solo informazioni) e scrive db/import/mob_db_bilanciamento.yml,
importato da db/import/mob_db.yml. Nel database vanno i valori "1x": il rate del server
(base_exp_rate / job_exp_rate in conf/import/battle_conf.txt) li moltiplica.

Uso: python tools/projectnt/bilanciamento_mostri.py
Poi @reloadmobdb in gioco.
"""
import csv
import sys
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
CARTELLA = RADICE / "tools/projectnt/bilanciamento_mostri"
USCITA = RADICE / "db/import/mob_db_bilanciamento.yml"

sys.path.insert(0, str(RADICE / "tools/projectnt/documenti"))
import foglio_mostri as fm  # noqa: E402

# Non applicati, da decidere col gruppo: EXP data apposta bassa o mostri speciali.
ESCLUSI = {
    1285: "Archer Guardian: guardiano della WoE, EXP 1 apposta (non si deve farmare)",
    1875: "Dead King: EXP 1 apposta",
    1890: "The Immortal Koshei: boss di quest",
    2008: "Woomawang: boss di evento (4.000.000 HP), diventerebbe 2.018.427 EXP a 1x",
}


def leggi_csv():
    righe = {}
    for f in sorted(CARTELLA.glob("*.csv")):
        with open(f, encoding="utf-8-sig", newline="") as fp:
            for r in csv.DictReader(fp):
                if not (r.get("ID") or "").strip().isdigit():
                    continue
                mid = int(r["ID"])
                if mid in righe:
                    raise SystemExit(f"Id {mid} ({r['Nome']}) in due righe")
                righe[mid] = (r["Nome"], int(r["Lv_NUOVO"]), int(r["BaseEXP_TARGET_1x"]), int(r["JobEXP_TARGET_1x"]))
    return righe


def main():
    originale = {}
    fm.leggi_mob_file(RADICE / "db/pre-re/mob_db.yml", originale)
    righe = leggi_csv()
    out = [
        "# Project NT: livello e EXP dei mostri, generato da tools/projectnt/bilanciamento_mostri.py.",
        "# Non modificare a mano: cambia i CSV in tools/projectnt/bilanciamento_mostri/ e rilancia lo script.",
        "",
        "Header:",
        "  Type: MOB_DB",
        "  Version: 5",
        "",
        "Body:",
    ]
    n = 0
    for mid in sorted(righe):
        nome, lv, b, j = righe[mid]
        if mid in ESCLUSI:
            print("escluso", mid, ESCLUSI[mid])
            continue
        m = originale.get(mid)
        if m is None:
            raise SystemExit(f"Id {mid} ({nome}) non c'e' nel mob_db pre-re")
        campi = [(k, v) for k, v, att in (("Level", lv, m.get("Level", 1)), ("BaseExp", b, m.get("BaseExp", 0)),
                                         ("JobExp", j, m.get("JobExp", 0))) if int(att) != v]
        if not campi:
            continue
        out += [f"  # {nome}", f"  - Id: {mid}"]
        out += [f"    {k}: {v}" for k, v in campi]
        n += 1
    USCITA.write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"{n} mostri scritti in {USCITA.relative_to(RADICE)}")


if __name__ == "__main__":
    main()
