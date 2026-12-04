"""Patch dell'eseguibile 2022-04-06: un colore (palette) che non esiste non fa piu' chiudere il gioco.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_palette.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

CPaletteRes::Load (0xa055f0) apre il file della palette (CFile 0x4f9010 su [ebp-0x6c]); se non c'e' mostra
"CPaletteRes :: Cannot find File" e restituisce false, e chi l'ha chiesta va in crash. Succede quando un personaggio
ha un colore di vestiti o capelli che la sua classe (o acconciatura) non ha: per esempio un colore del pacchetto
533/251, che c'e' solo per le prime e seconde classi, su un Lord Knight.
Con questa patch, se il file "..._N.pal" non c'e' si prova "..._0.pal" (il colore normale): se c'e', si carica
quello senza errore. stylist_palette.py crea i "_0.pal" che mancano. Le patch cercano i byte, non gli indirizzi.
Lo spazio libero in fondo a .text e' finito (patch_doppio_critico, patch_aspetto): il codice va nella sezione
.xdiff di WARP (l'ultima del file, 0x1000 in memoria ma solo 0x400 nel file), allungata nel file a 0x800.
"""
import struct
import sys
from pathlib import Path

from keystone import KS_ARCH_X86, KS_MODE_32, Ks

sys.path.insert(0, str(Path(__file__).resolve().parent))
import xdiff_spazio  # noqa: E402  (spostamento delle cave con CustomDLL)

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")

# test al,al ; jne <caricato> ; mov ecx,esi ; mov [ebp-0x30],0 ; mov [ebp-0x2c],0   (file non trovato)
AGGANCIO = bytes.fromhex("84c0" "0f85cd000000" "8bce" "c745d000000000" "c745d400000000")
SALTO_DA = 8                  # il salto parte da "mov ecx,esi"
APRI_FILE = 0x4f9010          # CFile::Open(nome, 0, 1, 0), ret 0x10
FIRMA = b"PNTPAL01"


def _sezioni(dati):
    pe_off = struct.unpack_from("<I", dati, 0x3c)[0]
    n = struct.unpack_from("<H", dati, pe_off + 6)[0]
    opt = struct.unpack_from("<H", dati, pe_off + 20)[0]
    base = struct.unpack_from("<I", dati, pe_off + 24 + 28)[0]
    tab = pe_off + 24 + opt
    out = []
    for i in range(n):
        h = tab + 40 * i
        nome = dati[h:h + 8].rstrip(b"\0").decode()
        vsize, va, rsize, raw = struct.unpack_from("<IIII", dati, h + 8)
        out.append({"nome": nome, "h": h, "vsize": vsize, "va": base + va, "rsize": rsize, "raw": raw})
    return out


def _off2va(sezioni, off):
    for s in sezioni:
        if s["raw"] <= off < s["raw"] + s["rsize"]:
            return s["va"] + off - s["raw"]
    raise ValueError(off)


def applica(dati):
    """Applica la patch (bytearray). True se applicata, False se c'era gia'."""
    if FIRMA in dati:
        return False
    sez = _sezioni(dati)
    xdiff = sez[-1]
    assert xdiff["nome"] == ".xdiff" and xdiff["vsize"] >= 0x800, "manca la sezione .xdiff di WARP"
    sp = xdiff_spazio.spostamento(dati)   # 0, oppure di piu' con la patch CustomDLL (projectnt.dll)
    fine_raw = 0x800 + sp
    assert xdiff["vsize"] >= fine_raw, "sezione .xdiff troppo piccola"
    if xdiff["rsize"] < fine_raw:
        assert len(dati) == xdiff["raw"] + xdiff["rsize"], "dati dopo l'ultima sezione"
        dati.extend(bytes(fine_raw - xdiff["rsize"]))
        struct.pack_into("<I", dati, xdiff["h"] + 16, fine_raw)
        sez = _sezioni(dati)
        xdiff = sez[-1]
    ks = Ks(KS_ARCH_X86, KS_MODE_32)
    i = dati.find(AGGANCIO)
    assert i >= 0 and dati.find(AGGANCIO, i + 1) < 0, "aggancio non trovato (eseguibile diverso da quello atteso?)"
    va = _off2va(sez, i)
    caricato = va + 2 + 6 + struct.unpack_from("<i", dati, i + 4)[0]   # destinazione del jne
    va_hook = va + SALTO_DA
    ritorno = va_hook + 9                                             # dopo mov ecx,esi ; mov [ebp-0x30],0
    cave = xdiff["raw"] + 0x400 + sp
    va_cave = _off2va(sez, cave)
    codice, _ = ks.asm(f"""
        pushad
        sub esp, 0x200
        mov edi, esp
        mov ecx, esi
    copia:
        mov al, byte ptr [ecx]
        mov byte ptr [edi], al
        inc ecx
        inc edi
        test al, al
        jnz copia
        lea ecx, [edi - 1]
    cerca:
        dec ecx
        cmp ecx, esp
        jb niente
        cmp byte ptr [ecx], 0x5f
        jne cerca
        cmp byte ptr [ecx + 1], 0x30
        jne scrivi
        cmp byte ptr [ecx + 2], 0x2e
        je niente
    scrivi:
        mov dword ptr [ecx + 1], 0x61702e30
        mov word ptr [ecx + 5], 0x006c
        mov eax, esp
        push 0
        push 1
        push 0
        push eax
        lea ecx, [ebp - 0x6c]
        call {APRI_FILE:#x}
        test al, al
        jz niente
        add esp, 0x200
        popad
        jmp {caricato:#x}
    niente:
        add esp, 0x200
        popad
        mov ecx, esi
        mov dword ptr [ebp - 0x30], 0
        jmp {ritorno:#x}
    """, va_cave)
    blocco = bytes(codice) + FIRMA
    assert cave + len(blocco) <= xdiff["raw"] + xdiff["rsize"], "spazio libero insufficiente"
    assert not any(dati[cave:cave + len(blocco)]), "lo spazio libero non e' vuoto"
    dati[cave:cave + len(blocco)] = blocco
    salto, _ = ks.asm(f"jmp {va_cave:#x}", va_hook)
    dati[i + SALTO_DA:i + SALTO_DA + 9] = bytes(salto) + b"\x90" * (9 - len(salto))
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: colore mancante = colore normale")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
