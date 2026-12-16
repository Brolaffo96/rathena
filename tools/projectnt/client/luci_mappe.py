"""Project NT: luci delle mappe, passo C (motore New, vedi note_luci.md).

    python luci_mappe.py C:/ProjectNT/Client2022_Dev

Scrive projectnt_luci.txt nella cartella del client: la DLL (motore_luci.cpp) lo legge all'avvio e, quando entra in
una mappa, accende una luce
- su ogni modello della tabella MODELLI (lampioni, lanterne, lampadari, candele, bracieri: le citta' classiche non
  hanno luci nell'RSW), nel punto della lampada; i lampioni delle citta' solo di notte;
- su ogni effetto della tabella EFFETTI (fiamme di bracieri e torce);
- nei punti di LUCI_A_MANO (mappa, cella x, cella y).
Il punto della lampada si calcola qui dal modello (RSM e texture nei GRF del client, serve Pillow): vedi MODELLI.
Il file e' in cp949 come i nomi dei modelli negli RSW.
Da rilanciare quando si cambiano le tabelle (e da distribuire col patcher insieme alla DLL).
"""
import io
import os
import math
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rsw_luci as r  # noqa: E402

SB = chr(92)

# colori (0-1) e raggi (unita': una cella = 5)
CALDA = (0.85, 0.62, 0.35)      # lampioni a olio, lanterne
FREDDA = (0.45, 0.70, 1.00)     # luci spettrali (Niflheim)
ELETTRICA = (0.95, 0.85, 0.65)  # Einbroch, Lighthalzen, Rachel
CANDELA = (1.30, 0.88, 0.50)   # piu' forte della fiamma: la candela e' piccola (Simone, 09/12/2026: "intensificare")
FUOCO = (1.0, 0.55, 0.22)

# opzioni delle righe P (si sommano)
TREMOLA, NOTTE, SENZA_OMBRA = 1, 2, 4

# tipo di luce: (colore, raggio, opzioni)
# - con l'ombra: le luci grandi (lampioni, lanterne, lampadari, bracieri). Il motore da' l'ombra ai PUNTI_MAX piu'
#   vicini al punto guardato; una luce con l'ombra illumina solo quando la sua ombra e' pronta (niente luce nei muri);
# - SENZA_OMBRA: luci piccole che illuminano sempre (attraverso un muro arrivano al massimo poche celle): candele e
#   le lampade fitte (Clock Tower ne ha 214 sui muri, Comodo 200 lanterne, il dungeon di Einbroch 78): con l'ombra
#   resterebbero accese solo le PUNTI_MAX piu' vicine
TIPI = {
    "lampione": (CALDA, 80, NOTTE),                      # lampioni delle citta': solo di notte
    # Prontera, Izlude: lampada in cima a un palo alto 59, piu' forte e larga per arrivare a terra (Simone, 10/12/2026)
    "lampione_alto": (tuple(round(c * 1.1, 2) for c in CALDA), 100, NOTTE),
    "lampione_el": (ELETTRICA, 85, NOTTE),
    # Rachel e Lighthalzen: lampioni fitti, a piena luce la strada diventava bianca (Simone, 09/12/2026)
    "lampione_el_tenue": (tuple(round(c * 0.6, 2) for c in ELETTRICA), 85, NOTTE),
    "lanterna": (CALDA, 60, TREMOLA),                    # sempre accese (dungeon, interni, Comodo)
    "spettrale": (FREDDA, 75, TREMOLA),                  # Niflheim
    "lampada": (CALDA, 55, 0),                           # lampade degli interni
    "lampada_el": (ELETTRICA, 55, 0),                    # Einbroch, Lighthalzen
    "lampadario": (CALDA, 85, TREMOLA),                  # appesi in alto: la luce deve arrivare al pavimento
    # Glast Heim: con "lampadario" la luce era fioca (Simone, 09/12/2026: "aumentiamola di poco")
    "lampadario_gh": (tuple(round(c * 1.25, 2) for c in CALDA), 95, TREMOLA),
    "braciere": (FUOCO, 75, TREMOLA),
    "candela": (CANDELA, 36, TREMOLA | SENZA_OMBRA),
    "lampadina": (CALDA, 40, SENZA_OMBRA),
    "lampadina_el": (ELETTRICA, 45, SENZA_OMBRA),
    "lanterna_piccola": (CALDA, 45, TREMOLA | SENZA_OMBRA),
    "spettrale_piccola": (FREDDA, 40, TREMOLA | SENZA_OMBRA),
    # Comodo: 200 lanterne fitte, a piena luce abbagliavano (Simone, 09/12/2026)
    "lanterna_comodo": ((0.45, 0.33, 0.19), 35, TREMOLA | SENZA_OMBRA),
}

