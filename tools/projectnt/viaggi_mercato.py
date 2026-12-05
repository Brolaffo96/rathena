# Project NT: viaggi del mercato (costo del "teletrasporto virtuale").
#
# Chi compra dal catalogo un negozio su un'altra mappa riceve gli oggetti per mail e paga quanto costerebbe andarci:
# il percorso piu' economico fra i warp (projectnt_mercato_fee_mappa zeny per ogni mappa attraversata, in
# conf/import/battle_conf.txt) e i teletrasporti delle Kafra o altri viaggi a pagamento (navi, dirigibile, NPC).
# Il map-server legge i warp da solo (gli NPC "warp" caricati); questo script scrive il resto in
# db/import/projectnt_viaggi.txt:
#   - i teletrasporti delle Kafra, letti da F_KafSet (npc/kafras/functions_kafras.txt);
#   - i viaggi in EXTRA qui sotto (scritti a mano: navi, NPC che portano nei dungeon, eccezioni del gruppo).
#
# Uso:
#   python tools/projectnt/viaggi_mercato.py            scrive db/import/projectnt_viaggi.txt
#   python tools/projectnt/viaggi_mercato.py --analisi  in piu': mappe non raggiungibili da Prontera, citta' piu'
#                                                       vicina di ogni mappa (stesso calcolo del server)
#   python tools/projectnt/viaggi_mercato.py --da prontera --a anthell02   percorso e costo fra due mappe
import heapq
import os
import re
import sys

RADICE = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
USCITA = os.path.join(RADICE, "db", "import", "projectnt_viaggi.txt")
FEE_MAPPA = 400  # come projectnt_mercato_fee_mappa (solo per --analisi e --da/--a)

# Nomi delle destinazioni delle Kafra (F_KafTele) -> mappa
KAFRA_DEST = {
    "Al De Baran": "aldebaran", "Alberta": "alberta", "Comodo": "comodo", "Comodo Pharos Beacon": "cmd_fild07",
    "Geffen": "geffen", "Izlude": "izlude", "Juno": "yuno", "Mjolnir Dead Pit": "mjolnir_02", "Morocc": "morocc",
    "Orc Dungeon": "gef_fild10", "Payon": "payon", "Prontera": "prontera", "Umbala": "umbala",
}

# Viaggi a pagamento o con NPC che non sono warp: (da, a, zeny, etichetta). L'etichetta si vede nel tooltip.
# Scorciatoie degli NPC delle quest da non contare (da, a): portano lontano solo dopo una quest.
VIETATI = {
    ("prontera", "mid_camp"), ("geffen", "morocc"), ("geffen", "moc_fild07"), ("pay_arche", "morocc"),
    ("pay_arche", "mjolnir_11"), ("yuno", "pay_dun03"),
}

# Zeny 0 = come una mappa attraversata (projectnt_mercato_fee_mappa).
EXTRA = [
    ("thor_v01", "thor_v01_hc", 0, "NPC"),   # Hardcore Guide (warp con variabili, lo script non lo vede)
    ("thor_v02", "thor_v02_hc", 0, "NPC"),
    ("thor_v03", "thor_v03_hc", 0, "NPC"),
    ("alde_dun03", "alde_dun04", 0, "NPC"),  # cancello della Clock Tower (funzione F_ClockTowerGate)
    ("hu_fild05", "abyss_01", 0, "NPC"),     # Abyss Lake (abyss_warper.txt, in una funzione)
]


def file_npc():
    """File degli NPC caricati dal map-server (Pre-Renewal), seguendo gli import delle conf."""
    visti, file = set(), []

    def leggi(conf):
        conf = os.path.normpath(os.path.join(RADICE, conf))
        if conf in visti or not os.path.exists(conf):
            return
        visti.add(conf)
        for riga in open(conf, encoding="latin-1"):
            riga = riga.split("//")[0].strip()
            m = re.match(r"(npc|import|delnpc):\s*(\S+)", riga)
            if not m:
                continue
            if m.group(1) == "import":
                leggi(m.group(2))
            elif m.group(1) == "npc":
                p = os.path.normpath(os.path.join(RADICE, m.group(2)))
                if p not in file:
                    file.append(p)
            else:
                p = os.path.normpath(os.path.join(RADICE, m.group(2)))
                if p in file:
                    file.remove(p)
    leggi("npc/pre-re/scripts_main.conf")
    return file


