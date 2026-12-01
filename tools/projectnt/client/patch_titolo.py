"""Patch dell'eseguibile 2022-04-06: il titolo del personaggio su una riga sua, sopra il nome.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_titolo.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

Il nome sopra i personaggi lo compone la funzione 0x535ad0: un vettore di righe ([ebp-0x350], push_back in
0x507790, che SPOSTA la stringa e la svuota) riempito con nome, party, gilda... Il titolo (dal pacchetto del nome,
title_id -> GetTitleString -> titletable.lub) e' la stringa std::string a [edi+0x64] (lunghezza +0x74, capacita'
+0x78): il client originale lo mette davanti al nome come "[Titolo] Nome" (formato "[%s] %s" a 0x535f52).
Questa patch, nello stesso spazio (0x535f2f-0x535f96, niente codice altrove), copia il titolo in una stringa
temporanea ([ebp-0x334], come fa il codice originale poco sopra) e la aggiunge come riga a se': le righe dopo
(nome, party, gilda) scendono di una. Stili (font, colori, decorazioni): progetto futuro con la DLL.
Questo vale per lo showname type 2; per il type 1 (quello predefinito) vedi _applica_tipo1 piu' sotto.
"""
import sys
from pathlib import Path

from keystone import KS_ARCH_X86, KS_MODE_32, Ks

sys.path.insert(0, str(Path(__file__).resolve().parent))
import patch_aspetto  # noqa: E402  (stesse funzioni per le sezioni)

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")
INIZIO, FINE = 0x535f2f, 0x535f96
# originale: cmp [ebp-0x338],0x10 ; lea ecx,[ebp-0x34c] ; cmovae ... ; ... push "[%s] %s" (0xd184b8) ; call sprintf
ORIGINALE = bytes.fromhex("83bdc8fcffff108d8db4fcffff0f438db4fcffff83fa1072028b0051508d85ccfcffff68b884d10050e8e301fdff")
FIRMA_INIZIO = b"\x8d\x47\x64"  # lea eax,[edi+0x64]: la patch c'e' gia'


def applica(dati):
    """Applica le due parti (type 2 e type 1). True se ha cambiato qualcosa."""
    a = _applica_tipo2(dati)
    b = _applica_tipo1(dati)
    return a or b


# --- Showname type 1 (quello predefinito: [0x12269e4] != 0) -----------------------------------------------------
# Il ramo da 0x535be6 aggiunge una riga facoltativa ([edi+0x7c]), la riga del titolo della gilda e il nome, ed esce:
# il titolo non lo usa mai. Si aggancia l'inizio del ramo (cmp ecx,0x10 ; jb ; mov eax,[edx], 7 byte) e, se il
# titolo non e' vuoto, lo si aggiunge come prima riga; poi si rifanno le tre istruzioni e si torna a 0x535bed.
# Il codice nuovo sta nella sezione .xdiff di WARP a +0x500 (patch_palette.py la allunga a 0x800 e usa +0x400).
AGGANCIO_T1 = 0x535be6
ORIGINALE_T1 = bytes.fromhex("83f91072028b02")
RITORNO_T1 = 0x535bed
FIRMA_T1 = b"PNTTIT01"


def _applica_tipo1(dati):
    if FIRMA_T1 in dati:
        return False
    sez = patch_aspetto._sezioni(dati)
    testo = next(s for s in sez if s["nome"] == ".text")
    xdiff = sez[-1]
    assert xdiff["nome"] == ".xdiff" and xdiff["rsize"] >= 0x800, "manca la sezione .xdiff allungata (patch_palette.py)"
    off = AGGANCIO_T1 - testo["va"] + testo["raw"]
    assert dati[off:off + 7] == ORIGINALE_T1, "codice del type 1 inatteso"
    cave = xdiff["raw"] + 0x500
    va_cave = xdiff["va"] + 0x500
    ks = Ks(KS_ARCH_X86, KS_MODE_32)
    codice, _ = ks.asm(f"""
        cmp dword ptr [edi+0x74], 0
        je fine
        push edx
        push ecx
        lea eax, [edi+0x64]
        cmp dword ptr [edi+0x78], 0x10
        jb corta
        mov eax, dword ptr [eax]
    corta:
        mov dword ptr [ebp-0x324], 0
        mov dword ptr [ebp-0x320], 0xf
        mov byte ptr [ebp-0x334], 0
        push dword ptr [edi+0x74]
        push eax
        lea ecx, [ebp-0x334]
        call 0x478110
        mov byte ptr [ebp-4], 1
        lea eax, [ebp-0x334]
        push eax
        mov ecx, dword ptr [ebp-0x350]
        call 0x507790
        mov byte ptr [ebp-4], 0
        lea ecx, [ebp-0x334]
        call 0x4771c0
        pop ecx
        pop edx
    fine:
        mov eax, edx
        cmp ecx, 0x10
        jb lunga
        mov eax, dword ptr [edx]
    lunga:
        jmp {RITORNO_T1:#x}
    """, va_cave)
    blocco = bytes(codice) + FIRMA_T1
    assert cave + len(blocco) <= xdiff["raw"] + xdiff["rsize"], "spazio libero insufficiente"
    assert not any(dati[cave:cave + len(blocco)]), "lo spazio in .xdiff non e' vuoto"
    dati[cave:cave + len(blocco)] = blocco
    salto, _ = ks.asm(f"jmp {va_cave:#x}", AGGANCIO_T1)
    dati[off:off + 7] = bytes(salto) + b"\x90" * (7 - len(salto))
    return True


# --- Showname type 2 ("dettagliato") ------------------------------------------------------------------------------
def _applica_tipo2(dati):
    sez = patch_aspetto._sezioni(dati)
    testo = next(s for s in sez if s["nome"] == ".text")
    off = INIZIO - testo["va"] + testo["raw"]
    if dati[off:off + 3] == FIRMA_INIZIO:
        return False
    assert dati[off:off + len(ORIGINALE)] == ORIGINALE, "codice inatteso (eseguibile diverso da quello atteso?)"
    ks = Ks(KS_ARCH_X86, KS_MODE_32)
    codice, _ = ks.asm(f"""
        lea eax, [edi+0x64]
        cmp dword ptr [edi+0x78], 0x10
        jb corta
        mov eax, dword ptr [eax]
    corta:
        mov dword ptr [ebp-0x324], 0
        mov dword ptr [ebp-0x320], 0xf
        mov byte ptr [ebp-0x334], 0
        push dword ptr [edi+0x74]
        push eax
        lea ecx, [ebp-0x334]
        call 0x478110
        mov byte ptr [ebp-4], 5
        lea eax, [ebp-0x334]
        push eax
        mov ecx, dword ptr [ebp-0x350]
        call 0x507790
        mov byte ptr [ebp-4], 0
        lea ecx, [ebp-0x334]
        call 0x4771c0
        jmp {FINE:#x}
    """, INIZIO)
    codice = bytes(codice)
    assert len(codice) <= FINE - INIZIO, f"codice troppo lungo ({len(codice)} > {FINE - INIZIO})"
    dati[off:off + (FINE - INIZIO)] = codice + b"\xcc" * (FINE - INIZIO - len(codice))
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: titolo su una riga sopra il nome")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
