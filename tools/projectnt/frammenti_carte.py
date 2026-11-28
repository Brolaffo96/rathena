"""Project NT: frammenti delle carte degli MVP e dei miniboss (Progetti futuri, punto 9).

Uso, dalla cartella principale del repository:
    python tools/projectnt/frammenti_carte.py
Scrive i file del server:
    db/import/item_db_frammenti.yml        i frammenti (ID 491000 + numero della carta, beam dorato)
    npc/custom/projectnt/frammenti.txt     il drop alla morte del mostro (DROP_RATE)
La fusione dei frammenti nella carta la fa il Card Researcher (npc/custom/projectnt/evolutore.txt,
generato da carte_evolved.py con i dati di qui). Il client (nome, descrizione, sprite) lo fa
crea_patch_client.py con voci_client() e grafica().

Quali carte: quelle che cadono dagli MVP e dai mostri di classe Boss (miniboss) del database
Pre-Renewal, una volta sola per carta. Regole provvisorie per la prova (Simone, 28/11/2026):
drop del 10%, fusione con FUSIONE (copie e zeny); i frammenti si scambiano.
Il frammento cade a terra dove muore il mostro (con lo script, perche' molti MVP hanno gia'
tutti e 10 gli spazi dei drop occupati).
"""
import re
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
ID_BASE = 491000 - 4000      # Osiris Card (4144) -> Osiris Card Fragment (491144)
DROP_RATE = 1000             # su 10000 (1000 = 10%)
FUSIONE = (10, 10_000_000)   # frammenti consumati e zeny per una carta
RISORSA = "pnt_card_fragment"  # nome dello sprite nel client (grafica())


def _blocchi(testo):
    return re.split(r"\n(?=  - Id: )", testo.replace("\r\n", "\n"))


def lista():
    """Carte degli MVP e dei miniboss: [{id, aegis, nome, fr_id, fr_aegis, fr_nome, mob: [id]}]."""
    carte = {}
    for f in ["item_db_etc.yml"]:
        t = (RADICE / "db/pre-re" / f).read_text(encoding="utf-8")
        for i, a, n in re.findall(r"  - Id: (\d+)\n    AegisName: (\S+)\n    Name: (.+)\n    Type: Card\n", t):
            carte[a] = (int(i), n.strip())
    out = {}
    for b in _blocchi((RADICE / "db/pre-re/mob_db.yml").read_text(encoding="utf-8")):
        m = re.match(r"  - Id: (\d+)\n", b)
        if not m or not ("Class: Boss" in b or "MvpExp:" in b or "MvpDrops:" in b):
            continue
        carta = next((a for a in re.findall(r"- Item: (\S+)", b) if a in carte), None)
        if not carta:
            continue
        cid, nome = carte[carta]
        c = out.setdefault(cid, {"id": cid, "aegis": carta, "nome": nome, "fr_id": ID_BASE + cid,
                                 "fr_aegis": "Fragment_" + carta, "fr_nome": nome + " Fragment", "mob": []})
        c["mob"].append(int(m.group(1)))
    return sorted(out.values(), key=lambda c: c["id"])


def item_db(fr):
    out = ["# Generato da tools/projectnt/frammenti_carte.py: non modificarlo a mano.\n",
           "Header:\n  Type: ITEM_DB\n  Version: 3\n\nBody:\n"]
    for c in fr:
        out.append(f"  - Id: {c['fr_id']}\n    AegisName: {c['fr_aegis']}\n    Name: {c['fr_nome']}\n"
                   f"    Type: Etc\n    Buy: 2\n    Weight: 1\n    Flags:\n      DropEffect: YELLOW_PILLAR\n")
    return "".join(out)


