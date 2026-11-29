"""Patch dell'eseguibile 2022-04-06: la stella rossa del critico anche dietro il TOTALE del doppio colpo critico.

Uso (di solito lo chiama crea_eseguibile.py dopo WARP):
    python tools/projectnt/client/patch_doppio_critico.py [ESEGUIBILE]   (predefinito: ProjectNT.exe del client)

Come funziona (appunti completi: note_numeri_danno.md):
- Il client disegna il colpo critico con una stella (CMsgEffect di tipo 0x0F, grafica msg.spr, creata con
  0x7752b0(0x0C, ...)) e il totale del combo con cifre gialle di tipo 0x16, sopra la testa.
- 1) Marcatore: nel ramo del colpo critico (messaggio 0x94) il colore del totale passa da 0xFFFFFF00 a
  0xFFFFFF01 (a vista identico). Cosi' la funzione che disegna il totale sa che e' un totale "critico".
- 2) Nella funzione dei numeri (0x767010), dopo la pulizia dei vecchi totali e prima del ciclo delle cifre,
  se tipo = 0x16 e colore = 0xFFFFFF01 si crea una stella come fa il colpo critico e le si danno i valori delle
  cifre del totale: tipo 0x16 (stesso movimento, viene cancellata con il totale), posizione dell'attore,
  altezza -27, tempo di partenza e spostamento orizzontale SPOSTA_X (+0x78, come le cifre).
  Le cifre sono centrate sull'attore qualunque sia il loro numero, quindi lo spostamento non dipende dalle cifre.
- 3) Scala: le cifre del totale crescono da 0,5 a 3 (+0,18 x tempo). La stella cresce con la stessa regola, ma
  fino a una scala massima che dipende dal numero di cifre n: max(2, 0,6 n + 0,2) -> 3 cifre 2,0; 4 cifre 2,6;
  5 cifre 3,2. Parte da max/6 e cresce di 0,06 x max x tempo, cosi' arriva al massimo insieme alle cifre.
  La scala massima sta in +0x164 (campo usato solo dal tipo 0x0F). Il codice e' nell'aggiornamento di ogni
  fotogramma (0x89c800, ramo del tipo 0x16 a 0x89cfd0); la stella si riconosce dal segno MARCA_STELLA in +0x198.
- Il codice nuovo sta nello spazio libero in fondo alla sezione .text.
Le patch cercano i byte, non gli indirizzi: se l'eseguibile non e' quello atteso si fermano con un errore.
"""
import struct
import sys
from pathlib import Path

from keystone import KS_ARCH_X86, KS_MODE_32, Ks

CLIENT_EXE = Path("C:/ProjectNT/Client2022/ProjectNT.exe")

# Sequenze originali (eseguibile 2022-04-06_Ragexe_1648707856)
MARCATORE = bytes.fromhex("c78500ffffff00ffffff" "eb2f")        # mov [ebp-0x100],0xFFFFFF00 ; jmp short (ramo 0x94)
AGGANCIO = bytes.fromhex("8b75bcc745ec00000000" "3bf3")        # mov esi,[ebp-0x44] ; mov [ebp-0x14],0 ; cmp esi,ebx
AGGANCIO_SCALA = bytes.fromhex("f30f105750" "f30f10053c5bd100")  # movss xmm2,[edi+0x50] ; movss xmm0,[3.0]
FIRMA_CAVE = b"PNTCRIT4"
MARCA_STELLA = 0x504E5453    # scritto in +0x198 della stella (campo usato solo dal tipo 0x0F)
SPOSTA_X = 8                 # la stella si sposta a destra per stare al centro delle cifre (unita' dello sprite)

