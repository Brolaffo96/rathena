"""Patch dell'eseguibile 2022-04-06: "Import" automatico nella finestra del Vending quando si modifica il negozio.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_import.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

Mercato (src/custom/projectnt_mercato.cpp): con "Edit the shop" gli oggetti tornano nel carrello e si apre la
finestra del Vending. Il server manda ZC_OPENSTORE (0x012d) con il numero di oggetti + 100: questa patch lo
riconosce, toglie il 100 e, aperta la finestra, fa quello che fa il pulsante Import.

Cosa fa il client (appunti):
  0x7a6a1e  gestione di 0x012d: num = word [0x1121a12], portato fra 3 e 13 e scritto in [0x1134b44]
  0x7a6a62  finestra 0x29 (Vending) presa/creata con 0x6349a0, poi 0x602e30 (ecx = finestra) la prepara
  0x61f1a3  pulsante Import (comando 0x228 della finestra, edi = finestra): spegne il pulsante ([edi+0x148]),
            poi 0x8ee710 su 0x113b680 = richiesta /MerchantStore/load (account, personaggio, nome del server,
            tipo [edi+0x110]); quando arriva la risposta 0x8ee356 riempie la finestra (0x5ff3d0)
Il codice nuovo sta nella sezione .xdiff di WARP a +0x700; il segnale "da importare" in memoria a +0xf00 (la
sezione e' lunga 0x1000 in memoria, scrivibile e a zero oltre i dati del file).
"""
import struct
import sys
from pathlib import Path

from keystone import KS_ARCH_X86, KS_MODE_32, Ks

sys.path.insert(0, str(Path(__file__).resolve().parent))
import patch_aspetto  # noqa: E402  (stesse funzioni per le sezioni)
import xdiff_spazio  # noqa: E402  (spostamento delle cave con CustomDLL)

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")
FIRMA = b"PNTIMP01"
CAVE = 0x700
SEGNALE = 0xF00
# Il server aggiunge questo al numero di oggetti per chiedere l'Import (projectnt_mercato.cpp, apri_finestra_vending)
IMPORT_AUTO = 100

NUM, NUM_DOPO = 0x7a6a1e, 0x7a6a25      # movsx eax, word ptr [0x1121a12]
PREPARA = 0x7a6a78                      # call 0x602e30 (ecx = finestra del Vending)
FUNZ_PREPARA = 0x602e30
STRINGA = 0x476fa0                      # std::string(const char*), thiscall, ret 4
CARICA = 0x8ee710                       # richiesta /MerchantStore/load, thiscall, ret 0x24
NEGOZI = 0x113b680                      # oggetto dei negozi salvati


def _off(testo, va):
    return va - testo["va"] + testo["raw"]


def applica(dati):
    """True se applicata, False se c'era gia'."""
    if FIRMA in dati:
        return False
    sez = patch_aspetto._sezioni(dati)
    testo = next(s for s in sez if s["nome"] == ".text")
    xdiff = sez[-1]
    sp = xdiff_spazio.spostamento(dati)   # 0, oppure di piu' con la patch CustomDLL (projectnt.dll)
    assert xdiff["nome"] == ".xdiff" and xdiff["rsize"] >= 0x800 + sp, "manca la sezione .xdiff allungata (patch_palette.py)"
    assert xdiff["vsize"] > SEGNALE

    o = _off(testo, NUM)
    assert dati[o:o + 7] == bytes.fromhex("0fbf05121a1201"), "gestione di 0x012d inattesa"
    o = _off(testo, PREPARA)
    rel = struct.unpack_from("<i", dati, o + 1)[0]
    assert dati[o] == 0xE8 and PREPARA + 5 + rel == FUNZ_PREPARA, "apertura della finestra del Vending inattesa"

    ks = Ks(KS_ARCH_X86, KS_MODE_32)
    va_cave = xdiff["va"] + CAVE + sp
    segnale = xdiff["va"] + SEGNALE
    asm = (
        # 1) numero di oggetti: se >= 100 e' un Edit del negozio
        f"pnt_num: movsx eax, word ptr [0x1121a12];"
        f"mov byte ptr [{segnale}], 0;"
        f"cmp eax, {IMPORT_AUTO}; jl pnt_num_fine;"
        f"sub eax, {IMPORT_AUTO}; mov byte ptr [{segnale}], 1;"
        f"pnt_num_fine: jmp {NUM_DOPO};"
        # 2) finestra preparata: se c'e' il segnale, come il pulsante Import
        f"pnt_prepara: push edi; mov edi, ecx;"
        f"call {FUNZ_PREPARA};"
        f"cmp byte ptr [{segnale}], 0; je pnt_prepara_fine;"
        f"mov byte ptr [{segnale}], 0;"
        f"mov ecx, dword ptr [edi + 0x148]; mov eax, dword ptr [ecx];"
        f"mov byte ptr [ecx + 0xac], 1; call dword ptr [eax + 0x8c];"
        f"push dword ptr [edi + 0x110];"
        f"mov eax, 0x1134350; cmp dword ptr [0x1134364], 0x10; cmovae eax, dword ptr [0x1134350];"
        f"sub esp, 0x18; mov ecx, esp; push eax; call {STRINGA};"
        f"push dword ptr [0x1135210]; push dword ptr [0x113520c];"
        f"mov ecx, {NEGOZI}; call {CARICA};"
        f"pnt_prepara_fine: pop edi; ret;"
    )
    enc, _ = ks.asm(asm, va_cave)
    codice = bytes(enc)
    # indirizzo di pnt_prepara: si ricava assemblando solo la prima parte
    prima, _ = ks.asm(asm.split("pnt_prepara:")[0], va_cave)
    va_prepara = va_cave + len(prima)

    blocco = codice + FIRMA
    cave = xdiff["raw"] + CAVE + sp
    assert CAVE + sp + len(blocco) <= SEGNALE, "il codice arriva sul segnale"
    assert cave + len(blocco) <= xdiff["raw"] + xdiff["rsize"], "spazio libero insufficiente"
    assert not any(dati[cave:cave + len(blocco)]), "lo spazio in .xdiff non e' vuoto"
    dati[cave:cave + len(blocco)] = blocco

    enc, _ = ks.asm(f"jmp {va_cave}", NUM)
    o = _off(testo, NUM)
    dati[o:o + 7] = bytes(enc) + b"\x90" * (7 - len(enc))
    enc, _ = ks.asm(f"call {va_prepara}", PREPARA)
    assert len(enc) == 5
    o = _off(testo, PREPARA)
    dati[o:o + 5] = bytes(enc)
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: Import automatico nella modifica del negozio")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
