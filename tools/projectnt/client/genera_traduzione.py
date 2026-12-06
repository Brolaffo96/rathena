"""Genera la traduzione ROenglishRE per il nostro client, come ClientGenerator.bat
con le risposte "2" (Pre-Renewal) e "11" (2022-04-06).

Uso:  python tools/projectnt/client/genera_traduzione.py [cartella_ROenglishRE] [cartella_di_uscita]
"""
import shutil
import sys
from pathlib import Path

ROTP = Path(sys.argv[1] if len(sys.argv) > 1 else "C:/ProjectNT/ROenglishRE")
OUT = Path(sys.argv[2] if len(sys.argv) > 2 else "C:/ProjectNT/Traduzione2022")
TYPE = "Pre-Renewal"
# Stesso ordine del .bat: dal 2017-06-14 fino alla data del nostro client
DATES = ["2017-06-14", "2017-12-13", "2018-06-20", "2019-06-05", "2020-09-02",
         "2021-10-28", "2022-03-30", "2022-04-06"]


def copia(src):
    """Copia src dentro OUT, sovrascrivendo (come xcopy /E /Y)."""
    assert src.is_dir(), src
    shutil.copytree(src, OUT, dirs_exist_ok=True)
    print("copiato", src.relative_to(ROTP))


if OUT.exists():
    shutil.rmtree(OUT)
T = ROTP / "Translation"
copia(T / "Renewal")
copia(T / TYPE)
for d in DATES:
    c = T / "Compatibility" / d
    copia(c / TYPE if (c / TYPE).is_dir() else c)
# Font ufficiali (System\Font): senza, il client 2022 si ferma su RixSquirrel_10.eot
copia(ROTP / "Addons" / "Official Fonts")
# Nostre correzioni alle righe di msgstringtable.txt (riga intera, senza il # finale)
CORREZIONI = {
    # Menu col tasto destro su un personaggio: manda /ex nome, che da noi aggiunge alla lista degli ignorati
    # (src/custom/projectnt_social.hpp)
    "Block Chat (Toggle)": "Ignore",
    "Unblock Chat (Toggle)": "Stop ignoring", # /in nome: toglie dalla lista
}
msg = OUT / "data" / "msgstringtable.txt"
righe = msg.read_bytes().decode("latin-1").split("\r\n")
for i, r in enumerate(righe):
    if r.endswith("#") and r[:-1] in CORREZIONI:
        righe[i] = CORREZIONI[r[:-1]] + "#"
        print("corretto", r, "->", righe[i])
msg.write_bytes("\r\n".join(righe).encode("latin-1"))
n = sum(1 for p in OUT.rglob("*") if p.is_file())
print(f"Traduzione pronta in {OUT}: {n} file")