# Funzioni e dati del client (indirizzi dell'eseguibile 2022-04-06, image base 0x400000)
CREA_EFFETTO = 0x7752b0      # CGameMode-ish: crea un CMsgEffect per tipo (ret 0x10)
AGGIUNGI_LISTA = 0x761be0    # aggiunge un effetto alla lista dell'attore (actor+0x3b4)
TIME_GET_TIME = 0xcdb6b4     # puntatore a timeGetTime
TRE = 0xd15b3c               # costante 3.0 (scala massima del totale)
CENTOVENTI = 0xd311e0        # costante 120.0 (durata del totale, confrontata prima del salto finale)
FINE_AGGIORNAMENTO = 0x89d894  # jbe: se il tempo <= 120 l'effetto resta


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


def _unico(dati, seq, nome):
    i = dati.find(seq)
    assert i >= 0, f"{nome}: sequenza non trovata (eseguibile diverso da quello atteso?)"
    assert dati.find(seq, i + 1) < 0, f"{nome}: sequenza trovata piu' volte"
    return i


def codice_stella(va_cave, ritorno):
    # Variabili di 0x767010: [ebp-0x10] attore, [ebp-0x30] gestore degli effetti, [ebp+0x10] colore, [ebp+0x14] tipo
    return f"""
        cmp dword ptr [ebp+0x14], 0x16
        jne originale
        cmp dword ptr [ebp+0x10], 0xFFFFFF01
        jne originale
        pushad
        mov ebx, dword ptr [ebp-0x10]
        push 1
        push 0
        lea eax, [ebx+0x10]
        push eax
        push 0x0C
        mov ecx, dword ptr [ebp-0x30]
        call {CREA_EFFETTO:#x}
        test eax, eax
        je fine
        mov esi, eax
        push esi
        mov eax, esp
        push eax
        lea ecx, [ebx+0x3b4]
        call {AGGIUNGI_LISTA:#x}
        add esp, 4
        push 0
        push 0
        push 0
        push 0
        push 0
        push 0
        push 0
        push 0
        push 0
        push 0x32
        push ebx
        mov ecx, esi
        mov eax, dword ptr [esi]
        call dword ptr [eax+8]
        mov dword ptr [esi+0x1a8], 0x16
        mov eax, dword ptr [ebx+0x10]
        mov dword ptr [esi+0x10], eax
        mov eax, dword ptr [ebx+0x18]
        mov dword ptr [esi+0x18], eax
        movss xmm0, dword ptr [ebx+0x14]
        mov eax, 0x41D80000
        movd xmm1, eax
        subss xmm0, xmm1
        movss dword ptr [esi+0x14], xmm0
        movss dword ptr [esi+0x190], xmm0
        call dword ptr [{TIME_GET_TIME:#x}]
        mov dword ptr [esi+0x8c], eax
        mov eax, dword ptr [ebp-0x40]
        sub eax, dword ptr [ebp-0x44]
        sar eax, 2
        cmp eax, 3
        jge cifre_ok
        mov eax, 3
    cifre_ok:
        cvtsi2ss xmm0, eax
        mov eax, 0x3F19999A
        movd xmm1, eax
        mulss xmm0, xmm1
        mov eax, 0x3E4CCCCD
        movd xmm1, eax
        addss xmm0, xmm1
        movss dword ptr [esi+0x164], xmm0
        mov eax, 0x3E2AAAAB
        movd xmm1, eax
        mulss xmm0, xmm1
        movss dword ptr [esi+0x50], xmm0
        mov dword ptr [esi+0x78], {SPOSTA_X}
        mov dword ptr [esi+0x1ac], {SPOSTA_X}
        mov dword ptr [esi+0x198], {MARCA_STELLA:#x}
    fine:
        popad
    originale:
        mov esi, dword ptr [ebp-0x44]
        mov dword ptr [ebp-0x14], 0
        jmp {ritorno:#x}
    """