def warp_npc():
    """Archi mappa -> mappa dei warp (come li vede il server: NPC 'warp' e 'warp2')."""
    archi = set()
    for f in file_npc():
        if not os.path.exists(f):
            continue
        for riga in open(f, encoding="latin-1"):
            if riga.startswith("//"):
                continue
            parti = riga.rstrip("\r\n").split("\t")
            if len(parti) < 4 or not re.match(r"warp2?$", parti[1].split("(")[0]):
                continue
            da = parti[0].split(",")[0]
            dest = parti[3].split(",")
            if len(dest) >= 3 and dest[2] != da:
                archi.add((da, dest[2]))
    return archi


# File di NPC i cui warp non contano: teletrasportatori che portano ovunque (renderebbero tutto vicino), quest,
# istanze e cambi di classe (scorciatoie che un giocatore normale non ha). Le quest restano (molti ingressi dei
# dungeon sono li'): le loro scorciatoie sbagliate vanno in VIETATI.
ESCLUSI = ("warper", "kafras.txt", "functions_kafras.txt")
CARTELLE_ESCLUSE = ("instances", "jobs", "events", "battleground", "guild", "guild2", "test")


def warp_script():
    """Archi (da, a, zeny) degli NPC con uno script che contiene warp "mappa",x,y (navi, ingressi dei dungeon, ...).
    Zeny = il prezzo piu' basso che lo script toglie (Zeny -= N), 0 se gratis (conta come una mappa attraversata).
    Anche i duplicate."""
    archi, per_nome, duplicati = {}, {}, []

    def metti(da, a, z):
        if da != a and da != "-" and (da, a) not in VIETATI:
            archi[(da, a)] = min(archi.get((da, a), z), z)
    for f in file_npc():
        cartelle = os.path.relpath(f, RADICE).lower().split(os.sep)[:-1]
        if not os.path.exists(f) or any(e in os.path.basename(f).lower() for e in ESCLUSI)                 or any(c in CARTELLE_ESCLUSE for c in cartelle):
            continue
        mappa, nome, dest = None, None, set()
        for riga in open(f, encoding="latin-1"):
            parti = riga.rstrip("\r\n").split("\t")
            if mappa is None:
                if len(parti) >= 3 and parti[1] == "script" and ("," in parti[0] or parti[0] == "-"):
                    mappa = parti[0].split(",")[0]
                    nome = parti[2].split("::")[-1]
                    dest, prezzi = set(), []
                elif len(parti) >= 3 and parti[1].startswith("duplicate(") and "," in parti[0]:
                    duplicati.append((parti[0].split(",")[0], parti[1][10:].rstrip(")")))
                if mappa is None:
                    continue
            for d in re.findall(r'\bwarp\s+"(\w+)"\s*,', riga):
                dest.add(d)
            for p in re.findall(r"Zeny\s*-=\s*(\d+)|Zeny\s*,\s*Zeny\s*-\s*(\d+)", riga):
                prezzi.append(int(p[0] or p[1]))
            if riga.startswith("}"):
                z = min(prezzi) if prezzi else 0
                per_nome[nome] = (dest, z)
                for d in dest:
                    metti(mappa, d, z)
                mappa = None
    for m, sorgente in duplicati:
        dest, z = per_nome.get(sorgente, ((), 0))
        for d in dest:
            metti(m, d, z)
    return [(da, a, z) for (da, a), z in sorted(archi.items())]