NPC = r"""//===== Project NT ===========================================
//= Frammenti delle carte: drop alla morte degli MVP e dei miniboss.
//= Generato da tools/projectnt/frammenti_carte.py: probabilita' e mostri si cambiano li'.
//= Il frammento cade a terra dove e' morto il mostro, con il beam dorato.
//= La fusione la fa il Card Researcher (evolutore.txt).
//============================================================
-	script	ProjectNT_Frammenti	-1,{
OnNPCKillEvent:
	.@i = inarray(.mob, killedrid);
	if (.@i < 0 || rand(10000) >= .rate)
		end;
	getunitdata killedgid, .@u;
	makeitem .frammento[.@i], 1, "this", .@u[UMOB_X], .@u[UMOB_Y], 1;
	end;

OnInit:
	.rate = @@RATE@@;
@@DATI@@
	end;
}
"""


def npc(fr):
    coppie = [(m, c["fr_id"]) for c in fr for m in c["mob"]]
    righe = []
    for k in range(0, len(coppie), 10):
        pezzo = coppie[k:k + 10]
        righe.append(f"\tsetarray .mob[{k}], " + ", ".join(str(m) for m, _ in pezzo) + ";")
        righe.append(f"\tsetarray .frammento[{k}], " + ", ".join(str(f) for _, f in pezzo) + ";")
    return NPC.replace("@@RATE@@", str(DROP_RATE)).replace("@@DATI@@", "\n".join(righe))


def dati_npc(fr):
    """Righe per l'OnInit del Card Researcher (carte_evolved.py): frammento, carta e ricetta."""
    righe = [f"\t.fn = {FUSIONE[0]}; .fz = {FUSIONE[1]};"]
    for k in range(0, len(fr), 10):
        pezzo = fr[k:k + 10]
        righe.append(f"\tsetarray .fr[{k}], " + ", ".join(str(c["fr_id"]) for c in pezzo) + ";")
        righe.append(f"\tsetarray .fc[{k}], " + ", ".join(str(c["id"]) for c in pezzo) + ";")
    return "\n".join(righe)


def voci_client(fr, nomi_client):
    """Voci per tbl_custom di itemInfo_C.lua. nomi_client: id della carta -> nome nella traduzione."""
    out = []
    for c in fr:
        nome = nomi_client.get(c["id"]) or c["nome"]
        fr_nome = nome + " Fragment"
        righe = [f"A fragment of the ^0000FF{nome}^000000.",
                 f"Bring {FUSIONE[0]} fragments and {FUSIONE[1]:,} zeny to the",
                 "^008800Card Researcher^000000 in Prontera to fuse them into the card.",
                 "Weight:^009900 0.1^000000"]
        descr = ",\n".join('\t\t\t"' + r.replace('"', '\\"') + '"' for r in righe)
        out.append(f'\t[{c["fr_id"]}] = {{\n\t\tunidentifiedDisplayName = "{fr_nome}",\n'
                   f'\t\tunidentifiedResourceName = "{RISORSA}",\n\t\tunidentifiedDescriptionName = {{ "..." }},\n'
                   f'\t\tidentifiedDisplayName = "{fr_nome}",\n\t\tidentifiedResourceName = "{RISORSA}",\n'
                   f'\t\tidentifiedDescriptionName = {{\n{descr}\n\t\t}},\n'
                   f'\t\tslotCount = 0,\n\t\tClassNum = 0,\n\t\tcostume = false\n\t}},\n')
    return "".join(out).encode("ascii")


# ---------------------------------------------------------------- grafica del frammento
CARTA = "이름없는카드"  # risorsa della carta nel client (dati kRO)


def _tieni(u, v):
    """Forma del frammento: la parte alta della carta, strappata di traverso con un bordo a denti."""
    dente = 0.07 * abs((u * 6) % 2 - 1) - 0.035
    return v < 0.62 - 0.18 * u + dente


def _oro(r, g, b):
    l = 0.3 * r + 0.59 * g + 0.11 * b
    return (min(255, int(55 + l * 0.85)), min(255, int(38 + l * 0.72)), min(255, int(8 + l * 0.32)))