# modello: (tipo, punti della luce). Punti:
# - "auto": centro delle facce luminose del modello (texture chiare e calde: vetro della lampada, fiamma);
# - numero: frazione dell'altezza del modello, al centro;
# - (dx, altezza, dz): nelle unita' del modello, rispetto al centro della base (dx e dz dal centro del riquadro del
#   modello, altezza sopra il punto piu' basso). Il motore applica scala e rotazione del modello nell'RSW: la luce
#   segue la lampada anche quando e' su un braccio. Misurati sui disegni dei modelli (09/12/2026).
# Piu' punti = piu' luci (lampade lontane fra loro sullo stesso modello).
MODELLI = {
    # lampioni delle citta' (solo di notte)
    "프론테라" + SB + "휘장가로등.rsm": ("lampione_alto", [(0.1, 53.5, 0)]),  # Prontera, Izlude
    "외부소품" + SB + "가로등01.rsm": ("lampione", "auto"),          # Geffen, Alberta, Aldebaran: tre lanterne
    "아인브로크" + SB + "가로등.rsm": ("lampione_el", [(0, 26.3, -1.8)]),  # +5 sopra la testa (Simone, 09/12/2026)  # Einbroch, Einbech
    # Rachel: arco con due globi. Luci 10 sopra i globi (Simone, 09/12/2026: all'altezza dei globi l'ombra del
    # personaggio si allungava troppo); la lampada stessa non fa ombra alla sua luce
    "라헬" + SB + "가로등.rsm": ("lampione_el_tenue", [(-9.7, 33.4, 0), (9.2, 23.2, 0)]),
    "라헬" + SB + "가로등02.rsm": ("lampione_el_tenue", [(0, 27.4, 0)]),
    "유노추가" + SB + "유노_가로등.rsm": ("lampione", [(5.8, 31.2, 0)]),     # Juno: lampada sul braccio
    "휘겔" + SB + "휘겔_가로등01.rsm": ("lampione", [(-1.4, 17.2, 0)]),     # Hugel
    "리히타르젠" + SB + "가로등01.rsm": ("lampione_el_tenue", "auto"),             # Lighthalzen
    "리히타르젠" + SB + "가로등02.rsm": ("lampione_el_tenue", "auto"),
    "리히타르젠" + SB + "가로등03.rsm": ("lampione_el_tenue", "auto"),
    "리히타르젠" + SB + "가로등04.rsm": ("lampione_el_tenue", [(-9.4, 27.1, 0), (9.4, 27.1, 0)]),
    "리히타르젠" + SB + "가로등05.rsm": ("lampione_el_tenue", "auto"),
    "사막도시" + SB + "가로등.rsm": ("lampione", [(2.5, 18.9, 0)]),
    "크리스마스마을" + SB + "xmas_가로등.rsm": ("lampione", [(-6.2, 29.7, 0)]),  # Lutie, +4 (Simone, 09/12/2026)
    # lanterne e lampade sempre accese
    "니플헤임" + SB + "니플헤임-가로등.rsm": ("spettrale", [(0, 26.8, 0)]),  # +8 (Simone, 09/12/2026)
    "니플헤임" + SB + "니플헤임-램프1.rsm": ("spettrale_piccola", "auto"),
    "니플헤임" + SB + "니플헤임-램프2.rsm": ("spettrale_piccola", "auto"),
    "글래스트" + SB + "글래스트_외부등.rsm": ("lanterna", [0.80]),          # Glast Heim: lanterne di pietra, luce nella testa
    "무명섬" + SB + "가로등.rsm": ("lanterna", [(7, 18, 0)]),               # Nameless Island
    "해변마을" + SB + "해변가_등1.rsm": ("lanterna_comodo", "auto"),               # Comodo, Amatsu
    "해변마을" + SB + "해변가_등기둥1.rsm": ("lanterna_comodo", "auto"),           # Comodo: lanterna appesa al palo
    "해변마을" + SB + "코모도램프.rsm": ("lanterna", "auto"),
    "내부소품" + SB + "페이욘등.rsm": ("lanterna", "auto"),                 # lanterne di Payon
    "페이욘" + SB + "등.rsm": ("lanterna", [(0, 3.3, 0)]),
    "외부소품" + SB + "광산_램프.rsm": ("lanterna", "auto"),                # lampade delle miniere
    "외부소품" + SB + "벽가로등.rsm": ("lanterna", [(-4.9, 2.9, 0)]),        # Aldebaran: lanterna sul muro
    "거북이섬" + SB + "거북_외부등.rsm": ("lanterna", [(0, 11.4, -6.0)]),    # Turtle Island
    "거북이섬" + SB + "거북_향등.rsm": ("lanterna", [0.50]),
    "히나마쯔리" + SB + "일본등.rsm": ("lanterna", "auto"),                 # Amatsu
    "일본" + SB + "일본_등불.rsm": ("lanterna_piccola", "auto"),
    "대만" + SB + "대만_등.rsm": ("lanterna", "auto"),                      # Gonryun
    "중국" + SB + "중국-등.rsm": ("lanterna", [0.50]),  # con ombra: a Louyang sono solo 3 (Simone, 09/12/2026)                      # Louyang
    "동굴마을" + SB + "동굴마을램프01.rsm": ("lanterna", [(0, 3.3, 6.4)]),   # Cave: gruppo di lanterne, quella fuori dalla roccia
    "동굴마을" + SB + "동굴마을램프02.rsm": ("lanterna", "auto"),
    "라헬" + SB + "둥근등.rsm": ("lanterna", [(-12.6, 2.9, -4.2), (12.6, 2.9, -4.2)]),
    "라헬" + SB + "외부등.rsm": ("lanterna_piccola", "auto"),
    "흑마법사방" + SB + "마법방_등불1.rsm": ("lanterna", [0.55]),
    "아인브로크" + SB + "등01.rsm": ("lampadina_el", [(0, 10.0, 0)]),          # Einbroch: lampade appese (alzate, Simone 10/12/2026)
    "아인브로크" + SB + "등02.rsm": ("lampadina_el", [(0, 8.0, 0)]),
    "리히타르젠" + SB + "벽등01.rsm": ("lampadina_el", "auto"),
    "토르화산" + SB + "전등.rsm": ("lampadina_el", "auto"),
    "내부소품" + SB + "실내등1.rsm": ("lampadina", "auto"),                   # lampade degli interni
    "내부소품" + SB + "실내등2.rsm": ("lampada", "auto"),
    "내부소품" + SB + "실내등3.rsm": ("lampadina", "auto"),
    "내부소품" + SB + "실내등4.rsm": ("lampadina", "auto"),
    "내부소품" + SB + "실내등6.rsm": ("lampadina", "auto"),
    "내부소품" + SB + "실내등7.rsm": ("lampada", "auto"),
    "camp" + SB + "탁상등01.rsm": ("lampadina", "auto"),
    "camp" + SB + "벽등01.rsm": ("lampadina", "auto"),
    "camp" + SB + "천정등01.rsm": ("lampada", "auto"),
    # lampadari
    "타나토스" + SB + "샹들리에01.rsm": ("lampadario", "auto"),
    "타나토스" + SB + "샹들리에02.rsm": ("lampadario", "auto"),
    "타나토스" + SB + "샹들리에03.rsm": ("lampadario", "auto"),
    "유노추가" + SB + "유노_샹들리에.rsm": ("lampadario", "auto"),
    "러시아" + SB + "샹들리에.rsm": ("lampadario", "auto"),
    "무명섬" + SB + "샹들리에.rsm": ("lampadario", "auto"),
    "리히타르젠" + SB + "샹들리에.rsm": ("lampadario", "auto"),
    "라헬" + SB + "샹들리에.rsm": ("lampadario", "auto"),
    "아요타야" + SB + "샹들리에.rsm": ("lampadario", "auto"),
    # bracieri senza la fiamma 47 nell'RSW
    "지하감옥" + SB + "지하감옥_화로1.rsm": ("braciere", [1.0]),            # Glast Heim, prigioni
    "아인브로크" + SB + "화로.rsm": ("braciere", [(0, 24.0, 0)]),  # Einbroch: alzata (Simone, 10/12/2026)
    "아인브로크" + SB + "화로2.rsm": ("braciere", [(0, 21.0, 0)]),
    "중국" + SB + "중국-화로.rsm": ("braciere", [(0, 26.8, 0)]),     # +22 sopra le braci (lou_dun03, Simone 09/12/2026)
    "중국" + SB + "중국-화로02.rsm": ("braciere", [(0, 30.0, 0)]),
    "아요타야" + SB + "화로.rsm": ("braciere", [0.75]),
    # candele (senza ombra)
    "글래스트" + SB + "글래스트_촛대1.rsm": ("candela", "auto"),
    "글래스트" + SB + "글래스트_촛대2.rsm": ("candela", "auto"),
    "글래스트" + SB + "글래스트_촛대3.rsm": ("lampadario_gh", "auto"),    # gl_church: lampadario appeso
    "글래스트" + SB + "큰 촛대1.rsm": ("candela", [0.78]),
    "글래스트" + SB + "중간촛대1.rsm": ("lampadario_gh", [0.55]),         # gl_cas01: lampadario appeso
    "흑마법사방" + SB + "마법방_촛대1.rsm": ("candela", "auto"),
    "페이욘" + SB + "양초.rsm": ("candela", "auto"),
    "라헬" + SB + "촛대.rsm": ("candela", [0.92]),
    "유노추가" + SB + "유노_촛대.rsm": ("candela", "auto"),
    "유노추가" + SB + "유노_촛불나무.rsm": ("candela", "auto"),
    "해변마을" + SB + "코모도초01.rsm": ("candela", "auto"),
    "해변마을" + SB + "코모도초02.rsm": ("candela", "auto"),
    "프론테라" + SB + "프론추가촛대.rsm": ("candela", "auto"),
    "prontera" + SB + "prt_k_light_1.rsm": ("candela", "auto"),
    "prontera" + SB + "prt_k_light_2.rsm": ("candela", "auto"),
    "prontera" + SB + "prt_k_light_3.rsm": ("candela", "auto"),
    "prontera" + SB + "light.rsm": ("candela", "auto"),
    "크리스마스마을" + SB + "xmas_초.rsm": ("candela", "auto"),
    "크리스마스마을" + SB + "xmas_초1.rsm": ("candela", "auto"),
    "크리스마스마을" + SB + "xmas_선물초.rsm": ("candela", "auto"),
    "대만" + SB + "대만_촛불.rsm": ("candela", "auto"),
}
# Lasciati fuori apposta (censimento di tutte le mappe del 09/12/2026): modelli con la fiamma 47/690 nell'RSW (la luce
# la danno gli effetti), fari e semafori, modelli delle mappe Renewal/eventi (issgard, gevent, para, gld2, battleground),
# 경보등 (Einbroch, non e' una lampada accesa), 해변가_등기둥만1 (palo senza lanterna), 글래스트_내부등 (piastra scura).

