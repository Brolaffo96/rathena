"""File del client per l'NPC Stylist (stylist.grf): acconciature e colori di capelli e vestiti.

Colori creati da noi (dai colori ufficiali):
- si confrontano i colori ufficiali di una classe (o di un'acconciatura): gli indici della palette che cambiano
  sono quelli che si possono tingere (stoffa, ciocche); pelle e contorni restano uguali;
- un colore nuovo prende la palette 0 e ricolora solo quegli indici, tenendo la luminosita' (le ombre).
  Capelli: tutti gli indici prendono la tinta scelta. Vestiti: tutte le tinte girano della stessa quantita',
  cosi' finiture e cinture restano diverse dalla stoffa.
Pacchetti scaricati da Simone (C:/ProjectNT/Pacchetti Stylist, forum di rAthena, licenza CC BY-NC-SA):
- "Hairstyle Package 1.0" (Emistry): le acconciature 1-31 sono le ufficiali; le sue 32-94 (maschi) e 32-99
  (femmine) sono diverse dalle ufficiali 32-42 e diventano le nostre 43-105 e 43-110. Per i loro colori gli indici
  da tingere sono quelli usati dallo sprite meno quelli di viso e contorni (presi dalle acconciature ufficiali).
  Serve la patch WARP Allow65kHairs (ProjectNT_2022.yml): senza, il client usa una tabella interna fino alla 42.
- Kamishi (Kamishi700Palettes, KAMISHI): 700 colori dei vestiti (0-699) per 1st, 2nd, trans e 3rd, provati con
  anteprima sugli sprite ufficiali 2022: vanno bene. Si usano 1-699 come nostri 33-731. Per Star Emperor e Soul Reaper
  servono i loro sprite corretti (newclasses.grf, "Third Job Costumes & New Classes: Corrected" di Haziel): con gli
  sprite ufficiali i colori vengono male. I colori dei capelli di Kamishi sono sbiaditi e cambiano gli occhi: non si
  usano come colori, ma dicono quali indici tingere nelle acconciature del pacchetto (stessa numerazione).
  Gli sprite "CorrectedSprites" di Kamishi non si usano: sulle classi normali la differenza e' minima.
- Il pacchetto "palettes updated" (553/251) non si usa piu': Kamishi e' migliore e copre anche le terze classi.
Un colore che una classe non ha non fa chiudere il gioco: patch_palette.py (client) usa il colore 0.

Numeri (uguali per tutte le classi e acconciature dove esistono):
- capelli: 0-8 ufficiali (per le acconciature del pacchetto: simili agli ufficiali), 9-33 COLORI, 34-134 TONI;
- vestiti: 0-7 ufficiali (o EXTRA dove mancano), 8-32 COLORI, poi 33-731 di Kamishi (classi fino alle terze)
  oppure 33-133 TONI (quarte classi e le altre senza Kamishi).
Il server deve avere max_hair_style, max_hair_color e max_cloth_color uguali ai massimi (conf/import/battle_conf.txt)
e l'NPC (npc/custom/projectnt/stylist.txt) i massimi delle acconciature per sesso.
Usato da crea_patch_client.py. Si puo' provare da solo:
    python tools/projectnt/stylist_palette.py C:/ProjectNT/Client2022/data.grf
"""
import colorsys
import math
import re
import struct
import sys
import zipfile
import zlib
from pathlib import Path

COLORI = [  # (nome, tinta in gradi, saturazione, luminosita' come moltiplicatore)
    ("red", 0, 0.75, 1.0), ("orange", 25, 0.8, 1.0), ("gold", 45, 0.85, 1.1), ("yellow", 58, 0.8, 1.2),
    ("lime", 85, 0.7, 1.05), ("green", 120, 0.6, 0.95), ("emerald", 150, 0.65, 0.95), ("teal", 175, 0.6, 0.95),
    ("cyan", 190, 0.7, 1.1), ("sky blue", 205, 0.7, 1.15), ("blue", 225, 0.75, 0.95), ("navy", 230, 0.6, 0.6),
    ("indigo", 255, 0.6, 0.85), ("violet", 275, 0.6, 0.95), ("purple", 295, 0.65, 0.85), ("magenta", 315, 0.7, 1.0),
    ("pink", 335, 0.6, 1.25), ("crimson", 350, 0.75, 0.75), ("brown", 25, 0.45, 0.7), ("black", 220, 0.08, 0.35),
    ("white", 0, 0.0, 1.6), ("silver", 210, 0.08, 1.15), ("pastel blue", 210, 0.45, 1.45),
    ("pastel green", 130, 0.4, 1.4), ("lavender", 270, 0.4, 1.4),
]
# 24 tinte ogni 15 gradi in 4 toni, piu' 5 grigi: 101 colori
TONI = [(f"{t} {h}", h, s, l) for t, s, l in (("vivid", 0.75, 1.0), ("light", 0.5, 1.35), ("dark", 0.65, 0.6),
                                               ("deep", 0.95, 0.8)) for h in range(0, 360, 15)]
