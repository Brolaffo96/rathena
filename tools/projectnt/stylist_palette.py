"""Colori nuovi per l'NPC Stylist: palette dei capelli e dei vestiti create dai colori ufficiali.

I dati kRO hanno 9 colori dei capelli (0-8) e 4-5 colori dei vestiti per classe (0-3 o 0-4). Qui se ne creano
altri, uguali per tutte le classi:
- si confrontano i colori ufficiali di una classe (o di un'acconciatura): gli indici della palette che cambiano
  sono quelli che si possono tingere (stoffa, ciocche); pelle e contorni restano uguali;
- un colore nuovo prende la palette 0 e ricolora solo quegli indici, tenendo la luminosita' (le ombre) e
  cambiando la tinta. Le tinte sono in COLORI.

Numeri: capelli dal 9 in poi (CAPELLI_PRIMO), vestiti dall'8 in poi (VESTITI_PRIMO: le quarte classi hanno colori
ufficiali fino al 7); alle classi con meno colori ufficiali i numeri mancanti fino al 7 si danno con EXTRA.
Se manca la palette 0 (alcune acconciature) la base e' la palette dentro lo sprite (.spr, ultimi 1024 byte).
I nomi nel GRF hanno maiuscole e minuscole miste: si raggruppano senza distinguerle. Il server deve avere max_hair_color e max_cloth_color
uguali all'ultimo numero (MAX_CAPELLI, MAX_VESTITI: conf/import/battle_conf.txt).
Usato da crea_patch_client.py (file in projectnt.grf). Si puo' provare da solo:
    python tools/projectnt/stylist_palette.py C:/ProjectNT/Client2022/data.grf
"""
import colorsys
import re
import struct
import sys
import zlib

# (nome, tinta in gradi o None, saturazione, luminosita': "s"/"l" = moltiplicatore o valore fisso)
COLORI = [
    ("red", 0, 0.75, 1.0),
    ("orange", 25, 0.8, 1.0),
    ("gold", 45, 0.85, 1.1),
    ("yellow", 58, 0.8, 1.2),
    ("lime", 85, 0.7, 1.05),
    ("green", 120, 0.6, 0.95),
    ("emerald", 150, 0.65, 0.95),
    ("teal", 175, 0.6, 0.95),
    ("cyan", 190, 0.7, 1.1),
    ("sky blue", 205, 0.7, 1.15),
    ("blue", 225, 0.75, 0.95),
    ("navy", 230, 0.6, 0.6),
    ("indigo", 255, 0.6, 0.85),
    ("violet", 275, 0.6, 0.95),
    ("purple", 295, 0.65, 0.85),
    ("magenta", 315, 0.7, 1.0),
    ("pink", 335, 0.6, 1.25),
    ("crimson", 350, 0.75, 0.75),
    ("brown", 25, 0.45, 0.7),
    ("black", 220, 0.08, 0.35),
    ("white", 0, 0.0, 1.6),
    ("silver", 210, 0.08, 1.15),
    ("pastel blue", 210, 0.45, 1.45),
    ("pastel green", 130, 0.4, 1.4),
    ("lavender", 270, 0.4, 1.4),
]
EXTRA = [  # per i numeri 1-7 che una classe non ha
    ("dark gray", 0, 0.0, 0.6),
    ("dark red", 355, 0.55, 0.6),
    ("dark green", 140, 0.45, 0.55),
    ("beige", 35, 0.35, 1.3),
    ("steel blue", 210, 0.35, 0.85),
    ("plum", 300, 0.35, 0.75),
    ("olive", 65, 0.45, 0.75),
]
CAPELLI_PRIMO = 9
VESTITI_PRIMO = 8
MAX_CAPELLI = CAPELLI_PRIMO + len(COLORI) - 1
MAX_VESTITI = VESTITI_PRIMO + len(COLORI) - 1

RE_CAPELLI = re.compile(r"^data\\palette\\머리\\머리(\d+)_(남|여)_(\d+)\.pal$", re.I)
RE_VESTITI = re.compile(r"^data\\palette\\몸\\([^\\]+)_(남|여)_(\d+)\.pal$", re.I)


class Grf:
    """GRF 0x200 non cifrato: legge l'indice una volta sola."""

    def __init__(self, percorso):
        self.percorso = percorso
        with open(percorso, "rb") as f:
            testata = f.read(46)
            assert testata[:15] == b"Master of Magic", percorso
            inizio, _, _, versione = struct.unpack("<IIII", testata[30:46])
            assert versione == 0x200, hex(versione)
            f.seek(inizio + 46)
            lung_z, _ = struct.unpack("<II", f.read(8))
            tabella = zlib.decompress(f.read(lung_z))
        self.voci = {}
        i = 0
        while i < len(tabella):
            j = tabella.index(b"\0", i)
            nome = tabella[i:j].decode("cp949", "replace")
            lung, _, reale, flag, pos = struct.unpack("<IIIBI", tabella[j + 1:j + 18])
            self.voci[nome] = (lung, reale, flag, pos)
            i = j + 18
        self.f = open(percorso, "rb")

    def leggi(self, nome):
        lung, reale, flag, pos = self.voci[nome]
        assert flag == 1, f"{nome}: file cifrato"
        self.f.seek(pos + 46)
        dati = zlib.decompress(self.f.read(lung))
        assert len(dati) == reale
        return dati