# effetto dell'RSW: (altezza sopra l'effetto, colore, raggio, tremola)
EFFETTI = {
    47: (8, FUOCO, 75, True),   # fiamma di bracieri e torce
    690: (8, FUOCO, 70, True),  # fiamma delle torce piu' nuove (torri, prigione di Prontera)
}

# fiamma (effetto) che sta proprio sopra un modello (stessa x e z nell'RSW): la luce e' a "altezza" sopra l'effetto invece
# che a quella di EFFETTI. modello: (effetto, altezza)
EFFETTI_SU_MODELLI = {
    # altezza della luce sopra la BASE del modello, in unita' del modello (la DLL la moltiplica per la scala y)
    # bracieri a gabbia (alti 20, fiamma a 8 dalla base nelle fogne di Prontera): luce sopra la gabbia, ombra corta
    # come nel video di Legends of Old Prontera. 24 scelto da Simone nelle fogne, 26 il 09/12/2026 per la Clock Tower
    # (scala 0,74: gabbia alta 14,9, luce a 19)
    "내부소품" + SB + "지하등1.rsm": (47, 26),
    # bracieri bassi di Payon (pay_dun00/01, scala 0,62, fiamma 4 sotto la base): luce a 20 dalla base (Simone,
    # 09/12/2026): 20 / 0,62 = 32,3
    "페이욘" + SB + "화로.rsm": (47, 32.3),
    # torce di Comodo (treppiede alto 2,1, scala 3,66, fiamma 4 sotto la base): luce a 27 dalla base, 27 / 3,66 = 7,4
    "해변마을" + SB + "코모도화로.rsm": (47, 7.4),
    # bracieri a treppiede di Glast Heim (gl_cas01/02, alti 130 x scala 0,1): luce a 22 dalla base = 220
    "내부소품" + SB + "오크화로.rsm": (47, 220),
    # torce sul palo della Clock Tower (c_tower4, alte 9,9, fiamma alla base): la luce a 8 stava dentro la torcia,
    # ombra lunghissima (Simone, 09/12/2026). Luce a 16
    "내부소품" + SB + "대기실횃불.rsm": (47, 26),  # 16, poi 22: ancora basso (Simone, 09/12/2026)
}

