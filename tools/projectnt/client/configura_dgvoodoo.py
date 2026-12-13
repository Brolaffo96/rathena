"""Prepara dgVoodoo2 per il client 2022 (DirectX 7 tradotto in DirectX 11/12).

Uso:  python tools/projectnt/client/configura_dgvoodoo.py [cartella_dgVoodoo_estratta] [cartella_client]

Copia nel client DDraw.dll e D3DImm.dll (versione x86, perche' il client e' a 32 bit) e un
dgVoodoo.conf con le nostre impostazioni. Per toglierlo basta cancellare i tre file dal client.
"""
import re
import shutil
import sys
from pathlib import Path

SRC = Path(sys.argv[1] if len(sys.argv) > 1 else "C:/ProjectNT/dgVoodoo2/estratto")
CLIENT = Path(sys.argv[2] if len(sys.argv) > 2 else "C:/ProjectNT/Client2022")

# (sezione, chiave, valore)
IMPOSTAZIONI = [
    # Con stretched_ar dgVoodoo ingrandisce il gioco ma il cursore di Windows resta nelle
    # coordinate del desktop. Lascia la scala allo schermo o alla scheda video.
    ("General", "ScalingMode", "unspecified"),
    # Come MyRO (stesso eseguibile 2022-04-06): 4 GB di memoria video, filtro anisotropico 16x,
    # niente antialiasing
    ("DirectX", "VRAM", "4096"),
    ("DirectX", "Filtering", "16"),
    ("DirectX", "Antialiasing", "off"),
    ("DirectX", "dgVoodooWatermark", "false"),            # niente scritta dgVoodoo sullo schermo
    # NON forzare la risoluzione (Resolution = max): provato il 26/11/2026, sposta l'interfaccia
    # (finestre fuori schermo, nome della mappa fuori dal pannello) e non la ingrandisce.
    ("DirectX", "Resolution", "unforced"),
    # risoluzioni proposte al gioco oltre a quelle standard (le vede anche OpenSetup)
    ("DirectXExt", "ExtraEnumeratedResolutions", "max, 2560x1440, 3440x1440, 3840x2160"),
]


def imposta(testo, sezione, chiave, valore):
    inizio = testo.index(f"[{sezione}]")
    fine = testo.find("\n[", inizio + 1)
    fine = len(testo) if fine < 0 else fine
    blocco = testo[inizio:fine]
    nuovo, n = re.subn(rf"(?m)^{chiave}(\s*)=.*$", lambda m: f"{chiave}{m.group(1)}= {valore}", blocco)
    assert n == 1, (sezione, chiave, n)
    return testo[:inizio] + nuovo + testo[fine:]


testo = (SRC / "dgVoodoo.conf").read_bytes().decode("latin-1")
for sezione, chiave, valore in IMPOSTAZIONI:
    testo = imposta(testo, sezione, chiave, valore)
(CLIENT / "dgVoodoo.conf").write_bytes(testo.encode("latin-1"))
for dll in ("DDraw.dll", "D3DImm.dll"):
    shutil.copyfile(SRC / "MS" / "x86" / dll, CLIENT / dll)
# OpenSetup: senza questo file con DirectX 7 mostra al massimo 2048x1440
shutil.copyfile(Path(__file__).resolve().parent / "opensetup.ini", CLIENT / "opensetup.ini")
print(f"dgVoodoo2 configurato in {CLIENT}")
