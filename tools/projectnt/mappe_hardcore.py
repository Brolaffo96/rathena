"""Project NT: mappe hardcore (copie di mappe esistenti con piu' mostri).

Uso, dalla cartella principale del repository:
    python tools/projectnt/mappe_hardcore.py
Scrive i file del server:
    db/import/map_cache.dat                    le celle delle mappe copiate (dalla cache originale)
    db/import/map_index.txt                    i nomi nuovi (blocco tra i segni "Project NT")
    conf/import/map_conf.txt                   le righe "map:" (fuori da Git: lo script le aggiunge)
    npc/custom/projectnt/mappe_hardcore.txt    mapflag, warp, spawn triplicati e l'NPC di passaggio
poi va riavviato il map-server (mappe nuove: non basta un reload).
Il client (mappe.grf con le mappe copiate, nome e musica) lo fa crea_patch_client.py con file_client().

Regole decise da Simone (28/11/2026), per ora solo per la prova:
- le tre mappe di Thor (thor_v01, thor_v02, thor_v03), con il nome della mappa + "_hc";
- spawn: quelli della mappa normale moltiplicati per MOLTIPLICATORE (gli MVP restano uno);
- un NPC all'inizio di ogni mappa normale porta nella hardcore, e nello stesso punto della hardcore
  lo stesso NPC riporta nella normale;
- i warp tra le mappe copiate restano tra le hardcore; quelli verso altre mappe restano uguali.
Ancora da decidere (Progetti futuri, punto 11): mostri piu' forti, drop, regole e penalita'.
"""
import re
import struct
import sys
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
MOLTIPLICATORE = 3
SUFFISSO = "_hc"

# mappa normale: (nome mostrato nel client, cella dell'NPC (x, y, direzione))
MAPPE = {
    "thor_v01": ("Thor Volcano Dungeon", (24, 231, 4)),
    "thor_v02": ("Thor Volcano Dungeon", (81, 205, 4)),
    "thor_v03": ("Thor Volcano Dungeon", (38, 264, 4)),
}
# da dove si leggono spawn e warp della mappa normale (il primo che esiste)
SPAWN = ["npc/custom/projectnt/mobs/thor_v.txt", "npc/pre-re/mobs/dungeons/thor_v.txt"]
WARP = ["npc/warps/dungeons/thor_v.txt"]
MAPFLAG = "npc/mapflag"
NPC_SPRITE = "4_M_TELEPORTER"
# mapflag in piu' sulle copie: "angry" = mostri Angry (src/custom/projectnt_angry.hpp, valori in battle_conf)
MAPFLAG_HARDCORE = ["angry"]

INIZIO, FINE = "// Project NT: mappe hardcore (tools/projectnt/mappe_hardcore.py)", "// Project NT: fine mappe hardcore"


def hc(mappa):
    return mappa + SUFFISSO


def cache():
    """Copia le voci delle mappe dalla cache originale con il nome nuovo."""
    d = (RADICE / "db/map_cache.dat").read_bytes()
    n = struct.unpack("<H", d[4:6])[0]
    p, voci = 8, []
    for _ in range(n):
        nome = d[p:p + 12].split(b"\0")[0].decode()
        ln = struct.unpack("<i", d[p + 16:p + 20])[0]
        if nome in MAPPE:
            nuovo = hc(nome).encode()
            assert len(nuovo) < 12, nuovo
            voci.append(nuovo.ljust(12, b"\0") + d[p + 12:p + 20 + ln])
        p += 20 + ln
    assert len(voci) == len(MAPPE), "mappa non trovata in db/map_cache.dat"
    corpo = b"".join(voci)
    return struct.pack("<IHxx", 8 + len(corpo), len(voci)) + corpo


def blocco(testo, righe, commento="//"):
    """Mette (o rimette) le righe tra i segni INIZIO e FINE in fondo al file."""
    inizio, fine = INIZIO.replace("//", commento, 1), FINE.replace("//", commento, 1)
    testo = re.sub(r"\r?\n?" + re.escape(inizio) + r".*?" + re.escape(fine) + r"\r?\n?", "\n", testo, flags=re.S)
    return testo.rstrip("\r\n") + "\n" + "\n".join([inizio] + righe + [fine]) + "\n"


def leggi(elenco):
    for f in elenco:
        if (RADICE / f).exists():
            return f, (RADICE / f).read_text(encoding="utf-8", errors="replace")
    sys.exit(f"nessuno di questi file esiste: {elenco}")