TONI += [("ash", 30, 0.12, 0.9), ("dark gray", 0, 0.0, 0.6), ("charcoal", 220, 0.1, 0.45),
         ("pearl", 40, 0.15, 1.45), ("platinum", 200, 0.1, 1.35)]
EXTRA = [  # per i numeri 1-7 che una classe non ha
    ("dark gray", 0, 0.0, 0.6), ("dark red", 355, 0.55, 0.6), ("dark green", 140, 0.45, 0.55),
    ("beige", 35, 0.35, 1.3), ("steel blue", 210, 0.35, 0.85), ("plum", 300, 0.35, 0.75), ("olive", 65, 0.45, 0.75),
]
CAPELLI_PRIMO = 9
VESTITI_PRIMO = 8
TONI_CAPELLI = CAPELLI_PRIMO + len(COLORI)        # 34
TONI_VESTITI = VESTITI_PRIMO + len(COLORI)        # 33
MAX_CAPELLI = TONI_CAPELLI + len(TONI) - 1        # 134
ACCONCIATURE_UFFICIALI = 42
ACCONCIATURA_PACCHETTO_PRIMA = 32                 # le 1-31 del pacchetto sono le ufficiali

PACCHETTI = Path("C:/ProjectNT/Pacchetti Stylist")
ESTRATTI = PACCHETTI / "estratti"
KAMISHI = PACCHETTI / "Kamishi700Palettes"
KAMISHI_PALETTE = [KAMISHI / "Palettes/KamishiPalettes-All.grf",
                   KAMISHI / "Palettes/StarEmperorAndSoulReaperUpdate.grf"]   # il secondo corregge il primo
KAMISHI_SPRITE = KAMISHI / "Kamishi downloaded from readme/newclasses.grf"  # Star Emperor e Soul Reaper corretti
KAMISHI_PRIMO = VESTITI_PRIMO + len(COLORI)       # 33: colore n di Kamishi -> 32 + n
SPRITE_DI = {"크루": "크루세이더"}  # palette con un nome diverso dallo sprite del corpo
# Gunslinger: lo sprite 2022 ha il cappotto nero, i colori di Kamishi (fatti per quello vecchio) vengono quasi tutti
# uguali e alcuni lo fanno tutto nero: si usano i colori generati
KAMISHI_ESCLUSI = {"건너"}
# Sprite 2022 ridisegnati senza aggiornare le palette: i file ufficiali (e quelli di Kamishi) sono fatti per lo sprite
# vecchio e colorano in modo diverso la stessa parte a seconda della direzione (scarpe gialle davanti e rosse di lato).
# Il client kRO 2023 ha le palette ufficiali giuste per questi sprite: si usano quelle, e niente Kamishi.
CLIENT_2023 = Path("C:/Users/sanzo/OneDrive/Documenti/ProgettiMiei/ProjectNT/Client2023_Nuovo/client/data.grf")
PALETTE_2023 = {("룬나이트", "여"), ("건너", "남"), ("건너", "여")}

BS = "\\"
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
        self.minuscole = {n.lower(): n for n in self.voci}
        self.f = open(percorso, "rb")

    def ha(self, nome):
        return nome.lower() in self.minuscole

    def leggi(self, nome):
        lung, reale, flag, pos = self.voci[self.minuscole.get(nome.lower(), nome)]
        assert flag == 1, f"{nome}: file cifrato"
        self.f.seek(pos + 46)
        dati = zlib.decompress(self.f.read(lung))
        assert len(dati) == reale
        return dati


def _tingibili(palette):
    """Indici che cambiano tra i colori ufficiali (lo 0 e' il trasparente)."""
    return {k for k in range(1, 256) if len({p[k * 4:k * 4 + 3] for p in palette}) > 1}