def kafra():
    """Teletrasporti delle Kafra: (da, a, zeny), da F_KafSet."""
    testo = open(os.path.join(RADICE, "npc", "kafras", "functions_kafras.txt"), encoding="latin-1").read()
    corpo = testo[testo.index("function\tscript\tF_KafSet"):]
    archi = []
    for blocco in re.finditer(r'\.@map\$ == "(\w+)"\s*\)\s*\{(.*?)\}', corpo, re.S):
        da, dentro = blocco.group(1), blocco.group(2)
        dest = re.search(r"setarray @wrpD\$\[0\],(.*?);", dentro, re.S)
        prezzi = re.search(r"setarray @wrpP\[0\],(.*?);", dentro, re.S)
        if not dest or not prezzi:
            continue
        nomi = re.findall(r'"([^"]+)"', dest.group(1))
        costi = [int(x) for x in re.findall(r"\d+", prezzi.group(1))]
        for nome, costo in zip(nomi, costi):
            if nome in KAFRA_DEST and KAFRA_DEST[nome] != da:
                archi.append((da, KAFRA_DEST[nome], costo))
    return archi


def citta():
    """Mappe con il mapflag town."""
    out = set()
    for f in file_npc():
        if not os.path.exists(f):
            continue
        for riga in open(f, encoding="latin-1"):
            parti = riga.rstrip("\r\n").split("\t")
            if len(parti) >= 3 and parti[1] == "mapflag" and parti[2] == "town":
                out.add(parti[0])
    return out


def grafo():
    g = {}
    for da, a in warp_npc():
        g.setdefault(da, []).append((a, FEE_MAPPA, "walk"))
    for da, a, z in warp_script():
        g.setdefault(da, []).append((a, max(z, FEE_MAPPA), "NPC"))
    for da, a, z in kafra():
        g.setdefault(da, []).append((a, z, "Kafra"))
    for da, a, z, et in EXTRA:
        g.setdefault(da, []).append((a, max(z, FEE_MAPPA), et))
    return g


def dijkstra(g, sorgente):
    dist, prima = {sorgente: 0}, {}
    coda = [(0, sorgente)]
    while coda:
        d, m = heapq.heappop(coda)
        if d > dist.get(m, 1 << 60):
            continue
        for a, c, et in g.get(m, []):
            if d + c < dist.get(a, 1 << 60):
                dist[a] = d + c
                prima[a] = (m, c, et)
                heapq.heappush(coda, (d + c, a))
    return dist, prima


def scrivi():
    righe = [
        "// Project NT: viaggi a pagamento per il costo del mercato a distanza (Kafra, navi, NPC).",
        "// Generato da tools/projectnt/viaggi_mercato.py: non modificare a mano (cambia lo script e rilancialo).",
        "// I warp normali li legge il map-server da solo. Formato: da,a,zeny,etichetta",
    ]
    for da, a, z in warp_script():
        righe.append(f"{da},{a},{z},NPC")
    for da, a, z in kafra():
        righe.append(f"{da},{a},{z},Kafra")
    for da, a, z, et in EXTRA:
        righe.append(f"{da},{a},{z},{et}")
    with open(USCITA, "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(righe) + "\n")
    print(f"Scritto {USCITA}: {len(righe) - 3} viaggi")


def percorso(g, da, a):
    dist, prima = dijkstra(g, da)
    if a not in dist:
        print(f"{a} non si raggiunge da {da}")
        return
    passi, m = [], a
    while m != da:
        p, c, et = prima[m]
        passi.append((p, m, c, et))
        m = p
    for p, m, c, et in reversed(passi):
        print(f"  {p:>14} -> {m:<14} {c:>6} z  {et}")
    print(f"  totale {dist[a]} z")


def analisi(g):
    tutte = set(g) | {a for v in g.values() for a, _, _ in v}
    dist, _ = dijkstra(g, "prontera")
    fuori = sorted(m for m in tutte if m not in dist)
    print(f"Mappe nel grafo: {len(tutte)}; non raggiungibili da Prontera: {len(fuori)}")
    tc = citta()
    print("Citta' non raggiungibili:", ", ".join(m for m in fuori if m in tc) or "nessuna")
    print("Altre:", ", ".join(m for m in fuori if m not in tc))


if __name__ == "__main__":
    scrivi()
    if "--analisi" in sys.argv or "--da" in sys.argv:
        g = grafo()
        if "--analisi" in sys.argv:
            analisi(g)
        if "--da" in sys.argv:
            percorso(g, sys.argv[sys.argv.index("--da") + 1], sys.argv[sys.argv.index("--a") + 1])
