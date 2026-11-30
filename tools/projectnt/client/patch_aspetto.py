"""Patch dell'eseguibile 2022-04-06: l'aspetto di terza/quarta classe dello Stylist cambia solo lo sprite.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_aspetto.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

Il pacchetto ZC_SPRITE_CHANGE2 (0x1D7: AID, tipo, val, val2) con tipo 0 (LOOK_BASE) per il PROPRIO personaggio, nella
funzione 0x7d6230, fa due cose: (1) aggiorna la classe della sessione (0x899b50 su 0x1133c50: da li' vengono le schede
delle skill) e (2) cambia lo sprite. Il server (src/custom/projectnt_aspetto.hpp) manda l'aspetto con
val2 = 0x00504E54: con questa patch, se val2 ha quel segno, il punto (1) si salta (salto da 0x7d626a a 0x7d6381).
Gli altri tipi e i pacchetti senza segno restano come prima. Le patch cercano i byte, non gli indirizzi.
"""
import struct
import sys
from pathlib import Path

from keystone import KS_ARCH_X86, KS_MODE_32, Ks

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")

# cmp dword ptr [0x1134aec],2 ; jge ... ; mov ecx,[ebx+7] ; mov eax,[ebx+0xb]  (inizio del caso 0 per se stessi)
AGGANCIO = bytes.fromhex("833dec4a130102" "7d54" "8b4b07" "8b430b")
MARCA = 0x00504E54
FINE_CASI = 0x7d6381          # dopo lo switch della sessione: si passa allo sprite
FIRMA = b"PNTLOOK1"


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
    testo = next(s for s in sez if s["nome"] == ".text")
    ks = Ks(KS_ARCH_X86, KS_MODE_32)
    i = dati.find(AGGANCIO)
    assert i >= 0 and dati.find(AGGANCIO, i + 1) < 0, "aggancio non trovato (eseguibile diverso da quello atteso?)"
    va_aggancio = _off2va(sez, i)
    cave = (testo["raw"] + testo["vsize"] + 15) & ~15
    va_cave = _off2va(sez, cave)
    codice, _ = ks.asm(f"""
        cmp dword ptr [ebx+0xb], {MARCA:#x}
        je {FINE_CASI:#x}
        cmp dword ptr [0x1134aec], 2
        jmp {va_aggancio + 7:#x}
    """, va_cave)
    blocco = bytes(codice) + FIRMA
    assert cave + len(blocco) <= testo["raw"] + testo["rsize"], "spazio libero insufficiente"
    assert not any(dati[cave:cave + len(blocco)]), "lo spazio libero non e' vuoto"
    dati[cave:cave + len(blocco)] = blocco
    struct.pack_into("<I", dati, testo["h"] + 8, cave + len(blocco) - testo["raw"])
    salto, _ = ks.asm(f"jmp {va_cave:#x}", va_aggancio)
    dati[i:i + 7] = bytes(salto) + b"\x90" * (7 - len(salto))
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: aspetto dello Stylist solo come sprite")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
