"""Texture delle celle del mercato (celle verdi/rosse disegnate dalla DLL, tools/projectnt/dll/celle.cpp).

Uso:
    python tools/projectnt/client/texture_celle.py [CARTELLA_RISORSE]   (predefinita: C:/ProjectNT/risorse)

Scrive CARTELLA_RISORSE/data/texture/projectnt/cella.tga: una piastrella bianca, piena ma trasparente, con un bordo
sottile pieno e gli angoli arrotondati. Il colore lo mette la DLL (colore dei vertici, da projectnt.ini): il bianco
della texture diventa verde o rosso, e la trasparenza finale e' quella della texture per quella del colore.
Poi crea_patch_client.py ... --extra C:/ProjectNT/risorse la mette in projectnt.grf (data\\texture\\projectnt\\cella.tga).
"""
import struct
import sys
from pathlib import Path

LATO = 64          # pixel della texture
BORDO = 4          # spessore del bordo (pixel)
MARGINE = 2        # spazio trasparente fra una cella e l'altra (pixel, per lato)
RAGGIO = 8         # angoli arrotondati (pixel)
ALFA_PIENO = 110   # trasparenza dell'interno (0-255)
ALFA_BORDO = 255   # trasparenza del bordo


def alfa(x, y):
    """Trasparenza del pixel (x, y): 0 fuori dalla piastrella, ALFA_BORDO sul bordo, ALFA_PIENO dentro."""
    a, b = MARGINE, LATO - 1 - MARGINE  # piastrella da a a b (compresi)
    if not (a <= x <= b and a <= y <= b):
        return 0
    # distanza dal bordo della piastrella con gli angoli arrotondati
    cx = min(max(x, a + RAGGIO), b - RAGGIO)
    cy = min(max(y, a + RAGGIO), b - RAGGIO)
    d_angolo = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5
    if d_angolo > RAGGIO:
        return 0
    if (x - cx) or (y - cy):
        dentro = RAGGIO - d_angolo           # negli angoli
    else:
        dentro = min(x - a, b - x, y - a, b - y)
    if dentro < BORDO:
        return ALFA_BORDO
    return ALFA_PIENO


def tga():
    testa = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, LATO, LATO, 32, 8)  # 32 bit, 8 bit di alfa
    pixel = bytearray()
    for y in range(LATO):          # le righe del TGA partono dal basso (la piastrella e' simmetrica)
        for x in range(LATO):
            pixel += bytes((255, 255, 255, alfa(x, y)))  # B, G, R, A
    return testa + bytes(pixel)


def main():
    risorse = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("C:/ProjectNT/risorse")
    dest = risorse / "data" / "texture" / "projectnt" / "cella.tga"
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(tga())
    print(f"scritta {dest}")


if __name__ == "__main__":
    main()