def _bmp(dati, sfondo):
    """Ritaglia e colora d'oro una bitmap della carta. sfondo: colore dei pixel tolti."""
    import io
    from PIL import Image
    im = Image.open(io.BytesIO(dati)).convert("RGB")
    w, h = im.size
    px = im.load()
    trasparenti = {(255, 0, 255), (255, 255, 255)}
    xs = [x for x in range(w) for y in range(h) if px[x, y] not in trasparenti]
    ys = [y for y in range(h) for x in range(w) if px[x, y] not in trasparenti]
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    for y in range(h):
        for x in range(w):
            if px[x, y] in trasparenti:
                continue
            u, v = (x - x0) / max(1, x1 - x0), (y - y0) / max(1, y1 - y0)
            px[x, y] = _oro(*px[x, y]) if _tieni(u, v) else sfondo
    out = io.BytesIO()
    im.save(out, "BMP")
    return out.getvalue()


def _spr(dati):
    """Stessa cosa sullo sprite a terra (.spr 2.1, immagini a palette con compressione RLE)."""
    import struct
    assert dati[:2] == b"SP" and dati[2] == 1 and dati[3] == 2, "versione .spr inattesa"
    n_pal, n_rgba = struct.unpack("<HH", dati[4:8])
    p, immagini = 8, []
    for _ in range(n_pal):
        w, h, n = struct.unpack("<HHH", dati[p:p + 6])
        rle, p = dati[p + 6:p + 6 + n], p + 6 + n
        pix, i = bytearray(), 0
        while i < len(rle):
            if rle[i] == 0:
                pix += bytes(rle[i + 1]); i += 2
            else:
                pix.append(rle[i]); i += 1
        immagini.append((w, h, pix[:w * h]))
    resto, palette = dati[p:-1024], bytearray(dati[-1024:])
    for k in range(1, 256):  # l'indice 0 e' il trasparente
        palette[k * 4:k * 4 + 3] = bytes(_oro(*palette[k * 4:k * 4 + 3]))
    out = bytearray(dati[:8])
    for w, h, pix in immagini:
        pieni = [(x, y) for y in range(h) for x in range(w) if pix[y * w + x]]
        x0, x1 = min(x for x, _ in pieni), max(x for x, _ in pieni)
        y0, y1 = min(y for _, y in pieni), max(y for _, y in pieni)
        for x, y in pieni:
            if not _tieni((x - x0) / max(1, x1 - x0), (y - y0) / max(1, y1 - y0)):
                pix[y * w + x] = 0
        rle, i = bytearray(), 0
        while i < len(pix):
            if pix[i] == 0:
                j = i
                while j < len(pix) and pix[j] == 0 and j - i < 255:
                    j += 1
                rle += bytes([0, j - i]); i = j
            else:
                rle.append(pix[i]); i += 1
        out += struct.pack("<HHH", w, h, len(rle)) + rle
    assert n_rgba == 0 or resto, "immagini RGBA non gestite"
    return bytes(out + resto + palette)


def grafica(leggi_grf, dati_grf):
    """File del frammento per projectnt.grf, fatti dalla carta del client: sprite a terra, icona, immagine grande."""
    spr = f"data\\sprite\\아이템\\{CARTA}"
    ui = "data\\texture\\유저인터페이스\\"
    return {
        f"data\\sprite\\아이템\\{RISORSA}.spr": _spr(leggi_grf(dati_grf, spr + ".spr")),
        f"data\\sprite\\아이템\\{RISORSA}.act": leggi_grf(dati_grf, spr + ".act"),
        f"{ui}item\\{RISORSA}.bmp": _bmp(leggi_grf(dati_grf, f"{ui}item\\{CARTA}.bmp"), (255, 0, 255)),
        f"{ui}collection\\{RISORSA}.bmp": _bmp(leggi_grf(dati_grf, f"{ui}collection\\{CARTA}.bmp"), (255, 255, 255)),
    }


def main():
    fr = lista()
    for f, testo in [("db/import/item_db_frammenti.yml", item_db(fr)), ("npc/custom/projectnt/frammenti.txt", npc(fr))]:
        (RADICE / f).write_bytes(testo.replace("\n", "\r\n").encode("utf-8"))
        print(f"scritto {f}")
    print(f"{len(fr)} frammenti, {sum(len(c['mob']) for c in fr)} mostri")


if __name__ == "__main__":
    main()