# come EFFETTI_SU_MODELLI, ma solo in una mappa (vince su quella generale): (mappa, modello) -> (effetto, altezza)
EFFETTI_SU_MODELLI_MAPPA = {
    # Clock Tower: bracieri a gabbia a scala 0,74, la luce a 26 (19 nel mondo) faceva ancora ombre lunghe; le fogne di
    # Prontera restano a 26 (Simone, 09/12/2026). 32 x 0,74 = 23,7
    ("c_tower1", "내부소품" + SB + "지하등1.rsm"): (47, 32),
}

# (mappa, cella x, cella y,altezza sopra il terreno, colore, raggio, tremola): luci messe a mano
LUCI_A_MANO = [
]

GRF = ["data.grf", "rdata.grf"]


def rotazione(ang, ax, ay, az):
    """Matrice (righe) della rotazione fissa di un nodo RSM, come ruota() in ombre_modelli.cpp. Senza, le lanterne di
    Glast Heim (90 gradi) sembravano sdraiate a terra e la luce finiva ai piedi del palo (10/12/2026)."""
    n = math.sqrt(ax * ax + ay * ay + az * az)
    if n < 1e-6 or abs(ang) < 1e-6:
        return ((1, 0, 0), (0, 1, 0), (0, 0, 1))
    ax, ay, az = ax / n, ay / n, az / n
    c, s = math.cos(ang), math.sin(ang)
    t = 1 - c
    return ((t * ax * ax + c, t * ax * ay - s * az, t * ax * az + s * ay),
            (t * ax * ay + s * az, t * ay * ay + c, t * ay * az - s * ax),
            (t * ax * az - s * ay, t * ay * az + s * ax, t * az * az + c))