def _usati(spr):
    """Indici della palette usati dai pixel di uno sprite (.spr, tutti i frame)."""
    ver = struct.unpack_from("<H", spr, 2)[0]
    n = struct.unpack_from("<H", spr, 4)[0]
    off = 8 if ver >= 0x200 else 6
    usati = set()
    for _ in range(n):
        w, h = struct.unpack_from("<HH", spr, off)
        off += 4
        if ver >= 0x201:
            size = struct.unpack_from("<H", spr, off)[0]
            off += 2
            raw = spr[off:off + size]
            off += size
            j = 0
            while j < len(raw):
                if raw[j] == 0:
                    j += 2
                else:
                    usati.add(raw[j])
                    j += 1
        else:
            usati.update(spr[off:off + w * h])
            off += w * h
    usati.discard(0)
    return usati


def _hls_medio(pal, indici):
    hls = [colorsys.rgb_to_hls(*(c / 255 for c in pal[k * 4:k * 4 + 3])) for k in indici]
    x = sum(s * math.cos(h * 2 * math.pi) for h, _, s in hls)
    y = sum(s * math.sin(h * 2 * math.pi) for h, _, s in hls)
    return (math.degrees(math.atan2(y, x)) % 360, sum(s for _, _, s in hls) / len(hls),
            sum(l for _, l, _ in hls) / len(hls))


def _ricolora(base, indici, colore, ruota=False):
    """ruota=False (capelli): tutti gli indici prendono la stessa tinta.
    ruota=True (vestiti): tutte le tinte girano della stessa quantita'; per i colori quasi grigi si toglie il
    colore a tutto."""
    _, tinta, sat, lum = colore
    hls = {k: colorsys.rgb_to_hls(*(c / 255 for c in base[k * 4:k * 4 + 3])) for k in indici}
    gira = ruota and sat > 0.15
    if gira:
        principale, s_media, _ = _hls_medio(base, indici)
        scala = sat / max(s_media, 0.2)
    out = bytearray(base)
    for k, (h, l, s) in hls.items():
        l2 = min(0.95, l * lum)
        if gira:
            h2, s2 = (h + (tinta - principale) / 360) % 1.0, min(1.0, s * scala)
        else:
            h2, s2 = tinta / 360, sat
        out[k * 4:k * 4 + 3] = bytes(round(x * 255) for x in colorsys.hls_to_rgb(h2, l2, s2))
    return bytes(out)


def _nome_spr(cartella, sesso, nome):
    return BS.join(["data", "sprite", "인간족", cartella, sesso, f"{nome}_{sesso}"])


def prepara_acconciature():
    """Estrae una volta sola il GRF dell'Hairstyle Package in ESTRATTI."""
    grf = ESTRATTI / "hairstyle_0-99.grf"
    if not grf.exists():
        ESTRATTI.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(PACCHETTI / "Hairstyle Package 1.0.zip") as z:
            grf.write_bytes(z.read("Hairstyle Package 1.0/hairstyle_0-99.grf"))
    return grf


def _kamishi():
    """({(classe, sesso): {numero: (grf, nome)}} vestiti, {(acconciatura, sesso): {numero: (grf, nome)}} capelli)."""
    corpo = {}
    capelli = {}
    for percorso in KAMISHI_PALETTE:
        g = Grf(percorso)
        for nome in g.voci:
            parti = nome.split(BS)
            if len(parti) < 2:
                continue
            m = re.match(r"(.+)_(남|여)_(\d+)\.pal$", parti[-1])
            if m and parti[-2] == "몸":
                corpo.setdefault((m.group(1).lower(), m.group(2)), {})[int(m.group(3))] = (g, nome)
                continue
            m = re.match(r"머리(\d+)_(남|여)_(\d+)\.pal$", parti[-1])
            if m and parti[-2] == "머리":
                capelli.setdefault((int(m.group(1)), m.group(2)), {})[int(m.group(3))] = (g, nome)
    return corpo, capelli


def _diversa(spr, pal):
    """Frazione degli indici usati dallo sprite in cui la palette e' molto diversa dai colori dello sprite stesso."""
    usati = _usati(spr)
    emb = spr[-1024:]
    return sum(1 for k in usati if sum(abs(emb[k * 4 + i] - pal[k * 4 + i]) for i in range(3)) > 60) / max(1, len(usati))