def _colori(pal):
    return [tuple(pal[k * 4:k * 4 + 4]) for k in range(256)]


def _tingibili(palette):
    """Indici che cambiano tra i colori ufficiali (lo 0 e' il trasparente)."""
    cols = [_colori(p) for p in palette]
    return [k for k in range(1, 256) if len({c[k][:3] for c in cols}) > 1]


def _ricolora(base, indici, colore, ruota=False):
    """ruota=False (capelli): tutti gli indici prendono la stessa tinta.
    ruota=True (vestiti): tutte le tinte girano della stessa quantita', cosi' finiture e cinture restano
    diverse dalla stoffa; per i colori quasi grigi (bianco, nero, argento) si toglie il colore a tutto."""
    _, tinta, sat, lum = colore
    hls = {}
    for k in indici:
        r, g, b = base[k * 4:k * 4 + 3]
        hls[k] = colorsys.rgb_to_hls(r / 255, g / 255, b / 255)
    if ruota and sat > 0.15:
        # tinta principale: media delle tinte pesata per la saturazione (media circolare)
        import math
        x = sum(s * math.cos(h * 2 * math.pi) for h, _, s in hls.values())
        y = sum(s * math.sin(h * 2 * math.pi) for h, _, s in hls.values())
        principale = (math.atan2(y, x) / (2 * math.pi)) % 1.0
        s_media = sum(s for _, _, s in hls.values()) / len(hls) or 1.0
        scala = sat / max(s_media, 0.2)
    out = bytearray(base)
    for k, (h, l, s) in hls.items():
        l2 = min(0.95, l * lum)
        if ruota and sat > 0.15:
            h2 = (h + tinta / 360 - principale) % 1.0
            s2 = min(1.0, s * scala)
        else:
            h2, s2 = tinta / 360, sat
        r2, g2, b2 = colorsys.hls_to_rgb(h2, l2, s2)
        out[k * 4:k * 4 + 3] = bytes(round(x * 255) for x in (r2, g2, b2))
    return bytes(out)


def palette(percorso_grf):
    """Dizionario {nome nel grf: dati} con le palette nuove dei capelli e dei vestiti."""
    grf = Grf(percorso_grf)
    gruppi = {}
    for nome in grf.voci:
        m = RE_CAPELLI.match(nome)
        if m:
            gruppi.setdefault(("capelli", m.group(1).lower(), m.group(2)), {})[int(m.group(3))] = nome
            continue
        m = RE_VESTITI.match(nome)
        if m:
            gruppi.setdefault(("vestiti", m.group(1).lower(), m.group(2)), {})[int(m.group(3))] = nome
    minuscole = {n.lower(): n for n in grf.voci}
    out = {}
    saltati = []
    for (tipo, chi, sesso), numeri in sorted(gruppi.items()):
        pal = {n: grf.leggi(nome) for n, nome in numeri.items()}
        if 0 not in pal:
            cartella_spr = "머리통" if tipo == "capelli" else "몸통"
            spr = "\\".join(["data", "sprite", "인간족", cartella_spr, sesso, f"{chi}_{sesso}.spr"])
            if spr.lower() in minuscole:
                pal[0] = grf.leggi(minuscole[spr.lower()])[-1024:]
        if 0 not in pal or len(pal) < 2:
            saltati.append(f"{tipo} {chi} {sesso}")
            continue
        indici = _tingibili(list(pal.values()))
        if not indici:
            saltati.append(f"{tipo} {chi} {sesso}")
            continue
        if tipo == "capelli":
            cartella, nome_file, primo = "data\\palette\\머리\\", f"머리{chi}_{sesso}_{{}}.pal", CAPELLI_PRIMO
        else:
            cartella, nome_file, primo = "data\\palette\\몸\\", f"{chi}_{sesso}_{{}}.pal", VESTITI_PRIMO
        for i, colore in enumerate(COLORI):
            out[cartella + nome_file.format(primo + i)] = _ricolora(pal[0], indici, colore, tipo == "vestiti")
        if tipo == "vestiti":
            for n in range(1, VESTITI_PRIMO):
                if n not in pal:
                    out[cartella + nome_file.format(n)] = _ricolora(pal[0], indici, EXTRA[n - 1], True)
    return out, saltati


if __name__ == "__main__":
    nuove, saltati = palette(sys.argv[1])
    sys.stdout.reconfigure(encoding="utf-8")
    print(f"{len(nuove)} palette nuove; capelli fino al {MAX_CAPELLI}, vestiti fino al {MAX_VESTITI}")
    print(f"saltati ({len(saltati)}):", ", ".join(saltati[:40]))