def facce_rsm(d):
    """Facce di un RSM 1.x: (3 vertici, 3 coordinate di texture, nome della texture). Vertici con le trasformazioni dei
    nodi (matrice, offset, scala, rotazione; posizione dei nodi figli), nelle unita' del modello: y verso il basso come nell'RSW."""
    if d is None or d[:4] != b"GRSM" or d[4] != 1:
        return None
    v = d[4] * 10 + d[5]
    p = 6 + 8 + (1 if v >= 14 else 0) + 16
    nt = struct.unpack("<i", d[p:p + 4])[0]
    p += 4
    tex = [d[p + 40 * i:p + 40 * i + 40].split(b"\0")[0].decode("cp949", "replace") for i in range(nt)]
    p += 40 * nt + 40
    nn = struct.unpack("<i", d[p:p + 4])[0]
    p += 4
    facce = []
    for _ in range(nn):
        figlio = d[p + 40:p + 80].split(b"\0")[0] != b""
        p += 80
        k = struct.unpack("<i", d[p:p + 4])[0]
        p += 4
        tid = struct.unpack("<%di" % k, d[p:p + 4 * k])
        p += 4 * k
        m = struct.unpack("<9f", d[p:p + 36]); p += 36
        off = struct.unpack("<3f", d[p:p + 12]); p += 12
        pos = struct.unpack("<3f", d[p:p + 12]); p += 12
        rot = rotazione(*struct.unpack("<4f", d[p:p + 16])); p += 16
        sc = struct.unpack("<3f", d[p:p + 12]); p += 12
        nv = struct.unpack("<i", d[p:p + 4])[0]; p += 4
        vert = []
        for i in range(nv):
            x, y, z = struct.unpack("<3f", d[p + 12 * i:p + 12 * i + 12])
            q = [((x * m[c] + y * m[3 + c] + z * m[6 + c]) + off[c]) * sc[c] for c in range(3)]
            vert.append([sum(rot[c][i] * q[i] for i in range(3)) + (pos[c] if figlio else 0) for c in range(3)])
        p += 12 * nv
        ntv = struct.unpack("<i", d[p:p + 4])[0]; p += 4
        dt = 12 if v >= 12 else 8
        uv = [struct.unpack("<2f", d[p + dt * i + dt - 8:p + dt * i + dt]) for i in range(ntv)]
        p += ntv * dt
        nf = struct.unpack("<i", d[p:p + 4])[0]; p += 4
        dim = 24 if v >= 12 else 20
        for i in range(nf):
            a, b, c, ta, tb, tc, t = struct.unpack("<7H", d[p:p + 14])
            if max(a, b, c) < len(vert) and max(ta, tb, tc) < len(uv) and t < len(tid) and tid[t] < len(tex):
                facce.append(((vert[a], vert[b], vert[c]), (uv[ta], uv[tb], uv[tc]), tex[tid[t]]))
            p += dim
        if v >= 15:
            npk = struct.unpack("<i", d[p:p + 4])[0]; p += 4 + npk * 16
        nrk = struct.unpack("<i", d[p:p + 4])[0]; p += 4 + nrk * 20
    return facce


