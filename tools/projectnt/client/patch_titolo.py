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
    """Applica la patch (bytearray). True se applicata, False se c'era gia'."""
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