def _rotta(pal, base, fissi):
    """True se la palette scurisce molto le parti che i colori ufficiali non toccano (pelle, contorni):
    alcune palette del pacchetto rendono lo sprite tutto nero."""
    if not fissi:
        return False
    def lum(p, k):
        return colorsys.rgb_to_hls(*(c / 255 for c in p[k * 4:k * 4 + 3]))[1]
    # soglie alte: i vestiti scuri voluti (pantaloni neri, contorni piu scuri) non sono rotti
    return sum(1 for k in fissi if lum(base, k) - lum(pal, k) > 0.35) / len(fissi) > 0.7


def file_client(percorso_grf):
    """({nome nel grf: dati} per stylist.grf, {massimi per il server e l'NPC})."""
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
    grf_acconciature = prepara_acconciature()
    kamishi_corpo, kamishi_capelli = _kamishi()
    out = {}
    # Star Emperor e Soul Reaper corretti: sostituiscono gli sprite ufficiali (con quelli i colori vengono male)
    corretti = Grf(KAMISHI_SPRITE)
    for nome in corretti.voci:
        out[nome] = corretti.leggi(nome)

    def sprite(nome):
        if corretti.ha(nome):
            return corretti.leggi(nome)
        return grf.leggi(nome) if grf.ha(nome) else None

    saltati = []
    nuove = Grf(CLIENT_2023) if CLIENT_2023.exists() else None
    if not nuove:
        saltati.append(f"manca {CLIENT_2023}: Rune Knight (F) e Gunslinger con le palette vecchie")
    max_vestiti = TONI_VESTITI + len(TONI) - 1
    viso = {"남": None, "여": None}               # indici non tingibili usati da TUTTE le acconciature ufficiali (viso)
    simili = {"남": [], "여": []}                 # colori 1-8 ufficiali (acconciatura 1) per le acconciature nuove
    for (tipo, chi, sesso), numeri in sorted(gruppi.items()):
        pal = {n: grf.leggi(nome) for n, nome in numeri.items()}
        aggiornate = tipo == "vestiti" and nuove and (chi, sesso) in PALETTE_2023
        if aggiornate:
            pal = {n: nuove.leggi(nome) for n, nome in numeri.items() if nuove.ha(nome)}
            for n, nome in numeri.items():
                if n in pal:
                    out[nome] = pal[n]     # sostituisce il file sbagliato di data.grf
        cartella_spr = "머리통" if tipo == "capelli" else "몸통"
        spr = _nome_spr(cartella_spr, sesso, SPRITE_DI.get(chi, chi)) + ".spr"
        dati_spr = sprite(spr)
        if 0 not in pal and dati_spr:
            pal[0] = dati_spr[-1024:]
        if 0 not in pal or len(pal) < 2:
            saltati.append(f"{tipo} {chi} {sesso}")
            continue
        indici = _tingibili(list(pal.values()))
        if (tipo == "vestiti" and not aggiornate and dati_spr and 0 in numeri
                and _diversa(dati_spr, pal[0]) > 0.5 and len(kamishi_corpo.get((chi, sesso), {})) > 100):
            # palette ufficiali che non c'entrano con lo sprite (Rebellion maschio: tutte magenta): base = i colori
            # dello sprite, parti da tingere = quelle che cambiano nei colori di Kamishi; 1-7 rifatti da noi
            campione = sorted(kamishi_corpo[(chi, sesso)].items())[:40]
            indici = _tingibili([g.leggi(nome) for _, (g, nome) in campione]) & _usati(dati_spr)
            pal = {0: dati_spr[-1024:]}
            numeri = {}
            saltati.append(f"{chi} {sesso}: palette ufficiali sbagliate, rifatte dallo sprite")
        if not indici:
            saltati.append(f"{tipo} {chi} {sesso}")
            continue
        if tipo == "capelli":
            if dati_spr:
                fissi = _usati(dati_spr) - indici
                viso[sesso] = fissi if viso[sesso] is None else viso[sesso] & fissi
            if chi == "1":
                _, _, l0 = _hls_medio(pal[0], indici)
                for c in range(1, 9):
                    h, s, l = _hls_medio(pal[c], indici)
                    simili[sesso].append((f"official {c}", h, s, l / l0))
            nome_file = f"data\\palette\\머리\\머리{chi}_{sesso}_{{}}.pal"
            if 0 not in numeri:  # serve il file "_0": patch_palette.py ripiega sul colore 0 se un colore manca
                out[nome_file.format(0)] = pal[0]
            for i, colore in enumerate(COLORI + TONI):
                out[nome_file.format(CAPELLI_PRIMO + i)] = _ricolora(pal[0], indici, colore)
        else:
            nome_file = f"data\\palette\\몸\\{chi}_{sesso}_{{}}.pal"
            if 0 not in numeri:
                out[nome_file.format(0)] = pal[0]
            for i, colore in enumerate(COLORI):
                out[nome_file.format(VESTITI_PRIMO + i)] = _ricolora(pal[0], indici, colore, True)
            for n in range(1, VESTITI_PRIMO):
                if n not in pal:
                    out[nome_file.format(n)] = _ricolora(pal[0], indici, EXTRA[n - 1], True)
            nostri = None if chi in KAMISHI_ESCLUSI or aggiornate else kamishi_corpo.get((chi, sesso))
            if nostri and len(nostri) > 100:
                # palette che fanno lo sprite quasi tutto nero: al loro posto un colore nostro
                fissi = (_usati(dati_spr) - indici) if dati_spr else set()
                rotte = 0
                for n, (g, nome) in sorted(nostri.items()):
                    if n < 1:
                        continue
                    dati = g.leggi(nome)
                    if _rotta(dati, pal[0], fissi):
                        dati = _ricolora(pal[0], indici, TONI[rotte % len(TONI)], True)
                        rotte += 1
                    out[nome_file.format(KAMISHI_PRIMO + n - 1)] = dati
                    max_vestiti = max(max_vestiti, KAMISHI_PRIMO + n - 1)
                # numeri che Kamishi non ha per questa classe: un colore nostro, cosi' l'NPC non ha buchi
                for i, n in enumerate(sorted(set(range(1, max(nostri) + 1)) - set(nostri))):
                    out[nome_file.format(KAMISHI_PRIMO + n - 1)] = _ricolora(pal[0], indici, TONI[i % len(TONI)], True)
                if rotte:
                    saltati.append(f"{chi} {sesso}: {rotte} colori di Kamishi sostituiti")
            else:
                for i, colore in enumerate(TONI):
                    out[nome_file.format(TONI_VESTITI + i)] = _ricolora(pal[0], indici, colore, True)
    # Acconciature del pacchetto: dalla 32 in poi diventano 43, 44, ...
    acc = Grf(grf_acconciature)
    max_acconciatura = {}
    # zone tingibili dei capelli secondo i colori dei capelli di Kamishi (per acconciatura, e l'unione per le altre)
    zone = {}
    for (n, sesso), pals in kamishi_capelli.items():
        zone[(n, sesso)] = _tingibili([g.leggi(nome) for c, (g, nome) in sorted(pals.items())[:40]])
    unione = {s: set().union(*(z for (n, s2), z in zone.items() if s2 == s)) for s in ("남", "여")}
    for sesso in ("남", "여"):
        numeri = sorted(int(n.split(BS)[-1].split("_")[0]) for n in acc.voci
                        if n.lower().startswith(f"data\\sprite\\인간족\\머리통\\{sesso}\\") and n.lower().endswith(".spr"))
        nuovo = ACCONCIATURE_UFFICIALI
        for vecchio in numeri:
            if vecchio < ACCONCIATURA_PACCHETTO_PRIMA:
                continue
            nuovo += 1
            spr = acc.leggi(_nome_spr("머리통", sesso, vecchio) + ".spr")
            out[_nome_spr("머리통", sesso, nuovo) + ".spr"] = spr
            out[_nome_spr("머리통", sesso, nuovo) + ".act"] = acc.leggi(_nome_spr("머리통", sesso, vecchio) + ".act")
            base = spr[-1024:]
            indici = (_usati(spr) & zone.get((vecchio, sesso), unione[sesso])) - viso[sesso]
            nome_file = f"data\\palette\\머리\\머리{nuovo}_{sesso}_{{}}.pal"
            out[nome_file.format(0)] = base
            for i, colore in enumerate(simili[sesso] + COLORI + TONI):
                out[nome_file.format(1 + i)] = _ricolora(base, indici, colore)
        max_acconciatura[sesso] = nuovo
    massimi = {"max_hair_style": max(max_acconciatura.values()), "max_hair_color": MAX_CAPELLI,
               "max_cloth_color": max_vestiti, "acconciatura_maschi": max_acconciatura["남"],
               "acconciatura_femmine": max_acconciatura["여"]}
    return out, massimi, saltati


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    nuovi, massimi, saltati = file_client(sys.argv[1])
    print(f"{len(nuovi)} file; {massimi}")
    print(f"saltati ({len(saltati)}):", ", ".join(saltati[:40]))