def base_rsm(facce):
    """Centro della base (centro del riquadro in x e z, punto piu' basso in y: e' il punto che il client mette sulla
    posizione dell'RSW) e altezza del modello."""
    pts = [q for f in facce for q in f[0]]
    xs, ys, zs = [q[0] for q in pts], [q[1] for q in pts], [q[2] for q in pts]
    return ((min(xs) + max(xs)) / 2, max(ys), (min(zs) + max(zs)) / 2), max(ys) - min(ys)


_texture = {}


def texture(archivi, nome):
    if nome not in _texture:
        im = None
        d = cerca(archivi, "data" + SB + "texture" + SB + nome)
        if d:
            try:
                from PIL import Image
                im = Image.open(io.BytesIO(d)).convert("RGB")
            except Exception:
                im = None
        _texture[nome] = im
    return _texture[nome]


def luminosa(archivi, faccia):
    """La faccia e' luminosa (vetro di una lampada, fiamma, cera): colore medio della texture sotto la faccia chiaro e
    non freddo. Il magenta puro e' trasparente per il client."""
    im = texture(archivi, faccia[2])
    if im is None:
        return False
    w, h = im.size
    cs = []
    for a, b in ((1 / 3, 1 / 3), (0.6, 0.2), (0.2, 0.6), (0.2, 0.2), (0.45, 0.45), (0.1, 0.8), (0.8, 0.1)):
        c = 1 - a - b
        u = faccia[1][0][0] * c + faccia[1][1][0] * a + faccia[1][2][0] * b
        t = faccia[1][0][1] * c + faccia[1][1][1] * a + faccia[1][2][1] * b
        px = im.getpixel((int((u % 1.0) * w) % w, int((t % 1.0) * h) % h))
        if px != (255, 0, 255):
            cs.append(px)
    if not cs:
        return False
    r_, g_, b_ = (sum(c[i] for c in cs) / len(cs) for i in range(3))
    return 0.3 * r_ + 0.59 * g_ + 0.11 * b_ > 165 and r_ >= b_ - 10


