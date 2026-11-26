"""Fa ingrandire il gioco da Windows sugli schermi ad alta risoluzione.

Uso:  python tools/projectnt/client/disattiva_dpi.py [C:/ProjectNT/Client2022/ProjectNT.exe]

L'eseguibile coreano si dichiara "DPI aware" (dpiAware = true) ma non ingrandisce nulla:
su un monitor 2K o 4K interfaccia e testi restano minuscoli. Con dpiAware = false Windows
ingrandisce da solo l'intera finestra del gioco secondo la scala dello schermo del giocatore
(Impostazioni > Schermo > Ridimensionamento). Va rilanciato dopo ogni nuova creazione di
ProjectNT.exe con WARP.

Il manifesto si modifica SUL POSTO, con la stessa lunghezza: niente strumenti che ricostruiscono
le risorse (mt.exe le ricostruisce e rovina la sezione .xdiff aggiunta da WARP: il gioco non
partiva piu'). Per far stare "false" al posto di "true" si toglie standalone="yes" e si
compensa con spazi dopo l'intestazione XML.
"""
import shutil
import sys
from pathlib import Path

EXE = Path(sys.argv[1] if len(sys.argv) > 1 else "C:/ProjectNT/Client2022/ProjectNT.exe")
TESTA_V = b'<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
TESTA_N = b'<?xml version="1.0" encoding="UTF-8"?>'
DPI_V = b'WindowsSettings">true</dpiAware>'
DPI_N = b'WindowsSettings">false</dpiAware>'

dati = bytearray(EXE.read_bytes())
if dati.count(DPI_N) == 1:
    print("Gia' fatto: dpiAware e' gia' false")
    sys.exit(0)
assert dati.count(DPI_V) == 1 and dati.count(TESTA_V) == 1, "manifesto non riconosciuto"
a = dati.index(TESTA_V)
b = dati.index(DPI_V) + len(DPI_V)
vecchio = bytes(dati[a:b])
nuovo = TESTA_N + vecchio[len(TESTA_V):].replace(DPI_V, DPI_N)
spazi = len(vecchio) - len(nuovo)
assert spazi >= 0
nuovo = TESTA_N + b" " * spazi + nuovo[len(TESTA_N):]  # spazi tra intestazione e <assembly>: XML valido
assert len(nuovo) == len(vecchio)
dati[a:b] = nuovo
copia = EXE.with_name(EXE.stem + "_prima_dpi" + EXE.suffix)
if not copia.exists():
    shutil.copyfile(EXE, copia)
EXE.write_bytes(bytes(dati))
print(f"{EXE}: dpiAware = false (stessa lunghezza, {spazi} spazi di compensazione). Copia: {copia.name}")
