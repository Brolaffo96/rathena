"""Crea la patch del client (projectnt.grf + DATA.INI) per collegarsi al server.

Uso:  python tools/projectnt/crea_patch_client.py INDIRIZZO_IP [cartella_di_uscita]

Su Git c'e' solo questo script, nessun file di Gravity. La lista delle skill
(skillinfolist.lub) si legge da client/3_Client/prerenewal.grf e si corregge
qui sotto (SKILL_FIX), perche' il client conosca le portate delle nostre skill.
"""
import ipaddress
import struct
import sys
import zlib
from pathlib import Path

CLIENTINFO = """<?xml version="1.0" encoding="euc-kr" ?>
<clientinfo>
	<desc>Ragnarok Client Information</desc>
	<servicetype>korea</servicetype>
	<servertype>primary</servertype>
	<connection>
		<display>Project NT</display>
		<address>{ip}</address>
		<port>6900</port>
		<version>55</version>
		<langtype>1</langtype>
		<registrationweb>http://localhost/</registrationweb>
		<loading>
{loading}
		</loading>
	</connection>
</clientinfo>
"""
# projectnt.grf ha la precedenza; gli altri sono i GRF del pacchetto base.
DATA_INI = "[Data]\r\n0=projectnt.grf\r\n1=prerenewal.grf\r\n2=rdata.grf\r\n3=data.grf\r\n"


CLIENT_GRF = Path("client/3_Client/prerenewal.grf")
SKILLINFO = "data\\luafiles514\\lua files\\skillinfoz\\skillinfolist.lub"

# Valori che il client deve conoscere, uno per livello. Devono coincidere con il server
# (db/import/skill_db.yml). Senza AttackRange il client da' l'errore "GetSkillAttackRange".
SKILL_FIX = {
    "NC_AXEBOOMERANG": {"AttackRange": "{ 5, 6, 7, 8, 9 }", "SpAmount": "{ 20, 20, 20, 20, 20 }",
                        "_NeedSkillList": "{\n\t\t\t{ SKID.BS_WEAPONRESEARCH,1 }\n\t\t}"},
    "NC_AXETORNADO": {"AttackRange": "{ 1, 1, 1, 1, 1 }", "SpAmount": "{ 25, 25, 25, 25, 25 }",
                      "_NeedSkillList": "{\n\t\t\t{ SKID.BS_WEAPONRESEARCH,1 }\n\t\t}"},
    "LK_SPIRALPIERCE": {"AttackRange": "{ 6, 6, 6, 6, 6 }"},
    "PA_SHIELDCHAIN": {"AttackRange": "{ 6, 6, 6, 6, 6 }"},
    "MO_FINGEROFFENSIVE": {"AttackRange": "{ 10, 10, 10, 10, 10 }"},
}


def leggi_grf(percorso, nome):
    """Estrae un file da un GRF 0x200 non cifrato."""
    with open(percorso, "rb") as f:
        testata = f.read(46)
        assert testata[:15] == b"Master of Magic", percorso
        inizio, _, _, versione = struct.unpack("<IIII", testata[30:46])
        assert versione == 0x200, hex(versione)
        f.seek(inizio + 46)
        lung_z, _ = struct.unpack("<II", f.read(8))
        tabella = zlib.decompress(f.read(lung_z))
        i = 0
        while i < len(tabella):
            j = tabella.index(b"\0", i)
            voce = tabella[i:j].decode("cp949", "replace")
            lung, _, reale, flag, pos = struct.unpack("<IIIBI", tabella[j + 1:j + 18])
            i = j + 18
            if voce.lower() == nome.lower():
                assert flag == 1, "file cifrato"
                f.seek(pos + 46)
                dati = zlib.decompress(f.read(lung))
                assert len(dati) == reale
                return dati
    sys.exit(f"{nome} non trovato in {percorso}")


def correggi_skillinfo(testo):
    for skill, campi in SKILL_FIX.items():
        testa = f"\t[SKID.{skill}] = {{\n"
        assert testo.count(testa) == 1, skill
        a = testo.index(testa) + len(testa)
        b = testo.index("\n\t},", a)
        righe = testo[a:b].split("\n")
        for campo, valore in campi.items():
            nuova = f"\t\t{campo} = {valore},"
            k = next((k for k, r in enumerate(righe) if r.startswith(f"\t\t{campo} =")), None)
            if k is None:  # campo assente: va dopo MaxLv
                k = next(k for k, r in enumerate(righe) if r.startswith("\t\tMaxLv =")) + 1
                assert righe[k - 1].endswith(","), skill
                righe.insert(k, nuova)
                continue
            # un campo su piu' righe finisce quando le graffe si chiudono
            aperte = 0
            for fine in range(k, len(righe)):
                aperte += righe[fine].count("{") - righe[fine].count("}")
                if aperte <= 0:
                    break
            ultima = fine == len(righe) - 1 or not righe[fine].rstrip().endswith(",")
            righe[k:fine + 1] = [nuova[:-1] if ultima else nuova]
        testo = testo[:a] + "\n".join(righe) + testo[b:]
    return testo


def crea_grf(files):
    corpo, tabella = b"", b""
    for nome, dati in files.items():
        z = zlib.compress(dati)
        allineata = z + b"\0" * (-len(z) % 8)  # il formato vuole blocchi da 8 byte
        tabella += nome.encode("ascii") + b"\0"
        tabella += struct.pack("<IIIBI", len(z), len(allineata), len(dati), 1, len(corpo))
        corpo += allineata
    zt = zlib.compress(tabella)
    testata = b"Master of Magic\0" + bytes(14)
    testata += struct.pack("<IIII", len(corpo), 0, len(files) + 7, 0x200)
    return testata + corpo + struct.pack("<II", len(zt), len(tabella)) + zt


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    ip = str(ipaddress.IPv4Address(sys.argv[1]))
    uscita = Path(sys.argv[2] if len(sys.argv) > 2 else "client/patch_amici")
    uscita.mkdir(parents=True, exist_ok=True)
    immagini = "\n".join(f"\t\t\t<image>loading{i:02}.jpg</image>" for i in range(9))
    xml = CLIENTINFO.format(ip=ip, loading=immagini).replace("\n", "\r\n").encode("ascii")
    # latin-1 lascia intatti i byte coreani del file originale
    skillinfo = correggi_skillinfo(leggi_grf(CLIENT_GRF, SKILLINFO).decode("latin-1")).encode("latin-1")
    grf = crea_grf({"data\\clientinfo.xml": xml, "data\\sclientinfo.xml": xml, SKILLINFO: skillinfo})
    (uscita / "projectnt.grf").write_bytes(grf)
    (uscita / "DATA.INI").write_bytes(DATA_INI.encode("ascii"))
    print(f"Patch creata in {uscita} per il server {ip}")


if __name__ == "__main__":
    main()
