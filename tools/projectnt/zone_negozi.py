"""Zone senza negozi nelle citta' (mercato di Project NT).

Decisione di Simone (03/12/2026): nelle citta' le strade principali e le strade bianche lastricate come loro (piazze
comprese) sono vietate ai negozi, il resto e' libero. Le zone le disegna Simone con l'editor:

    python tools/projectnt/zone_negozi.py --editor
        crea C:/ProjectNT/EditorZone/editor_zone.html: tutte le citta' con la minimappa del client, NPC e warp.
        Si apre col browser, si colorano le celle vietate (pennello, gomma, rettangolo) e "Salva" scarica
        zone_negozi.json, da mettere in tools/projectnt/ (sostituendo quello vecchio).
        La pagina contiene le minimappe di Gravity: resta fuori da Git.
    python tools/projectnt/zone_negozi.py
        legge tools/projectnt/zone_negozi.json e scrive npc/custom/projectnt/zone_negozi.txt (setcell
        CELL_NOVENDING). Poi @reloadscript (o riavvio) sul server.
    python tools/projectnt/zone_negozi.py --disegna DIR
        anche DIR/<citta>.png con le zone in rosso sulla minimappa, per un controllo veloce.

Le citta' che nel json non ci sono ancora partono da una proposta: i rettangoli e le diagonali in STRADE e le celle
intorno ai warp (entrate della citta' RAGGIO_ENTRATA, porte delle case RAGGIO_PORTA).
Contano solo le celle camminabili. Gli NPC (anche i warp e i negozi dei cloni) sono protetti anche dal server:
nessun negozio a meno di min_npc_vendchat_distance celle (3, conf/battle/player.conf); l'editor li mostra.
"""
import base64
import io
import json
import re
import struct
import sys
import zlib
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
USCITA = RADICE / "npc/custom/projectnt/zone_negozi.txt"
ZONE_JSON = Path(__file__).resolve().parent / "zone_negozi.json"
MODELLO_EDITOR = Path(__file__).resolve().parent / "zone_negozi_editor.html"
EDITOR = Path("C:/ProjectNT/EditorZone/editor_zone.html")
CLIENT_GRF = ["C:/ProjectNT/Client2022/data.grf", "C:/ProjectNT/Client2022/rdata.grf"]

CITTA = ["prontera", "izlude", "geffen", "payon", "morocc", "alberta", "aldebaran", "comodo", "yuno",
         "lighthalzen", "einbroch", "einbech", "hugel", "rachel", "veins", "umbala", "xmas", "amatsu",
         "gonryun", "louyang", "ayothaya", "moscovia", "brasilis", "niflheim", "manuk", "splendide"]
DISTANZA_NPC = 3     # min_npc_vendchat_distance del server (solo per mostrarla nell'editor)
RAGGIO_ENTRATA = 5   # proposta: intorno ai warp delle entrate
RAGGIO_PORTA = 2     # proposta: intorno alle porte delle case

# Proposta iniziale (solo per le citta' non ancora nel json): rettangoli (x1, y1, x2, y2) e diagonali
# (x1, y1, x2, y2, mezza_larghezza).
STRADE = {
    "prontera": [
        (147, 15, 166, 345), (15, 194, 297, 209), (133, 180, 180, 228),
        (67, 145, 79, 268), (234, 145, 246, 268), (95, 112, 215, 127),
        (72, 147, 100, 119, 5), (212, 120, 240, 150, 5), (75, 264, 100, 288, 5), (240, 264, 214, 288, 5),
        (45, 345, 97, 292, 5), (200, 288, 250, 334, 5), (30, 172, 68, 148, 3), (100, 112, 65, 92, 4),
        (215, 115, 240, 98, 4), (232, 38, 244, 100),
    ],
}

CAMMINABILE = (0, 3)  # tipi di cella del .gat: 0 terra, 3 acqua bassa


def leggi_cache():
    r = {}
    # db/pre-re per ultima: Prontera, Izlude, Morroc e Alberta Pre-Renewal
    for p in (RADICE / "db/map_cache.dat", RADICE / "db/pre-re/map_cache.dat"):
        d = p.read_bytes()
        n = struct.unpack_from("<IH", d, 0)[1]
        o = 8
        for _ in range(n):
            nome = d[o:o + 12].split(b"\0")[0].decode()
            xs, ys, ln = struct.unpack_from("<hhi", d, o + 12)
            o += 20
            r[nome] = (xs, ys, zlib.decompress(d[o:o + ln]))
            o += ln
    return r


