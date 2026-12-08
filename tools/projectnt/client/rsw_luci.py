"""Project NT: luci delle mappe (studio del motore, 08/12/2026, vedi note_luci.md).

    python rsw_luci.py C:/ProjectNT/Client2022/data.grf prontera pay_dun00 ...

Legge gli RSW (versione 2.1) direttamente dal GRF e stampa la luce globale della mappa (direzione, diffusa, ambiente)
e le luci puntiformi (nome, posizione, colore, raggio). Gli RSW piu' nuovi (2.2 e dopo) non li legge ancora.
"""
import struct
import sys
import zlib

SB = chr(92)


def tabella(grf):
    f = open(grf, "rb")
    h = f.read(46)
    assert h[:15] == b"Master of Magic", h[:15]
    off, seed, n, ver = struct.unpack("<IIII", h[30:46])
    f.seek(46 + off)
    cs, rs = struct.unpack("<II", f.read(8))
    t = zlib.decompress(f.read(cs))
    voci = {}
    p = 0
    while p < len(t):
        e = t.index(b"\0", p)
        nome = t[p:e].decode("cp949", "replace").lower()
        c, ca, r, fl, o = struct.unpack("<iiiBI", t[e + 1:e + 18])
        voci[nome] = (c, ca, r, fl, o)
        p = e + 18
    return f, voci, hex(ver)


def leggi(f, v):
    c, ca, r, fl, o = v
    if fl & 6:
        return None  # cifrato
    f.seek(46 + o)
    return zlib.decompress(f.read(ca))[:r]


def analizza(d):
    assert d[:4] == b"GRSW" and d[4:6] == b"\x02\x01", d[:6]
    p = 6 + 40 * 4
    acqua = struct.unpack("<fifffi", d[p:p + 24])  # livello, tipo, altezza e velocita' delle onde, passo, animazione
    p += 24
    lon, lat = struct.unpack("<ii", d[p:p + 8]); p += 8
    diff = struct.unpack("<3f", d[p:p + 12]); p += 12
    amb = struct.unpack("<3f", d[p:p + 12]); p += 12
    op = struct.unpack("<f", d[p:p + 4])[0]; p += 4
    terreno = struct.unpack("<4i", d[p:p + 16]); p += 16
    n = struct.unpack("<i", d[p:p + 4])[0]; p += 4
    luci, conti = [], {}
    for _ in range(n):
        tipo = struct.unpack("<i", d[p:p + 4])[0]; p += 4
        conti[tipo] = conti.get(tipo, 0) + 1
        if tipo == 1:
            p += 248
        elif tipo == 2:
            nome = d[p:p + 80].split(b"\0")[0].decode("cp949", "replace"); p += 80
            pos = struct.unpack("<3f", d[p:p + 12]); p += 12
            col_i = struct.unpack("<3i", d[p:p + 12])
            col_f = struct.unpack("<3f", d[p:p + 12]); p += 12
            rng = struct.unpack("<f", d[p:p + 4])[0]; p += 4
            luci.append((nome, pos, col_i, col_f, rng))
        elif tipo == 3:
            p += 192
        elif tipo == 4:
            p += 116
        else:
            return dict(errore=f"tipo sconosciuto {tipo} all'oggetto {sum(conti.values())}", conti=conti, luci=luci)
    return dict(acqua=acqua, lon=lon, lat=lat, diff=diff, amb=amb, op=op, terreno=terreno, conti=conti, luci=luci,
                resto=len(d) - p)


if __name__ == "__main__":
    f, voci, gv = tabella(sys.argv[1])
    for m in sys.argv[2:]:
        k = "data" + SB + m + ".rsw"
        if k not in voci:
            print(m, "non c'e'")
            continue
        d = leggi(f, voci[k])
        a = analizza(d)
        if "errore" in a:
            print(m, a["errore"], a["conti"])
            continue
        print(f"{m}: lon {a['lon']} lat {a['lat']} diffusa {tuple(round(x, 2) for x in a['diff'])} "
              f"ambiente {tuple(round(x, 2) for x in a['amb'])} opacita' {a['op']:.2f} oggetti {a['conti']} resto {a['resto']}")
        for l in a["luci"][:4]:
            print("    ", l[0], tuple(round(x, 1) for x in l[1]), "int", l[2], "float", tuple(round(x, 3) for x in l[3]), "raggio", round(l[4], 1))
        print("     luci:", len(a["luci"]))