def codice_scala(ritorno):
    # Ramo del tipo 0x16 di 0x89c800: edi = effetto, [ebp-4] = tempo trascorso (in 1/24 di secondo)
    return f"""
        cmp dword ptr [edi+0x198], {MARCA_STELLA:#x}
        je stella
        movss xmm2, dword ptr [edi+0x50]
        movss xmm0, dword ptr [{TRE:#x}]
        jmp {ritorno:#x}
    stella:
        movss xmm2, dword ptr [edi+0x50]
        movss xmm1, dword ptr [ebp-4]
        movss xmm0, dword ptr [edi+0x164]
        comiss xmm0, xmm2
        jbe massimo
        mov eax, 0x3D75C28F
        movd xmm0, eax
        mulss xmm0, dword ptr [edi+0x164]
        mulss xmm0, xmm1
        addss xmm0, xmm2
        movss dword ptr [edi+0x50], xmm0
        jmp tempo
    massimo:
        movss dword ptr [edi+0x50], xmm0
    tempo:
        comiss xmm1, dword ptr [{CENTOVENTI:#x}]
        jmp {FINE_AGGIORNAMENTO:#x}
    """


def applica(dati):
    """Applica la patch a un eseguibile (bytearray). Restituisce True se l'ha applicata, False se c'era gia'."""
    if FIRMA_CAVE in dati:
        return False
    assert not any(f"PNTCRIT{v}".encode() in dati for v in (1, 2, 3)), "c'e' la prima versione della patch: rifai l'eseguibile con crea_eseguibile.py"
    sez = _sezioni(dati)
    testo = next(s for s in sez if s["nome"] == ".text")
    ks = Ks(KS_ARCH_X86, KS_MODE_32)

    # 1) marcatore nel ramo del colpo critico
    i = _unico(dati, MARCATORE, "colore del totale critico")
    dati[i + 6] = 0x01

    # 2) codice nuovo nello spazio libero della sezione .text
    libero = testo["raw"] + testo["vsize"]
    fine_raw = testo["raw"] + testo["rsize"]
    aggancio = _unico(dati, AGGANCIO, "aggancio nella funzione dei numeri")
    va_aggancio = _off2va(sez, aggancio)
    cave = (libero + 15) & ~15
    va_cave = _off2va(sez, cave)
    codice, _ = ks.asm(codice_stella(va_cave, va_aggancio + 10), va_cave)
    codice = bytes(codice) + b"\xcc" * (-len(codice) % 16)
    aggancio2 = _unico(dati, AGGANCIO_SCALA, "aggancio della scala del totale")
    va_aggancio2 = _off2va(sez, aggancio2)
    va_cave2 = va_cave + len(codice)
    codice2, _ = ks.asm(codice_scala(va_aggancio2 + 13), va_cave2)
    blocco = codice + bytes(codice2) + FIRMA_CAVE
    assert cave + len(blocco) <= fine_raw, "spazio libero insufficiente"
    assert not any(dati[cave:cave + len(blocco)]), "lo spazio libero non e' vuoto"
    dati[cave:cave + len(blocco)] = blocco
    nuova_vsize = cave + len(blocco) - testo["raw"]
    struct.pack_into("<I", dati, testo["h"] + 8, nuova_vsize)  # la sezione .text ora comprende il codice nuovo

    # 3) salto dall'aggancio al codice nuovo (10 byte: jmp + 5 nop)
    salto, _ = ks.asm(f"jmp {va_cave:#x}", va_aggancio)
    dati[aggancio:aggancio + 10] = bytes(salto) + b"\x90" * (10 - len(salto))
    salto2, _ = ks.asm(f"jmp {va_cave2:#x}", va_aggancio2)
    dati[aggancio2:aggancio2 + 13] = bytes(salto2) + b"\x90" * (13 - len(salto2))
    return True


def main():
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else CLIENT_EXE
    dati = bytearray(exe.read_bytes())
    if applica(dati):
        exe.write_bytes(bytes(dati))
        print(f"{exe.name}: stella del critico sul totale del doppio colpo applicata")
    else:
        print(f"{exe.name}: patch gia' presente")


if __name__ == "__main__":
    main()
