"""Project NT: beam (colonna di luce) sui drop a terra (Progetti futuri, punto 12).

Uso, dalla cartella principale del repository:
    python tools/projectnt/beam_drop.py
Scrive db/import/item_db_beam.yml (solo Id e Flags.DropEffect: il resto dell'oggetto non cambia),
poi in gioco @reloaditemdb.

Colori decisi da Simone (28/11/2026), il resto si vedra':
- carte (anche le evolved): rosso;
- frammenti delle carte: dorato (lo mette frammenti_carte.py, non questo file);
- armi e armature ("pezzi di gear"): viola, esclusi i costumi.
Colori possibili con il client 2022: BLUE, YELLOW, PURPLE, GREEN, RED (_PILLAR).

Dal 07/12/2026 (gruppo F, scheda Beams di Project NT Settings) il server sceglie il beam per ogni giocatore
(src/custom/projectnt_beam.hpp): carte, armi, armature e costumi seguono le voci del giocatore, i cui predefiniti
sono gli stessi colori di questo file. Il file generato resta valido ma per questi tipi non cambia piu' niente.
"""
import re
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
FILE = ["db/pre-re/item_db_usable.yml", "db/pre-re/item_db_equip.yml", "db/pre-re/item_db_etc.yml",
        "db/import/item_db_evolved.yml"]
COLORE = {"Card": "RED_PILLAR", "Weapon": "PURPLE_PILLAR", "Armor": "PURPLE_PILLAR"}


def oggetti():
    for f in FILE:
        testo = (RADICE / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        for b in re.split(r"\n(?=  - Id: )", testo):
            m = re.match(r"  - Id: (\d+)\n    AegisName: (\S+)\n(?:.*\n)*?    Type: (\w+)\n", b)
            if m:
                yield int(m.group(1)), m.group(2), m.group(3), "Costume_" in b


def main():
    out = ["# Generato da tools/projectnt/beam_drop.py: non modificarlo a mano.\n",
           "Header:\n  Type: ITEM_DB\n  Version: 3\n\nBody:\n"]
    conta = {}
    for id_, aegis, tipo, costume in oggetti():
        colore = COLORE.get(tipo)
        if not colore or costume:
            continue
        out.append(f"  - Id: {id_}   # {aegis}\n    Flags:\n      DropEffect: {colore}\n")
        conta[colore] = conta.get(colore, 0) + 1
    (RADICE / "db/import/item_db_beam.yml").write_bytes("".join(out).replace("\n", "\r\n").encode("utf-8"))
    print("scritto db/import/item_db_beam.yml:", ", ".join(f"{n} {c}" for c, n in conta.items()))


if __name__ == "__main__":
    main()
