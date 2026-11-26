"""Fa ingrandire il gioco da Windows sugli schermi ad alta risoluzione.

Uso:  python tools/projectnt/client/disattiva_dpi.py [C:/ProjectNT/Client2022/ProjectNT.exe]

L'eseguibile coreano si dichiara "DPI aware" (dpiAware = true) ma non ingrandisce nulla:
su un monitor 2K o 4K interfaccia e testi restano minuscoli. Con dpiAware = false Windows
ingrandisce da solo l'intera finestra del gioco secondo la scala dello schermo del giocatore
(Impostazioni > Schermo > Ridimensionamento, es. 125% su 2K, 150-200% su 4K), in finestra
e a schermo intero. Va rilanciato dopo ogni nuova creazione di ProjectNT.exe con WARP.
Usa mt.exe di Windows SDK (installato con Visual Studio).
"""
import glob
import subprocess
import sys
import tempfile
from pathlib import Path

EXE = Path(sys.argv[1] if len(sys.argv) > 1 else "C:/ProjectNT/Client2022/ProjectNT.exe")
MT = sorted(glob.glob("C:/Program Files (x86)/Windows Kits/10/bin/*/x64/mt.exe"))[-1]
VECCHIO = b">true</dpiAware>"
NUOVO = b">false</dpiAware>"

with tempfile.TemporaryDirectory() as tmp:
    man = Path(tmp) / "manifest.xml"
    subprocess.run([MT, "-nologo", f"-inputresource:{EXE};#1", f"-out:{man}"], check=True)
    testo = man.read_bytes()
    if NUOVO in testo:
        print("Gia' fatto: dpiAware e' gia' false")
        sys.exit(0)
    assert testo.count(VECCHIO) == 1, "dpiAware = true non trovato nel manifesto"
    man.write_bytes(testo.replace(VECCHIO, NUOVO))
    subprocess.run([MT, "-nologo", f"-manifest", str(man), f"-outputresource:{EXE};#1"], check=True)
    subprocess.run([MT, "-nologo", f"-inputresource:{EXE};#1", f"-out:{man}"], check=True)
    assert NUOVO in man.read_bytes()
print(f"{EXE}: dpiAware = false, ora Windows ingrandisce il gioco secondo la scala dello schermo")
