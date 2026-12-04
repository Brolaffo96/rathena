"""Patch dell'eseguibile 2022-04-06: "tasto tenuto premuto = la skill si rilancia" anche per altre skill.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_continuo.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

Il client 2022 ha l'"uso continuo" delle skill: tenendo premuto il tasto della barra, manda al server
CZ_USE_SKILL_START (0x0b10) e, al rilascio, CZ_USE_SKILL_END (0x0b11); il server rilancia la skill finche' il
tasto resta giu' (rAthena: skill_keep_using, clif_parse_StartUseSkillToId). Ma il client lo fa solo per
Rolling Cutter (GC_ROLLINGCUTTER, id 2036 = 0x7f4), scritto fisso in 7 punti:
  0x7905fe  uso della skill: se e' 0x7f4 manda START invece del normale CZ_USE_SKILL (0x438)
  0x790676  il pacchetto START ha l'id 0x7f4 scritto fisso (qui diventa l'id vero della skill)
  0x5d1771, 0x77df93, 0x781b0c, 0x781b6b  tasti della barra delle skill
  0x788f33, 0x5b9bc3  fine dell'uso continuo
Questa patch aggiunge le skill di CONTINUE (oltre a Rolling Cutter) a tutti quei controlli: il codice nuovo sta
nella sezione .xdiff di WARP a +0x600 (patch_palette.py la allunga a 0x800). Le skill vanno accettate anche dal
server: CONTINUE_SKILLS in src/custom/projectnt_skills.hpp (clif_parse_StartUseSkillToId).
"""
import struct
import sys
from pathlib import Path

from keystone import KS_ARCH_X86, KS_MODE_32, Ks

sys.path.insert(0, str(Path(__file__).resolve().parent))
import patch_aspetto  # noqa: E402  (stesse funzioni per le sezioni)
import xdiff_spazio  # noqa: E402  (spostamento delle cave con CustomDLL)

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")
ROLLING_CUTTER = 0x7f4
# Skill con l'uso continuo in piu' (01/12/2026: Call Spirits, scelta del gruppo). Massimo 4 (spazio in .xdiff).
CONTINUE = [261]  # MO_CALLSPIRITS
FIRMA = b"PNTCON01"
CAVE = 0x600

# Punti "cmp dword ptr [X], 0x7f4 ; jne SALTO" (9 byte): operando, indirizzo di arrivo se NON e' continua
CONFRONTI = [
    (0x5d1771, "dword ptr [eax + 1]", 0x5d1798),
    (0x77df93, "dword ptr [eax + 1]", 0x77dfba),
    (0x781b0c, "dword ptr [ecx + 1]", 0x781b33),
    (0x781b6b, "dword ptr [ecx + 1]", 0x781b92),
    (0x788f33, "dword ptr [ebp + 8]", 0x788f4c),
]
USO, USO_NO, USO_SI = 0x7905fe, 0x790605, 0x790654        # cmp eax,0x7f4 ; je USO_SI
PACCHETTO = 0x790676                                      # mov dword [ebp-0xd50c], 0x07f40b10
FINE, FINE_SI, FINE_NO = 0x5b9bc3, 0x5b9bd5, 0x5b9bdf     # cmp [ebp+8] / [ebp+0xc] con 0x7f4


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
    ks = Ks(KS_ARCH_X86, KS_MODE_32)
    ids = [ROLLING_CUTTER] + CONTINUE

    # controlli originali, per essere sicuri che l'eseguibile sia quello giusto
    for va, op, _ in CONFRONTI:
        o = _off(testo, va)
        assert dati[o + 3:o + 7] == struct.pack("<I", ROLLING_CUTTER) and dati[o + 7] == 0x75, hex(va)
    o = _off(testo, USO)
    assert dati[o:o + 7] == bytes.fromhex("3df407000074") + bytes([USO_SI - USO - 7]), "uso della skill inatteso"
    o = _off(testo, PACCHETTO)
    assert dati[o:o + 10] == bytes.fromhex("c785f42affff100bf407"), "pacchetto START inatteso"
    o = _off(testo, FINE)
    assert dati[o:o + 7] == bytes.fromhex("817d08f4070000"), "fine dell'uso continuo inattesa"

    codice = bytearray()
    va_cave = xdiff["va"] + CAVE + sp
    ganci = []  # (indirizzo, lunghezza da coprire, inizio del codice nella cave)

    def aggiungi(asm):
        inizio = va_cave + len(codice)
        enc, _ = ks.asm(asm, inizio)
        codice.extend(enc)
        return inizio

    # tasti della barra e fine dell'uso continuo: se l'id e' uno dei nostri prosegue, altrimenti salta
    for va, op, salto in CONFRONTI:
        asm = "".join(f"cmp {op}, {i}; je {va + 9};" for i in ids) + f"jmp {salto};"
        ganci.append((va, 9, aggiungi(asm)))
    # uso della skill: per le nostre scrive l'id vero nel pacchetto START ([ebp-0xd50a]) e va a mandarlo
    asm = ("".join(f"cmp eax, {i}; je pnt_continua;" for i in ids) + f"jmp {USO_NO};"
           f"pnt_continua: mov word ptr [ebp - 0xd50a], ax; jmp {USO_SI};")
    ganci.append((USO, 7, aggiungi(asm)))
    # fine dell'uso continuo con due id (ebp+8, ebp+0xc)
    asm = ("".join(f"cmp dword ptr [ebp + 8], {i}; je {FINE_SI};" for i in ids)
           + "".join(f"cmp dword ptr [ebp + 0xc], {i}; je {FINE_SI};" for i in ids) + f"jmp {FINE_NO};")
    ganci.append((FINE, 7, aggiungi(asm)))

    blocco = bytes(codice) + FIRMA
    cave = xdiff["raw"] + CAVE + sp
    assert cave + len(blocco) <= xdiff["raw"] + xdiff["rsize"], "spazio libero insufficiente"
    assert not any(dati[cave:cave + len(blocco)]), "lo spazio in .xdiff non e' vuoto"
    dati[cave:cave + len(blocco)] = blocco

    for va, lung, dest in ganci:
        enc, _ = ks.asm(f"jmp {dest}", va)
        assert len(enc) == 5
        o = _off(testo, va)
        dati[o:o + lung] = bytes(enc) + b"\x90" * (lung - 5)
    # pacchetto START: solo l'intestazione 0x0b10 (l'id lo scrive la cave)
    o = _off(testo, PACCHETTO)
    dati[o:o + 10] = bytes.fromhex("66c785f42affff100b90")
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: uso continuo (tasto tenuto premuto) anche per {CONTINUE}")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
