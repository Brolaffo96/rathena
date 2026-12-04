"""Spazio libero nella sezione .xdiff di WARP per le nostre patch (patch_palette, patch_continuo, patch_import).

Di solito WARP usa solo l'inizio di .xdiff (meno di 0x400 byte) e le nostre patch mettono il codice a +0x400, +0x600
e +0x700. Con la patch CustomDLL (crea_eseguibile.py --dll, estensione projectnt.dll) WARP mette in .xdiff anche la
nuova tabella degli import e altro codice suo, fino a circa +0x6c0 (provato il 04/12/2026): allora tutte e tre le
patch si spostano avanti di 0x400 (+0x800, +0xa00, +0xb00). Il segnale di patch_import a +0xf00 resta dov'e'.
Le patch controllano comunque che lo spazio sia vuoto prima di scriverci.
"""
import struct

SPOSTAMENTO_CUSTOMDLL = 0x400


def _xdiff_e_import(dati):
    pe = struct.unpack_from("<I", dati, 0x3c)[0]
    n = struct.unpack_from("<H", dati, pe + 6)[0]
    opt = struct.unpack_from("<H", dati, pe + 20)[0]
    h = pe + 24 + opt + 40 * (n - 1)
    nome = dati[h:h + 8].rstrip(b"\0")
    vsize, va = struct.unpack_from("<II", dati, h + 8)
    rva_imp = struct.unpack_from("<I", dati, pe + 24 + 96 + 8)[0]
    return nome == b".xdiff" and va <= rva_imp < va + vsize


def spostamento(dati):
    """Byte di cui spostare in avanti le cave delle nostre patch in .xdiff (0 senza CustomDLL)."""
    return SPOSTAMENTO_CUSTOMDLL if _xdiff_e_import(dati) else 0