def script_npc():
    out = ["//===== Project NT ===========================================",
           "//= Mappe hardcore: generato da tools/projectnt/mappe_hardcore.py, non modificarlo a mano.",
           f"//= Spawn: quelli della mappa normale x{MOLTIPLICATORE} (MVP esclusi).",
           "//============================================================", ""]
    # mapflag della mappa normale
    out.append("// Mapflag (copiati dalle mappe normali)")
    for f in sorted((RADICE / MAPFLAG).glob("*.txt")):
        for r in f.read_text(encoding="utf-8", errors="replace").splitlines():
            c = r.split("\t")
            if len(c) >= 3 and c[0] in MAPPE and c[1] == "mapflag":
                out.append("\t".join([hc(c[0])] + c[1:]))
    out.append("// Mapflag delle mappe hardcore")
    for m in MAPPE:
        out += [f"{hc(m)}\tmapflag\t{f}" for f in MAPFLAG_HARDCORE]
    # warp: le uscite tra mappe copiate portano nelle copie
    f, testo = leggi(WARP)
    out += ["", f"// Warp (da {f})"]
    for r in testo.splitlines():
        m = re.match(r"(\w+),(\d+,\d+,\d+)\twarp\t(\S+)\t(\d+,\d+),(\w+),(\d+,\d+)$", r.strip())
        if m and m.group(1) in MAPPE:
            dest = hc(m.group(5)) if m.group(5) in MAPPE else m.group(5)
            out.append(f"{hc(m.group(1))},{m.group(2)}\twarp\t{m.group(3)}{SUFFISSO}\t{m.group(4)},{dest},{m.group(6)}")
    # spawn moltiplicati
    f, testo = leggi(SPAWN)
    out += ["", f"// Spawn (da {f}, x{MOLTIPLICATORE})"]
    for r in testo.splitlines():
        c = r.split("\t")
        if len(c) == 4 and c[0].split(",")[0] in MAPPE and c[1] in ("monster", "boss_monster"):
            pos = c[0].split(",")
            pos[0] = hc(pos[0])
            dati = c[3].split(",")
            if c[1] == "monster":
                dati[1] = str(int(dati[1]) * MOLTIPLICATORE)
            out.append("\t".join([",".join(pos), c[1], c[2], ",".join(dati)]))
    # NPC di passaggio: nella normale porta nella hardcore, nella hardcore riporta nella normale
    out += ["", "// NPC di passaggio (stesso punto nelle due mappe)",
            "-\tscript\tHardcore Guide#hc\t-1,{",
            "\t.@mappa$ = strnpcinfo(4);  // 4 = mappa dell'NPC",
            "\t.@hc = compare(.@mappa$, \"" + SUFFISSO + "\");",
            "\t.@normale$ = .@hc ? replacestr(.@mappa$, \"" + SUFFISSO + "\", \"\") : .@mappa$;",
            "\tgetmapxy(.@m$, .@x, .@y, BL_NPC);",
            "\tmes \"[Hardcore Guide]\";",
            "\tif (.@hc) {",
            "\t\tmes \"Had enough? I can take you back to the ^0000FFnormal^000000 version of this place.\";",
            "\t\tnext;",
            "\t\tif (select(\"Go back to the normal map:Stay here\") == 2)",
            "\t\t\tclose;",
            "\t\twarp .@normale$, .@x, .@y + 1;",
            "\t\tend;",
            "\t}",
            "\tmes \"This is the ^FF0000Hardcore^000000 version of this map:\";",
            f"\tmes \"there are {MOLTIPLICATORE} times as many monsters.\";",
            "\tmes \"Do you want to enter?\";",
            "\tnext;",
            "\tif (select(\"Enter the Hardcore map:Not now\") == 2)",
            "\t\tclose;",
            "\twarp .@mappa$ + \"" + SUFFISSO + "\", .@x, .@y + 1;",
            "\tend;",
            "}"]
    for k, (mappa, (_, (x, y, d))) in enumerate(MAPPE.items(), 1):  # nomi corti: massimo 24 caratteri
        for m, s in ((mappa, "n"), (hc(mappa), "h")):
            out.append(f"{m},{x},{y},{d}\tduplicate(Hardcore Guide#hc)\tHardcore Guide#{k}{s}\t{NPC_SPRITE}")
    return "\n".join(out) + "\n"


def file_client(leggi_grf, dati_grf, mapname, mp3name):
    """File del client: mappe copiate (per mappe.grf) e tabelle del nome e della musica (per projectnt.grf).
    leggi_grf(grf, nome) e' quella di crea_patch_client; mapname e mp3name sono le tabelle della traduzione."""
    mappe = {}
    for m in MAPPE:
        for est in ("rsw", "gnd", "gat"):
            mappe[f"data\\{hc(m)}.{est}"] = leggi_grf(dati_grf, f"data\\{m}.{est}")
        mini = "data\\texture\\유저인터페이스\\map\\"
        mappe[mini + hc(m) + ".bmp"] = leggi_grf(dati_grf, mini + m + ".bmp")
    nomi = [f"{hc(m)}.rsw#{nome} (Hardcore)#".encode("ascii") for m, (nome, _) in MAPPE.items()]
    musica = []
    for m in MAPPE:
        r = re.search(rb"(?m)^" + re.escape(m.encode()) + rb"\.rsw#([^#\r\n]*)#", mp3name)
        if r:
            musica.append(hc(m).encode() + b".rsw#" + r.group(1) + b"#")

    def unisci(base, nuove):
        return base.rstrip(b"\r\n") + b"\r\n" + b"\r\n".join(nuove) + b"\r\n"
    return mappe, {"data\\mapnametable.txt": unisci(mapname, nomi), "data\\mp3nametable.txt": unisci(mp3name, musica)}


def main():
    (RADICE / "db/import/map_cache.dat").write_bytes(cache())
    print("scritto db/import/map_cache.dat")
    f = RADICE / "db/import/map_index.txt"
    f.write_bytes(blocco(f.read_text(encoding="utf-8"), [hc(m) for m in MAPPE]).replace("\n", "\r\n").replace("\r\r", "\r").encode())
    print("scritto db/import/map_index.txt")
    f = RADICE / "conf/import/map_conf.txt"
    f.write_bytes(blocco(f.read_text(encoding="utf-8"), [f"map: {hc(m)}" for m in MAPPE]).replace("\n", "\r\n").replace("\r\r", "\r").encode())
    print("scritto conf/import/map_conf.txt (solo le righe map:)")
    (RADICE / "npc/custom/projectnt/mappe_hardcore.txt").write_bytes(script_npc().replace("\n", "\r\n").encode())
    print("scritto npc/custom/projectnt/mappe_hardcore.txt")


if __name__ == "__main__":
    main()
