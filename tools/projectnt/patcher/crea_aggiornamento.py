"""Crea una patch per il patcher (rpatchur) con i soli file del client cambiati.

Uso, dalla cartella principale del repository:
    python tools/projectnt/patcher/crea_aggiornamento.py --base
        Prima volta: registra lo stato del client che gli amici ricevono nel pacchetto completo.
    python tools/projectnt/patcher/crea_aggiornamento.py "descrizione breve"
        Dopo una modifica: confronta il client con l'ultimo stato pubblicato e crea la patch.

Ogni volta aggiorna anche la pagina del patcher (index.html) sul server delle patch.
Prima di lanciarlo: rigenerare i file del client (crea_patch_client.py) in CLIENT.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# Cartelle modificabili con le variabili PNT_CLIENT e PNT_SERVER (servono per le prove)
CLIENT = Path(os.environ.get("PNT_CLIENT", "C:/ProjectNT/Client2022"))  # client di riferimento
SERVER = Path(os.environ.get("PNT_SERVER", "C:/ProjectNT/PatchServer"))  # cartella servita in rete
# mkpatch di rpatchur, rinominato: con "patch" nel nome Windows chiede i permessi di amministratore
MKPATCH = Path("C:/ProjectNT/Patcher/crea_thor.exe")
SFONDO = Path("C:/ProjectNT/risorse/login_originale.jpg")  # foto del gruppo, fuori da Git
QUI = Path(__file__).resolve().parent
STATO = SERVER / "stato_client.json"

# File del client che possono cambiare (data.grf e rdata.grf sono di Gravity e non cambiano)
SEGUITI = ["projectnt.grf", "stylist.grf", "mappe.grf", "traduzione.grf", "DATA.INI", "ProjectNT.exe", "opensetup.exe",
           "tipoftheday.txt", "SystemEN", "System/Font",
           "DDraw.dll", "D3DImm.dll", "dgVoodoo.conf",  # dgVoodoo2 (configura_dgvoodoo.py)
           "opensetup.ini",
           "cps.dll", "cpsx.dll", "dinput.ini",  # ROExt (installa_roext.py)
           "projectnt.dll", "projectnt.ini",  # estensione del client (dal 05/12/2026 la carica ProjectNT.exe)
           "projectnt_luci.txt"]  # luci delle mappe (luci_mappe.py)


def impronte():
    out = {}
    for voce in SEGUITI:
        p = CLIENT / voce
        file = [p] if p.is_file() else sorted(x for x in p.rglob("*") if x.is_file())
        for f in file:
            out[str(f.relative_to(CLIENT)).replace("/", "\\")] = hashlib.sha256(f.read_bytes()).hexdigest()
    return out


def pubblica_pagina():
    (SERVER / "data").mkdir(parents=True, exist_ok=True)
    shutil.copyfile(QUI / "index.html", SERVER / "index.html")
    if SFONDO.exists():
        shutil.copyfile(SFONDO, SERVER / "sfondo.jpg")
    (SERVER / "plist.txt").touch()


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    pubblica_pagina()
    ora = impronte()
    if sys.argv[1] == "--base":
        STATO.write_text(json.dumps(ora, indent=1), encoding="utf-8")
        print(f"Stato di partenza registrato: {len(ora)} file. Pagina del patcher pubblicata.")
        return
    if not STATO.exists():
        sys.exit("Manca lo stato di partenza: lancia prima con --base")
    prima = json.loads(STATO.read_text(encoding="utf-8"))
    cambiati = sorted(k for k in ora if prima.get(k) != ora[k])
    tolti = sorted(k for k in prima if k not in ora)
    if not cambiati and not tolti:
        print("Nessun file cambiato: niente patch. Pagina del patcher aggiornata.")
        return

    righe = [r for r in (SERVER / "plist.txt").read_text(encoding="utf-8").splitlines() if r.strip()]
    numero = max([int(r.split()[0]) for r in righe] or [0]) + 1
    descr = re.sub(r"[^a-z0-9]+", "_", sys.argv[1].lower()).strip("_")[:40] or "aggiornamento"
    nome = f"{numero:04d}_{descr}.thor"

    definizione = ["use_grf_merging: false", "include_checksums: true", "entries:"]
    for k in cambiati:
        definizione.append(f"  - relative_path: '{k}'")
    for k in tolti:
        definizione += [f"  - relative_path: '{k}'", "    is_removed: true"]
    with tempfile.TemporaryDirectory() as tmp:
        yml = Path(tmp) / "patch.yml"
        yml.write_text("\n".join(definizione) + "\n", encoding="utf-8")
        subprocess.run([str(MKPATCH), str(yml), "-p", str(CLIENT), "-o", str(SERVER / "data" / nome)],
                       check=True)

    righe.append(f"{numero} {nome}")
    (SERVER / "plist.txt").write_text("\n".join(righe) + "\n", encoding="utf-8")
    STATO.write_text(json.dumps(ora, indent=1), encoding="utf-8")
    print(f"Creata la patch {nome}: {len(cambiati)} file cambiati, {len(tolti)} tolti.")
    for k in cambiati:
        print("  +", k)
    for k in tolti:
        print("  -", k)


if __name__ == "__main__":
    main()
