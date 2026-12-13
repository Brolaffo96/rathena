"""Project NT: immagini del pulsante "Project NT Settings" nel menu di ESC (Game Options).

    python pulsante_esc.py C:/ProjectNT/Client2022_Dev C:/ProjectNT/risorse

I pulsanti del menu di ESC sono immagini con il testo dentro (esc_001a/b/c.bmp di traduzione.grf: normale, mouse sopra,
premuto). Qui si parte da "Game Settings": si cancella il testo ripetendo una colonna senza scritte e si scrive il
nostro con lo stesso carattere (Tahoma 12 px senza sfumature, colore 49,49,49, partenza a y 2: "Game Settings" rifatto
cosi' ha gli stessi pixel neri dell'originale; ombra morbida = media dei 3x3 pixel del testo spostati di 0-2 in basso a
destra, che scurisce lo sfondo fino al 30% (normale) o 38% (sopra, premuto); premuto = testo 1 px in basso a destra),
misurato sulle immagini originali il 13/12/2026.
Scrive <risorse>/data/texture/유저인터페이스/esc_pnt{a,b,c}.bmp (poi crea_patch_client.py le mette in projectnt.grf).
La DLL (menu_esc.cpp) aggiunge il pulsante sotto Game Settings.
"""
import io
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rsw_luci as r  # noqa: E402

SB = chr(92)
CARTELLA = "data" + SB + "texture" + SB + "유저인터페이스" + SB
TESTO = "Project NT Settings"
COLORE = (49, 49, 49)
OMBRA = {"a": 0.30, "b": 0.38, "c": 0.38}
FONT = "C:/Windows/Fonts/tahoma.ttf"
DIM = 12
COLONNA = 10  # colonna senza scritte da cui si ricostruisce lo sfondo
BORDO = 6     # pixel a sinistra e a destra che restano quelli originali


def pulsante(base, testo, stato):
    w, h = base.size
    im = base.copy()
    for x in range(BORDO, w - BORDO):
        for y in range(h):
            im.putpixel((x, y), base.getpixel((COLONNA, y)))
    sfondo = im.copy()
    f = ImageFont.truetype(FONT, DIM)
    maschera = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(maschera)
    d.fontmode = "1"
    bb = d.textbbox((0, 0), testo, font=f)
    spinto = 1 if stato == "c" else 0
    # "Game Settings" (78 px) sta a x 73 su 221: centrato + 2
    x0 = (w - (bb[2] - bb[0])) // 2 + 2 - bb[0] + spinto
    d.text((x0, 2 + spinto), testo, font=f, fill=255)
    testo_px = {(x, y) for x in range(w) for y in range(h) if maschera.getpixel((x, y))}
    for x in range(BORDO, w - BORDO):
        for y in range(1, h - 1):
            if (x, y) in testo_px:
                im.putpixel((x, y), COLORE)
                continue
            b = sum((x - i, y - j) in testo_px for i in (0, 1, 2) for j in (0, 1, 2)) / 9.0
            if b > 0:
                im.putpixel((x, y), tuple(int(round(v * (1 - OMBRA[stato] * b))) for v in sfondo.getpixel((x, y))))
    return im


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    client, risorse = sys.argv[1], sys.argv[2]
    f, voci, _ = r.tabella(os.path.join(client, "traduzione.grf"))
    uscita = os.path.join(risorse, "data", "texture", "유저인터페이스")
    os.makedirs(uscita, exist_ok=True)
    for s in "abc":
        nome = CARTELLA + "esc_001" + s + ".bmp"
        base = Image.open(io.BytesIO(r.leggi(f, voci[nome]))).convert("RGB")
        im = pulsante(base, TESTO, s)
        percorso = os.path.join(uscita, "esc_pnt" + s + ".bmp")
        im.save(percorso)
        print("scritto", percorso)
    return 0


if __name__ == "__main__":
    sys.exit(main())
