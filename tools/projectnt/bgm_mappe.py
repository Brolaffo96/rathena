r"""Project NT: tabella mappa -> musica per il map-server (Weather & music, e in futuro il jukebox).

Legge data\mp3nametable.txt dal client (il primo GRF di DATA.INI che lo contiene, come fa il client) e scrive
db/import/projectnt_bgm.txt: una riga "mappa<TAB>musica" (musica = nome del file in BGM\ senza .mp3, es. 08).
db/import e' solo locale: il file non va su git (e' un dato del client). Va rifatto quando cambia mp3nametable
(mappe nuove con mappe_hardcore.py / crea_patch_client.py), poi si riavvia il map-server.

Uso: python tools/projectnt/bgm_mappe.py [cartella del client]   (predefinita C:\ProjectNT\Client2022)
"""
import configparser
import re
import struct
import sys
import zlib
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
USCITA = RADICE / "db" / "import" / "projectnt_bgm.txt"
NOME = "data\\mp3nametable.txt"


def leggi_grf(percorso, nome):
    """Il file nome da un GRF 0x200 non cifrato, o None."""
    with open(percorso, "rb") as f:
        testata = f.read(46)
        if testata[:15] != b"Master of Magic":
            return None
        inizio, _, _, versione = struct.unpack("<IIII", testata[30:46])
        if versione != 0x200:
            return None
        f.seek(inizio + 46)
        lung_z, _ = struct.unpack("<II", f.read(8))
        tabella = zlib.decompress(f.read(lung_z))
        i = 0
        while i < len(tabella):
            j = tabella.index(b"\0", i)
            voce = tabella[i:j].decode("cp949", "replace")
            lung, _, reale, flag, pos = struct.unpack("<IIIBI", tabella[j + 1:j + 18])
            i = j + 18
            if voce.lower() == nome.lower() and flag == 1:
                f.seek(pos + 46)
                return zlib.decompress(f.read(lung))
    return None


def main():
    client = Path(sys.argv[1] if len(sys.argv) > 1 else r"C:\ProjectNT\Client2022")
    ini = configparser.ConfigParser()
    ini.read(client / "DATA.INI")
    grf = [ini["Data"][k] for k in sorted(ini["Data"], key=int)]
    dati = None
    for g in grf:
        dati = leggi_grf(client / g, NOME)
        if dati is not None:
            print(f"{NOME} da {g}")
            break
    if dati is None:
        sys.exit(f"{NOME} non trovato nei GRF di {client}")
    righe = {}
    for r in dati.decode("latin-1").splitlines():
        m = re.match(r"\s*([^#/\s]+)\.rsw#\s*bgm[\\/]+([^#]+?)(\.mp3)?#", r, re.I)
        if m:
            righe[m.group(1).lower()] = m.group(2)
    USCITA.write_text("// Generato da tools/projectnt/bgm_mappe.py: mappa<TAB>musica (BGM\\<musica>.mp3)\r\n" +
                      "".join(f"{k}\t{v}\r\n" for k, v in sorted(righe.items())), encoding="latin-1", newline="")
    print(f"{len(righe)} mappe -> {USCITA}")


if __name__ == "__main__":
    main()