def leggi_npc():
    """mappa -> (warp [(x, y, mezzo_x, mezzo_y, dest)], npc [(x, y, nome)]) dai file NPC Pre-Renewal."""
    rx = re.compile(r"^([a-z0-9_@]+),(\d+),(\d+)(?:,\d+)?\t(warp2?|script|shop|cashshop|itemshop|pointshop|"
                    r"marketshop|duplicate\([^)]*\))\t([^\t]+)\t(.*)$")
    warp, npc = {}, {}
    for f in (RADICE / "npc").rglob("*.txt"):
        if f.relative_to(RADICE / "npc").parts[0] == "re":
            continue
        for riga in f.read_text(encoding="latin-1").splitlines():
            m = rx.match(riga)
            if not m:
                continue
            mappa, x, y, tipo, nome, resto = m.group(1), int(m.group(2)), int(m.group(3)), m.group(4), m.group(5), m.group(6)
            if tipo.startswith("warp"):
                w = re.match(r"(\d+),(\d+),([a-z0-9_@]+),", resto)
                if w:
                    warp.setdefault(mappa, set()).add((x, y, int(w.group(1)), int(w.group(2)), w.group(3)))
            else:
                if resto.startswith("-1") or resto.startswith("111,") or resto.startswith("139,"):
                    continue  # NPC invisibili: il server non li conta
                npc.setdefault(mappa, set()).add((x, y, nome.split("::")[0][:30]))
    return warp, npc


def e_interno(dest):
    return "_in" in dest or dest.startswith("in_")


def proposta(citta, xs, ys, ok, warp):
    """Celle vietate proposte (per le citta' che Simone non ha ancora disegnato)."""
    vietate = set()

    def rett(x1, y1, x2, y2):
        for y in range(max(y1, 0), min(y2, ys - 1) + 1):
            for x in range(max(x1, 0), min(x2, xs - 1) + 1):
                if ok[y * xs + x]:
                    vietate.add((x, y))

    def diagonale(x1, y1, x2, y2, m):
        dx, dy = x2 - x1, y2 - y1
        n2 = dx * dx + dy * dy or 1
        for y in range(max(min(y1, y2) - m, 0), min(max(y1, y2) + m, ys - 1) + 1):
            for x in range(max(min(x1, x2) - m, 0), min(max(x1, x2) + m, xs - 1) + 1):
                k = max(0.0, min(1.0, ((x - x1) * dx + (y - y1) * dy) / n2))
                if (x - x1 - k * dx) ** 2 + (y - y1 - k * dy) ** 2 <= m * m + 0.5 and ok[y * xs + x]:
                    vietate.add((x, y))

    for r in STRADE.get(citta, ()):
        (rett if len(r) == 4 else diagonale)(*r)
    for (x, y, mx, my, dest) in warp.get(citta, ()):
        r = (RAGGIO_PORTA if e_interno(dest) else RAGGIO_ENTRATA) + max(mx, my)
        rett(x - r, y - r, x + r, y + r)
    return vietate


def rettangoli(vietate):
    """Celle -> rettangoli [x1, y1, x2, y2] (righe orizzontali unite in verticale quando sono uguali)."""
    righe = {}
    for (x, y) in sorted(vietate, key=lambda c: (c[1], c[0])):
        r = righe.setdefault(y, [])
        if r and r[-1][1] == x - 1:
            r[-1][1] = x
        else:
            r.append([x, x])
    aperti, fatti = {}, []
    for y in sorted(righe):
        nuovi = {}
        for x1, x2 in righe[y]:
            k = (x1, x2)
            if k in aperti and aperti[k][3] == y - 1:
                r = aperti.pop(k)
                r[3] = y
                nuovi[k] = r
            else:
                nuovi[k] = [x1, y, x2, y]
        fatti.extend(aperti.values())
        aperti = nuovi
    fatti.extend(aperti.values())
    return sorted(fatti, key=lambda r: (r[1], r[0]))


def leggi_json():
    if not ZONE_JSON.exists():
        return {}
    return json.loads(ZONE_JSON.read_text(encoding="utf-8")).get("citta", {})


def zone_di(citta, xs, ys, ok, warp, salvate):
    """Celle vietate della citta': quelle disegnate (json) o la proposta."""
    if citta in salvate:
        return {(x, y) for (x1, y1, x2, y2) in salvate[citta]
                for y in range(y1, y2 + 1) for x in range(x1, x2 + 1)
                if 0 <= x < xs and 0 <= y < ys and ok[y * xs + x]}
    return proposta(citta, xs, ys, ok, warp)