LANTERNA_DISTANZA = 6.0  # unita' del modello: facce luminose piu' lontane di cosi' sono lanterne diverse
VETRO_DISTANZA = 9.0  # unita' del modello: tutte le facce luminose di una texture del vetro stanno cosi' vicine alla lampada


def vetri_rsm(archivi, nome, pts):
    """Texture del vetro di un lampione (per accenderlo di notte, motore_shader.hlsl vetro_acceso): quelle con facce
    luminose tutte vicine a un punto della luce. Il palo e la traversa (luminosi anche loro, chiari) sono piu' lunghi e
    restano fuori (Prontera: d-side.bmp si', gid..(side).bmp e rponsramp_08.bmp no)."""
    facce = facce_rsm(cerca(archivi, "data" + SB + "model" + SB + nome))
    if not facce:
        return []
    (cx, by, cz), _ = base_rsm(facce)
    luci = [(cx + dx, by + dy, cz + dz) for dx, dy, dz in pts]
    vicine, lontane = set(), set()
    for f in facce:
        if not luminosa(archivi, f):
            continue
        ok = all(min(math.dist(q, l) for l in luci) <= VETRO_DISTANZA for q in f[0])
        (vicine if ok else lontane).add(f[2])
    return sorted(vicine - lontane)


def punti_luce(archivi, nome, punti, lanterne=False):
    """Punti della luce di un modello, nelle unita' del modello rispetto al centro della base, y verso il basso (come
    nell'RSW): [(dx, dy, dz)]. None se il modello non c'e' o non si legge."""
    facce = facce_rsm(cerca(archivi, "data" + SB + "model" + SB + nome))
    if not facce:
        return None
    (cx, by, cz), alto = base_rsm(facce)
    if punti == "auto":
        luce = [f for f in facce if luminosa(archivi, f)]
        if not luce:
            print("  nessuna faccia luminosa: luce a 0,8 dell'altezza", nome)
            return [(0.0, -0.8 * alto, 0.0)]
        if not lanterne:  # lampade, lampadari, candele: un punto solo al centro delle facce luminose
            pts = [q for f in luce for q in f[0]]
            return [(sum(q[0] for q in pts) / len(pts) - cx, sum(q[1] for q in pts) / len(pts) - by,
                     sum(q[2] for q in pts) / len(pts) - cz)]
        # lampioni (solo di notte): una luce per lanterna (13/12/2026, Simone: del lampione a tre lanterne di Prontera si accendeva solo quella
        # centrale): facce luminose raggruppate se i loro centri stanno entro LANTERNA_DISTANZA, un punto per gruppo
        centri = [tuple(sum(q[i] for q in f[0]) / len(f[0]) for i in range(3)) for f in luce]
        gruppi = []  # liste di indici
        for k, c in enumerate(centri):
            vicini = [g for g in gruppi if any(math.dist(c, centri[j]) <= LANTERNA_DISTANZA for j in g)]
            nuovo = [k] + [j for g in vicini for j in g]
            gruppi = [g for g in gruppi if g not in vicini] + [nuovo]
        out = []
        for g in sorted(gruppi, key=lambda g: min(centri[j][0] for j in g)):
            pts = [q for j in g for q in luce[j][0]]
            out.append((sum(q[0] for q in pts) / len(pts) - cx, sum(q[1] for q in pts) / len(pts) - by,
                        sum(q[2] for q in pts) / len(pts) - cz))
        return out
    out = []
    for q in punti:
        if isinstance(q, (int, float)):
            out.append((0.0, -q * alto, 0.0))
        else:
            out.append((float(q[0]), -float(q[1]), float(q[2])))
    return out


