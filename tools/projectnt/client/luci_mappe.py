"""Project NT: luci delle mappe, passo C (motore New, vedi note_luci.md).

    python luci_mappe.py C:/ProjectNT/Client2022_Dev

Scrive projectnt_luci.txt nella cartella del client: la DLL (motore_luci.cpp) lo legge all'avvio e, quando entra in
una mappa, accende una luce
- su ogni modello delle tabella MODELLI (lampioni, lanterne: le citta' classiche non hanno luci nell'RSW); i lampioni
  delle citta' solo di notte;
- su ogni effetto della tabella EFFETTI (fiamme di bracieri e torce);
- nei punti di LUCI_A_MANO (mappa, cella x, cella y).
L'altezza della luce sopra la base del modello si calcola qui dal modello (RSM nei GRF del client): frazione
dell'altezza del modello. Il file e' in cp949 come i nomi dei modelli negli RSW.
Da rilanciare quando si cambiano le tabelle (e da distribuire col patcher insieme alla DLL).
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rsw_luci as r  # noqa: E402

SB = chr(92)

# colori (0-1) e raggi (unita': una cella = 5)
CALDA = (0.85, 0.62, 0.35)      # lampioni a olio / candele
FREDDA = (0.45, 0.70, 1.00)     # luci spettrali (Niflheim)
ELETTRICA = (0.95, 0.85, 0.65)  # Einbroch, Rachel

# modello: (frazione dell'altezza, colore, raggio, tremola, solo di notte)
# solo di notte = lampioni delle citta' (riga N): il motore li accende quando il server manda la notte; gli altri
# (lanterne, lampade delle miniere, luci spettrali) restano sempre accesi (riga M)
MODELLI = {
    "프론테라" + SB + "휘장가로등.rsm": (0.90, CALDA, 80, False, True),      # Prontera, Izlude: lampione con stendardo
    "외부소품" + SB + "가로등01.rsm": (0.92, CALDA, 80, False, True),        # Geffen, Alberta, Aldebaran, ...
    "글래스트" + SB + "글래스트_외부등.rsm": (0.50, CALDA, 70, True, False),  # Glast Heim: lanterne sui muri
    "아인브로크" + SB + "가로등.rsm": (0.90, ELETTRICA, 85, False, True),    # Einbroch, Einbech
    "니플헤임" + SB + "니플헤임-가로등.rsm": (0.90, FREDDA, 75, True, False), # Niflheim
    "라헬" + SB + "가로등.rsm": (0.90, ELETTRICA, 80, False, True),          # Rachel
    "해변마을" + SB + "해변가_등1.rsm": (0.60, CALDA, 60, True, False),       # Comodo, Amatsu: lanterne
    "내부소품" + SB + "페이욘등.rsm": (0.60, CALDA, 60, True, False),         # lanterne di Payon (interni)
    "외부소품" + SB + "광산_램프.rsm": (0.70, CALDA, 60, True, False),        # lampade delle miniere
}

# effetto dell'RSW: (altezza sopra l'effetto, colore, raggio, tremola)
FUOCO = (1.0, 0.55, 0.22)
EFFETTI = {
    47: (8, FUOCO, 75, True),   # fiamma di bracieri e torce
    690: (8, FUOCO, 70, True),  # fiamma delle torce piu' nuove (torri, prigione di Prontera)
}

# fiamma (effetto) che sta proprio sopra un modello (stessa x e z nell'RSW): la luce e' a "altezza" sopra l'effetto invece
# che a quella di EFFETTI. modello: (effetto, altezza)
EFFETTI_SU_MODELLI = {
    # bracieri a gabbia delle fogne di Prontera (alti 20, la fiamma e' a 8 dalla base): con la luce a 8 sopra la fiamma
    # stava dentro la gabbia e le sbarre facevano ombre lunghissime; sopra la gabbia l'ombra e' corta come nel video di
    # Legends of Old Prontera; a 24 dalla base (16 sopra la fiamma), scelto da Simone il 09/12/2026 dopo la prova a 32
    "내부소품" + SB + "지하등1.rsm": (47, 16),
    # bracieri bassi di Payon (pay_dun00/01): conca larga 5,6 con il bordo a 8,7 da terra, su un piedino; il punto della
    # fiamma nell'RSW e' 4 SOTTO il terreno. Con la luce a 8 sopra la fiamma (4 da terra, sotto il bordo) i raggi
    # d'ombra della conca andavano all'infinito. Luce a 20 da terra (Simone, 09/12/2026): 24 sopra la fiamma, e
    # l'altezza si moltiplica per la scala y del modello (0,62): 24 / 0,62 = 38,7
    "페이욘" + SB + "화로.rsm": (47, 38.7),
}

# (mappa, cella x, cella y,altezza sopra il terreno, colore, raggio, tremola): luci messe a mano
LUCI_A_MANO = [
]

GRF = ["data.grf", "rdata.grf"]


def altezza_rsm(d):
    """Altezza del modello (unita' dell'RSM, prima della scala dell'RSW): dal punto piu' basso al piu' alto."""
    if d is None or d[:4] != b"GRSM" or d[4] != 1:
        return None
    v = d[4] * 10 + d[5]
    p = 6 + 8 + (1 if v >= 14 else 0) + 16
    nt = struct.unpack("<i", d[p:p + 4])[0]
    p += 4 + 40 * nt + 40
    nn = struct.unpack("<i", d[p:p + 4])[0]
    p += 4
    basso, alto = 1e9, -1e9
    for _ in range(nn):
        figlio = d[p + 40:p + 80].split(b"\0")[0] != b""
        p += 80
        k = struct.unpack("<i", d[p:p + 4])[0]
        p += 4 + 4 * k
        m = struct.unpack("<9f", d[p:p + 36]); p += 36
        off = struct.unpack("<3f", d[p:p + 12]); p += 12
        pos = struct.unpack("<3f", d[p:p + 12]); p += 12
        p += 16
        sc = struct.unpack("<3f", d[p:p + 12]); p += 12
        nv = struct.unpack("<i", d[p:p + 4])[0]; p += 4
        for i in range(nv):
            x, y, z = struct.unpack("<3f", d[p + 12 * i:p + 12 * i + 12])
            ty = ((x * m[1] + y * m[4] + z * m[7]) + off[1]) * sc[1] + (pos[1] if figlio else 0)
            basso, alto = min(basso, ty), max(alto, ty)
        p += 12 * nv
        ntv = struct.unpack("<i", d[p:p + 4])[0]; p += 4 + ntv * (12 if v >= 12 else 8)
        nf = struct.unpack("<i", d[p:p + 4])[0]; p += 4 + nf * (24 if v >= 12 else 20)
        if v >= 15:
            npk = struct.unpack("<i", d[p:p + 4])[0]; p += 4 + npk * 16
        nrk = struct.unpack("<i", d[p:p + 4])[0]; p += 4 + nrk * 20
    return alto - basso if alto > basso else None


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
             "# M altezza r g b raggio tremola modello (N = solo di notte)  |  E effetto altezza r g b raggio tremola  |",
             "# S effetto altezza modello (la fiamma sopra quel modello ha la luce a quell'altezza)  |",
             "# L mappa x y z r g b raggio tremola (coordinate del mondo)"]
    for nome, (frazione, c, raggio, tremola, notte) in MODELLI.items():
        d = cerca(archivi, "data" + SB + "model" + SB + nome)
        h = altezza_rsm(d)
        if h is None:
            print("modello non trovato o non letto:", nome)
            continue
        print("%-34s altezza %5.1f -> luce a %5.1f" % (nome, h, h * frazione))
        righe.append("%s %.1f %s %d %d %s" % ("N" if notte else "M", h * frazione, colore(c), raggio, 1 if tremola else 0, nome))
    for eid, (altezza, c, raggio, tremola) in EFFETTI.items():
        righe.append("E %d %.1f %s %d %d" % (eid, altezza, colore(c), raggio, 1 if tremola else 0))
    for nome, (eid, altezza) in EFFETTI_SU_MODELLI.items():
        righe.append("S %d %.1f %s" % (eid, altezza, nome))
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