def minimappa(citta):
    """Minimappa del client (data\\texture\\유저인터페이스\\map\\<citta>.bmp), None se non c'e'."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import crea_patch_client
    from PIL import Image
    B = "\\"
    nome = "data" + B + "texture" + B + "유저인터페이스" + B + "map" + B + citta + ".bmp"
    for grf in CLIENT_GRF:
        if not Path(grf).exists():
            continue
        try:
            return Image.open(io.BytesIO(crea_patch_client.leggi_grf(grf, nome))).convert("RGB")
        except SystemExit:
            continue
    return None


def ritaglio(citta, xs, ys):
    """La parte della minimappa che copre la mappa (il client la centra in un quadrato)."""
    im = minimappa(citta)
    if im is None:
        return None
    L = im.size[0]
    S = L / max(xs, ys)
    ox, oy = (L - xs * S) / 2, (L - ys * S) / 2
    return im.crop((round(ox), round(oy), round(ox + xs * S), round(oy + ys * S)))


def disegna(citta, xs, ys, vietate, cartella):
    from PIL import Image, ImageDraw
    K = 3
    sfondo = ritaglio(citta, xs, ys)
    img = (sfondo.resize((xs * K, ys * K)) if sfondo else Image.new("RGB", (xs * K, ys * K))).convert("RGBA")
    strato = Image.new("RGBA", img.size, (0, 0, 0, 0))
    dr = ImageDraw.Draw(strato)
    for (x, y) in vietate:
        dr.rectangle([x * K, (ys - 1 - y) * K, x * K + K - 1, (ys - 1 - y) * K + K - 1], fill=(255, 0, 0, 110))
    Image.alpha_composite(img, strato).convert("RGB").save(Path(cartella) / f"{citta}.png")


def crea_editor(cache, warp, npc, salvate):
    dati = {}
    for citta in CITTA:
        if citta not in cache:
            print("mappa non trovata:", citta)
            continue
        xs, ys, celle = cache[citta]
        ok = [c in CAMMINABILE for c in celle]
        bit = bytearray((xs * ys + 7) // 8)
        for i, v in enumerate(ok):
            if v:
                bit[i >> 3] |= 1 << (i & 7)
        img = ritaglio(citta, xs, ys)
        png = ""
        if img is not None:
            buf = io.BytesIO()
            img.save(buf, "PNG")
            png = base64.b64encode(buf.getvalue()).decode()
        dati[citta] = {
            "w": xs, "h": ys, "cammina": base64.b64encode(bytes(bit)).decode(), "mappa": png,
            "npc": sorted([x, y, n] for (x, y, n) in npc.get(citta, ())),
            "warp": sorted([x, y, mx, my, d] for (x, y, mx, my, d) in warp.get(citta, ())),
            "zone": rettangoli(zone_di(citta, xs, ys, ok, warp, salvate)),
            "salvata": citta in salvate,
        }
        print(f"{citta}: {'disegnata' if citta in salvate else 'proposta'}, minimappa {'si' if png else 'no'}")
    testo = MODELLO_EDITOR.read_text(encoding="utf-8")
    testo = testo.replace("/*DATI*/null", json.dumps(dati, ensure_ascii=False))
    testo = testo.replace("/*DISTANZA_NPC*/3", str(DISTANZA_NPC))
    EDITOR.parent.mkdir(parents=True, exist_ok=True)
    EDITOR.write_text(testo, encoding="utf-8")
    print("Editor:", EDITOR)


def main():
    cache = leggi_cache()
    warp, npc = leggi_npc()
    salvate = leggi_json()
    if "--editor" in sys.argv:
        crea_editor(cache, warp, npc, salvate)
        return
    cartella = sys.argv[sys.argv.index("--disegna") + 1] if "--disegna" in sys.argv else None
    righe = []
    for citta in CITTA:
        if citta not in salvate:
            continue  # sul server solo le citta' disegnate (e approvate) da Simone
        xs, ys, celle = cache[citta]
        ok = [c in CAMMINABILE for c in celle]
        vietate = zone_di(citta, xs, ys, ok, warp, salvate)
        rett = rettangoli(vietate)
        print(f"{citta}: {len(vietate)} celle vietate su {sum(ok)} ({100 * len(vietate) // max(sum(ok), 1)}%), "
              f"{len(rett)} rettangoli")
        righe.append(f"\t// {citta}")
        righe += [f'\tsetcell "{citta}",{r[0]},{r[1]},{r[2]},{r[3]},CELL_NOVENDING,true;' for r in rett]
        if cartella:
            disegna(citta, xs, ys, vietate, cartella)
    testo = ("//===== Project NT ===========================================\n"
             "//= Zone senza negozi nelle citta' (strade principali e strade bianche, piazze, entrate)\n"
             "//= FILE GENERATO da tools/projectnt/zone_negozi.py (zone disegnate con l'editor in\n"
             "//= tools/projectnt/zone_negozi.json): non modificarlo a mano.\n"
             "//============================================================\n"
             "-\tscript\tPNT_ZoneNegozi\t-1,{\n"
             "OnInit:\n" + "\n".join(righe) + "\n\tend;\n}\n")
    USCITA.write_text(testo, encoding="utf-8", newline="\n")
    print("Scritto", USCITA, f"({len(salvate)} citta')")


if __name__ == "__main__":
    main()
