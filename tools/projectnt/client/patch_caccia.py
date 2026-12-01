"""Patch dell'eseguibile 2022-04-06: l'avanzamento delle quest di caccia ("Picky [ 0 / 60 ]") piu' in alto.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_caccia.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

Quando il server aggiorna una quest di caccia (pacchetto ZC_UPDATE_MISSION_HUNT, gestito a 0x7d9140), il client
compone le righe "Mostro [ n / tot ]" (0x7890e0) e le mostra con 0x795fc0 in una finestrella a una posizione FISSA
dello schermo: centrata in orizzontale e in verticale a (altezza - 480) / 2 + 100, cioe' circa 140 pixel sopra il
centro, dove di solito c'e' la testa del personaggio (che sta al centro). Non segue il personaggio.
Questa patch cambia solo quel +100 (add eax, 0x64 a 0x7960c9) in +ALTEZZA: la finestrella sale sopra la testa.
Farla seguire il personaggio richiede di spostarla a ogni fotogramma: progetto con la DLL (vedi CLAUDE.md).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import patch_aspetto  # noqa: E402

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")
INDIRIZZO = 0x7960c9
ORIGINALE = bytes.fromhex("83c064")   # add eax, 100
ALTEZZA = 0x1C                       # 28: 72 pixel piu' in alto (01/12/2026, scelta di Simone)


def applica(dati):
    """True se applicata, False se c'era gia'."""
    sez = patch_aspetto._sezioni(dati)
    testo = next(s for s in sez if s["nome"] == ".text")
    off = INDIRIZZO - testo["va"] + testo["raw"]
    if dati[off:off + 3] == bytes([0x83, 0xC0, ALTEZZA]):
        return False
    # l'originale (+100) o una versione precedente di questa patch (stessa istruzione, altro numero)
    assert dati[off:off + 2] == ORIGINALE[:2], "codice inatteso (eseguibile diverso da quello atteso?)"
    dati[off + 2] = ALTEZZA
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: avanzamento delle quest di caccia piu' in alto")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
