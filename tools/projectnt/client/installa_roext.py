"""Installa ROExt 2024.12.13 (Ruri) nel client 2022.

Uso:  python tools/projectnt/client/installa_roext.py [cartella_ROExt] [cartella_client]

ROExt per i client nuovi prende il posto di cps.dll: il cps.dll di Gravity diventa cpsx.dll
(ROExt gli passa compress/uncompress). Le impostazioni sono in dinput.ini (accanto a questo script).
Per toglierlo: cancellare cps.dll e dinput.ini dal client e rinominare cpsx.dll in cps.dll.
Il file dell'autore sta in C:/ProjectNT/ROExt (fuori da Git).
"""
import shutil
import sys
from pathlib import Path

ROEXT = Path(sys.argv[1] if len(sys.argv) > 1 else "C:/ProjectNT/ROExt")
CLIENT = Path(sys.argv[2] if len(sys.argv) > 2 else "C:/ProjectNT/Client2022")

roext = (ROEXT / "cps.dll").read_bytes()
assert b"Ragnarok Extension" in roext.replace(b"\0", b""), "cps.dll di ROExt non riconosciuto"
attuale = CLIENT / "cps.dll"
gravity = CLIENT / "cpsx.dll"
if not gravity.exists():
    assert b"Ragnarok Extension" not in attuale.read_bytes().replace(b"\0", b""), "manca il cps.dll di Gravity"
    shutil.copyfile(attuale, gravity)
shutil.copyfile(ROEXT / "cps.dll", attuale)
shutil.copyfile(Path(__file__).resolve().parent / "dinput.ini", CLIENT / "dinput.ini")
print(f"ROExt installato in {CLIENT} (cps.dll di Gravity -> cpsx.dll)")