def cerca(archivi, nome):
    for f, voci in archivi:
        if nome.lower() in voci:
            d = r.leggi(f, voci[nome.lower()])
            if d is not None:
                return d
    return None


def colore(c):
    return "%.2f %.2f %.2f" % c


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    client = sys.argv[1]
    archivi = []
    for g in GRF:
        percorso = os.path.join(client, g)
        if os.path.exists(percorso):
            f, voci, _ = r.tabella(percorso)
            archivi.append((f, voci))
    righe = ["# Project NT: luci delle mappe per il motore New. Generato da tools/projectnt/client/luci_mappe.py:",
             "# non modificarlo a mano.",
             "# P opzioni dx dy dz r g b raggio modello (punto nelle unita' del modello dal centro della base, y verso il",
             "#   basso; opzioni: 1 tremola, 2 solo di notte, 4 senza ombra, 8 lanterna di un lampione (luce e alone divisi fra le lanterne))  |  E effetto altezza r g b raggio tremola  |",
             "# S effetto altezza modello (luce della fiamma a quell'altezza sopra la base)  |",
             "# V texture del vetro di un lampione (si accende di notte)  |",
             "# L mappa x y z r g b raggio tremola (coordinate del mondo)"]
    vetri = set()
    for nome, (tipo, punti) in MODELLI.items():
        c, raggio, opzioni = TIPI[tipo]
        pts = punti_luce(archivi, nome, punti, lanterne=bool(opzioni & 2))
        if pts is None:
            print("modello non trovato o non letto:", nome)
            continue
        op = opzioni
        if punti == "auto" and (opzioni & 2) and len(pts) > 1:
            op |= 8  # lanterne di un lampione: la DLL divide luce e alone fra loro (13/12/2026, Simone: troppo luminoso)
        for dx, dy, dz in pts:
            print("%-36s %-11s (%6.1f, %6.1f, %6.1f)" % (nome, tipo, dx, -dy, dz))
            righe.append("P %d %.2f %.2f %.2f %s %d %s" % (op, dx, dy, dz, colore(c), raggio, nome))
        if opzioni & 2:  # lampioni solo di notte: le texture del vetro, da accendere
            for t in vetri_rsm(archivi, nome, pts):
                if t.lower() not in vetri:
                    vetri.add(t.lower())
                    print("  vetro:", t)
                    righe.append("V " + t)
    for eid, (altezza, c, raggio, tremola) in EFFETTI.items():
        righe.append("E %d %.1f %s %d %d" % (eid, altezza, colore(c), raggio, 1 if tremola else 0))
    for nome, (eid, altezza) in EFFETTI_SU_MODELLI.items():
        righe.append("S %d %.1f %s" % (eid, altezza, nome))
    for (mappa, nome), (eid, altezza) in EFFETTI_SU_MODELLI_MAPPA.items():
        righe.append("SM %s %d %.1f %s" % (mappa, eid, altezza, nome))
    for mappa, cx, cy, altezza, c, raggio, tremola in LUCI_A_MANO:
        gnd = cerca(archivi, "data" + SB + mappa + ".gnd")
        if gnd is None:
            print("mappa non trovata:", mappa)
            continue
        larghezza, lunghezza = struct.unpack("<ii", gnd[6:14])  # in quadrati del terreno: 2 celle ciascuno
        x = (cx - larghezza) * 5 + 2.5
        z = (cy - lunghezza) * 5 + 2.5
        righe.append("L %s %.1f %.1f %.1f %s %d %d" % (mappa, x, -altezza, z, colore(c), raggio, 1 if tremola else 0))
    uscita = os.path.join(client, "projectnt_luci.txt")
    with open(uscita, "wb") as f:
        f.write(("\r\n".join(righe) + "\r\n").encode("cp949"))
    print("scritto", uscita, "(%d righe)" % len(righe))
    return 0


if __name__ == "__main__":
    sys.exit(main())
