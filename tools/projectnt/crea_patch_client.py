"""Crea la patch del client (projectnt.grf + DATA.INI) per collegarsi al server.

Uso, client attuale (Ragnarok Offline 2020):
    python tools/projectnt/crea_patch_client.py INDIRIZZO_IP [cartella_di_uscita]
Uso, client 2022 (crea anche traduzione.grf dalla cartella della traduzione):
    python tools/projectnt/crea_patch_client.py INDIRIZZO_IP cartella_di_uscita --traduzione CARTELLA [--dati data.grf]
    (--dati serve solo se il data.grf del client non e' nella cartella di uscita)
    Opzione per entrambi: --extra CARTELLA aggiunge a projectnt.grf i file di CARTELLA/data
    (es. la schermata di login in data/texture/유저인터페이스/bgi_temp.bmp). Le immagini
    restano fuori da Git: oggi sono in C:/ProjectNT/risorse.

Su Git c'e' solo questo script, nessun file di Gravity. La lista delle skill
(skillinfolist.lub) si legge dal client (o dalla traduzione) e si corregge
qui sotto (SKILL_FIX), perche' il client conosca le portate delle nostre skill.
La traduzione si genera con tools/projectnt/client/genera_traduzione.py.
"""
import ipaddress
import os
import re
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
		<langtype>{langtype}</langtype>
		<registrationweb>http://localhost/</registrationweb>
		<loading>
{loading}
		</loading>
	</connection>
</clientinfo>
"""
# projectnt.grf ha la precedenza; gli altri sono i GRF del pacchetto base.
DATA_INI = "[Data]\r\n0=projectnt.grf\r\n1=prerenewal.grf\r\n2=rdata.grf\r\n3=data.grf\r\n"
# Client 2022: i nostri file, poi la traduzione, poi i GRF del kRO. data.grf (2022-07) va prima
# di rdata.grf (2021-04, piu' vecchio): al contrario il client legge la lista dei mostri vecchia.
# mappe.grf: le mappe copiate (mappe hardcore), a parte perche' sono grandi e cambiano di rado
# stylist.grf: acconciature e colori dello Stylist (stylist_palette.py), anche questo grande
DATA_INI_2022 = ("[Data]\r\n0=projectnt.grf\r\n1=stylist.grf\r\n2=mappe.grf\r\n3=traduzione.grf\r\n4=data.grf\r\n"
                 "5=rdata.grf\r\n")


CLIENT_GRF = Path("client/3_Client/prerenewal.grf")
SKILLINFO = "data\\luafiles514\\lua files\\skillinfoz\\skillinfolist.lub"
# Indirizzo del web-server di rAthena (web_port in conf/web_athena.conf)
WEB_PORT = 8888
EXTERNAL_SETTINGS = ["data\\luafiles514\\lua files\\service_korea\\ExternalSettings_kr.lub",
                     "data\\luafiles514\\lua files\\service_korea\\ExternalSettings_kr_sak.lub"]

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
    # Proposte del foglio delle skill (30/11/2026)
    "SM_BASH": {"SpAmount": "{ 5, 5, 5, 5, 5, 10, 10, 10, 10, 10 }"},
    "AL_HEAL": {"SpAmount": "{ 8, 11, 14, 18, 21, 26, 30, 33, 37, 40 }"},
    "AL_INCAGI": {"SpAmount": "{ 9, 12, 15, 18, 21, 30, 37, 45, 55, 70 }"},
    "AL_BLESSING": {"SpAmount": "{ 18, 22, 27, 33, 38, 45, 52, 62, 80, 102 }"},
    "AC_CONCENTRATION": {"SpAmount": "{ 20, 20, 20, 30, 30, 30, 40, 40, 50, 50 }"},
    "AC_SHOWER": {"SpAmount": "{ 18, 18, 18, 18, 18, 18, 18, 18, 18, 18 }"},
    "KN_BRANDISHSPEAR": {"SpAmount": "{ 13, 14, 15, 16, 17, 18, 19, 20, 21, 22 }"},
    "KN_SPEARSTAB": {"AttackRange": "{ 6, 6, 6, 6, 6, 6, 6, 6, 6, 6 }"},
    "CR_HOLYCROSS": {"SpAmount": "{ 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }"},
    "CR_GRANDCROSS": {"SpAmount": "{ 25, 31, 37, 44, 50, 55, 60, 66, 72, 79 }"},
    "CR_PROVIDENCE": {"MaxLv": "1", "SpAmount": "{ 30 }", "AttackRange": "{ 9 }"},
    "PA_GOSPEL": {"MaxLv": "1", "SpAmount": "{ 100 }", "AttackRange": "{ 1 }"},
}

# Descrizioni delle skill (skilldescript.lub della traduzione): righe da cambiare, per skill.
# (vecchia riga, nuova riga); nuova = None toglie la riga. Le righe vanno scritte esattamente come nel file.
SKILLDESCRIPT = "data\\luafiles514\\lua files\\skillinfoz\\skilldescript.lub"
DESC_FIX = {
    "CR_PROVIDENCE": [
        ("Max Level: 5", "Max Level: 1"),
        ("Description: ^777777Temporarily increases party", "Description: ^777777Temporarily increases the"),
        ("member's resistance to ^00A100Demon^777777 and ^009999Holy^777777",
         "resistance to ^00A100Demon^777777 and ^009999Holy^777777 of all"),
        ("elemental attacks. It cannot be used on", "party members on screen. It cannot be used on"),
        ("[Lv 1]: ^7777775% Resist^000000", None),
        ("[Lv 2]: ^77777710% Resist^000000", None),
        ("[Lv 3]: ^77777715% Resist^000000", None),
        ("[Lv 4]: ^77777720% Resist^000000", None),
        ("[Lv 5]: ^77777725% Resist^000000", "[Lv 1]: ^77777725% Resist^000000"),
    ],
    "PA_GOSPEL": [("Max Level: 10", "Max Level: 1")]
    + [(f"[Lv {lv}]: ^777777{50 + 5 * lv}% activation chance,", None) for lv in range(1, 10)]
    + [("drains 30/20 HP/SP every 10 seconds^000000", None)] * 5
    + [("drains 45/35 HP/SP every 10 seconds^000000", None)] * 4
    + [("[Lv 10]: ^777777100% activation chance,", "[Lv 1]: ^777777100% activation chance,")],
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
    crlf = "\r\n" in testo
    testo = testo.replace("\r\n", "\n")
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
    return testo.replace("\n", "\r\n") if crlf else testo


def correggi_skilldescript(testo):
    """Applica DESC_FIX: ogni riga vecchia deve esistere nel blocco della skill (una volta per voce)."""
    crlf = "\r\n" in testo
    testo = testo.replace("\r\n", "\n")
    for skill, cambi in DESC_FIX.items():
        testa = f"\t[SKID.{skill}] = {{\n"
        assert testo.count(testa) == 1, skill
        a = testo.index(testa) + len(testa)
        b = testo.index("\n\t},", a)
        righe = testo[a:b].split("\n")
        for vecchia, nuova in cambi:
            k = righe.index(f'\t\t"{vecchia}",')
            if nuova is None:
                del righe[k]
            else:
                righe[k] = f'\t\t"{nuova}",'
        testo = testo[:a] + "\n".join(righe) + testo[b:]
    return testo.replace("\n", "\r\n") if crlf else testo


# File della traduzione da NON usare: sono le liste di ricette coreane (incantamenti,
# trasformazioni, scatole di Laphine) e nominano centinaia di oggetti usciti dopo il 2022.
# Il client usa le versioni del kRO 2022, coerenti con i suoi dati. Senza questa esclusione
# all'avvio compaiono decine di errori "ItemDBNameTbl" (es. GoodnEvil_Circlet_CD).
ESCLUSI = {
    "data\\luafiles514\\lua files\\enchant\\enchantlist.lub",
    "data\\luafiles514\\lua files\\itemreform\\itemreformsystem.lub",
    "data\\luafiles514\\lua files\\datainfo\\lapineddukddakbox.lub",
    "data\\luafiles514\\lua files\\datainfo\\lapineupgradebox.lub",
}

# Tabelle di nomi che la traduzione usa ma che definisce il kRO, nei suoi file compilati
TABELLE_KRO = {
    b"jobtbl": "data\\luafiles514\\lua files\\datainfo\\npcidentity.lub",   # mostri e NPC
    b"EnumVAR": "data\\luafiles514\\lua files\\datainfo\\enumvar.lub",      # opzioni casuali
    b"EFST_IDs": "data\\luafiles514\\lua files\\stateicon\\efstids.lub",    # icone di stato
}


def togli_voci_mancanti(files, dati_client):
    """La traduzione e' piu' recente dei dati kRO: voci come [jobtbl.JT_BAPHOMET2] = ... con un
    nome che i dati del client non conoscono danno errori Lua ("table index is nil",
    "attempt to index field '?'"). Si tolgono quelle voci intere: una riga, o il blocco
    tra graffe che inizia su quella riga."""
    noti = {t: set(re.findall(rb"[A-Za-z_]\w*", leggi_grf(dati_client, p))) for t, p in TABELLE_KRO.items()}
    chiave = re.compile(rb"\[(" + b"|".join(noti) + rb")\.(\w+)")
    uso = re.compile(rb"\b(" + b"|".join(noti) + rb")\.(\w+)")
    for nome, dati in files.items():
        if not nome.lower().endswith((".lub", ".lua")) or dati.startswith(b"\x1bLua"):
            continue
        righe, tenute, tolte, aperte = dati.split(b"\n"), [], 0, 0
        for r in righe:
            if aperte > 0:  # dentro un blocco da togliere
                aperte += r.count(b"{") - r.count(b"}")
                tolte += 1
                continue
            m = chiave.search(r)
            if m and m.group(2) not in noti[m.group(1)]:
                aperte = r.count(b"{") - r.count(b"}")
                tolte += 1
                continue
            # voce di una riga che usa il nome come valore, es. [9144] = jobtbl.JT_LARVA_VIOLET,
            if b"{" not in r and b"}" not in r and any(n not in noti[t] for t, n in uso.findall(r)):
                tolte += 1
                continue
            tenute.append(r)
        if tolte:
            files[nome] = b"\n".join(tenute)
            print(f"  {nome}: tolte {tolte} righe con nomi assenti nei dati del client")


# Descrizioni delle icone di stato che la traduzione non ha (il kRO le ha, ma il suo file viene dopo).
# Senza, l'icona mostra un riquadro vuoto senza tempo. Canzoni come buff di party (projectnt_song.hpp).
ICONE_NOSTRE = {
    "EFST_WHISTLE": ("A Whistle", ["Increases FLEE and Perfect Dodge"]),
    "EFST_ASSASSINCROSS": ("Assassin Cross of Sunset", ["Increases ASPD"]),
    "EFST_APPLEIDUN": ("Apple of Idun", ["Increases Max HP"]),
    "EFST_POEMBRAGI": ("Poem of Bragi / Service for You", ["Reduces cast time", "Reduces after-cast delay"]),
    "EFST_SERVICEFORYOU": ("Service for You / Poem of Bragi", ["Increases Max SP", "Reduces SP consumption"]),
    "EFST_HUMMING": ("Humming", ["Increases HIT"]),
    "EFST_FORTUNEKISS": ("Fortune's Kiss", ["Increases CRIT"]),
    "EFST_DRUMBATTLEFIELD": ("Drum on the Battlefield", ["Increases ATK and DEF"]),
    "EFST_RINGNIBELUNGEN": ("Ring of Nibelungen", ["Increases ATK with level 4 weapons"]),
    "EFST_INTOABYSS": ("Into the Abyss", ["Skills need no gemstones"]),
    "EFST_SIEGFRIED": ("Invulnerable Siegfried", ["Increases elemental resistance", "Increases status resistance"]),
    "EFST_RICHMANKIM": ("Mr. Kim A Rich Man", ["Increases EXP from monsters"]),
}


def aggiungi_icone(files):
    for nome in [n for n in files if n.lower().endswith("stateicon\\stateiconinfo.lub")]:
        dati = files[nome]
        if dati.startswith(b"\x1bLua"):
            continue
        crlf = b"\r\n" in dati
        nuove = []
        for efst, (titolo, righe) in ICONE_NOSTRE.items():
            if f"[EFST_IDs.{efst}]".encode() in dati:
                continue
            descr = "".join(f',\n\t\t{{ "{r}" }}' for r in righe)
            nuove.append(f"StateIconList[EFST_IDs.{efst}] = {{\n\thaveTimeLimit = 1,\n\tposTimeLimitStr = 2,\n"
                         f"\tdescript = {{\n\t\t{{ \"{titolo}\", COLOR_TITLE_BUFF }},\n\t\t{{ \"%s\", COLOR_TIME }}"
                         f"{descr}\n\t}}\n}}\n")
        if nuove:
            testo = "".join(nuove)
            if crlf:
                testo = testo.replace("\n", "\r\n")
            files[nome] = dati.rstrip(b"\r\n") + (b"\r\n" if crlf else b"\n") + testo.encode("ascii")
            print(f"  {nome}: aggiunte {len(nuove)} icone nostre")


def leggi_cartella(cartella):
    """Tutti i file di cartella/data, con i nomi come li vuole il GRF (data\\...)."""
    files = {}
    for radice, _, nomi in os.walk(Path(cartella) / "data"):
        for nome in nomi:
            p = Path(radice) / nome
            files[str(p.relative_to(cartella)).replace("/", "\\")] = p.read_bytes()
    return files


def crea_grf(files):
    corpo, tabella = b"", b""
    for nome, dati in files.items():
        z = zlib.compress(dati)
        allineata = z + b"\0" * (-len(z) % 8)  # il formato vuole blocchi da 8 byte
        # I nomi coreani della traduzione sono gia' i byte cp949 scritti come latin-1;
        # quelli dei nostri file (cartella --extra) sono veri caratteri coreani
        try:
            tabella += nome.encode("latin-1") + b"\0"
        except UnicodeEncodeError:
            tabella += nome.encode("cp949") + b"\0"
        tabella += struct.pack("<IIIBI", len(z), len(allineata), len(dati), 1, len(corpo))
        corpo += allineata
    zt = zlib.compress(tabella)
    testata = b"Master of Magic\0" + bytes(14)
    testata += struct.pack("<IIII", len(corpo), 0, len(files) + 7, 0x200)
    return testata + corpo + struct.pack("<II", len(zt), len(tabella)) + zt


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    args = sys.argv[1:]
    traduzione = None
    if "--traduzione" in args:
        k = args.index("--traduzione")
        traduzione = Path(args[k + 1])
        del args[k:k + 2]
    extra = None
    if "--extra" in args:  # nostri file (es. schermata di login): CARTELLA/data/... -> projectnt.grf
        k = args.index("--extra")
        extra = Path(args[k + 1])
        del args[k:k + 2]
    dati_client = None
    if "--dati" in args:  # data.grf del client, se non e' nella cartella di uscita
        k = args.index("--dati")
        dati_client = Path(args[k + 1])
        del args[k:k + 2]
    ip = str(ipaddress.IPv4Address(args[0]))
    uscita = Path(args[1] if len(args) > 1 else "client/patch_amici")
    uscita.mkdir(parents=True, exist_ok=True)
    dati_client = dati_client or uscita / "data.grf"
    immagini = "\n".join(f"\t\t\t<image>loading{i:02}.jpg</image>" for i in range(9))
    # langtype 0 (coreano) e' quello previsto dalla traduzione del client 2022
    xml = CLIENTINFO.format(ip=ip, loading=immagini, langtype=0 if traduzione else 1)
    xml = xml.replace("\n", "\r\n").encode("ascii")
    if traduzione:
        orig = (traduzione / SKILLINFO).read_bytes()
    else:
        orig = leggi_grf(CLIENT_GRF, SKILLINFO)
    # latin-1 lascia intatti i byte coreani del file originale
    skillinfo = correggi_skillinfo(orig.decode("latin-1")).encode("latin-1")
    nostri = {"data\\clientinfo.xml": xml, "data\\sclientinfo.xml": xml, SKILLINFO: skillinfo}
    if traduzione:  # descrizioni delle skill cambiate (projectnt.grf viene prima della traduzione)
        desc = (traduzione / SKILLDESCRIPT.replace("\\", "/")).read_bytes()
        nostri[SKILLDESCRIPT] = correggi_skilldescript(desc.decode("latin-1")).encode("latin-1")
    if extra:
        aggiunti = leggi_cartella(extra)
        nostri.update(aggiunti)
        print(f"projectnt.grf: aggiunti {len(aggiunti)} file da {extra}")
    if traduzione:
        # Carte evolved (carte_evolved.py): nome, descrizione e immagine nel client
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import carte_evolved
        carte = carte_evolved.carte_originali()
        voci = carte_evolved.voci_client(
            carte,
            (traduzione / "SystemEN/LuaFiles514/itemInfo.lua").read_bytes(),
            (traduzione / "data/cardprefixnametable.txt").read_bytes(),
            leggi_grf(dati_client, "data\\num2cardillustnametable.txt"),
            leggi_grf(dati_client, "data\\cardpostfixnametable.txt"))
        lua = voci.pop("lua")
        nostri.update(voci)
        # Indirizzo del web-server (impostazioni dell'account, emblemi di gilda): la traduzione ha
        # AssistAddr = "0.0.0.0:3000" e il client scrive in chat "There was an error when loading the
        # data account settings". Lo leggono le funzioni 0x851b90 e 0x8acef0 dell'eseguibile.
        for nome in EXTERNAL_SETTINGS:
            testo, n = re.subn(rb'(?m)^AssistAddr = "[^"]*"', f'AssistAddr = "{ip}:{WEB_PORT}"'.encode(),
                               (traduzione / nome.replace("\\", "/")).read_bytes())
            assert n == 1, f"AssistAddr non trovato in {nome}"
            nostri[nome] = testo
        # NPC Stylist (stylist_palette.py): acconciature e colori in stylist.grf (a parte: e' grande e cambia di rado)
        import stylist_palette
        file_stylist, massimi, _ = stylist_palette.file_client(dati_client)
        (uscita / "stylist.grf").write_bytes(crea_grf(file_stylist))
        print(f"stylist.grf: {len(file_stylist)} file; nel server e nell'NPC servono {massimi}")
        # Frammenti delle carte (frammenti_carte.py): sprite, icona e immagine fatte dalla carta
        import frammenti_carte
        nostri.update(frammenti_carte.grafica(leggi_grf, dati_client))
        (uscita / "SystemEN").mkdir(exist_ok=True)
        (uscita / "SystemEN/itemInfo_C.lua").write_bytes(lua)
        # Niente "[ExampleRO]" dopo il nome delle carte evolved e delle voci modificate
        cfg = (traduzione / "SystemEN/itemInfo.lua").read_bytes()
        cfg, n = re.subn(rb"(?m)^DisplayCustomServer = \d", b"DisplayCustomServer = 0", cfg)
        assert n == 1, "DisplayCustomServer non trovato in SystemEN/itemInfo.lua"
        (uscita / "SystemEN/itemInfo.lua").write_bytes(cfg)
        # Mappe hardcore (mappe_hardcore.py): mappe copiate in mappe.grf, nome e musica in projectnt.grf
        import mappe_hardcore
        mappe, tabelle = mappe_hardcore.file_client(
            leggi_grf, dati_client,
            (traduzione / "data/mapnametable.txt").read_bytes(),
            (traduzione / "data/mp3nametable.txt").read_bytes())
        nostri.update(tabelle)
        # Campo di addestramento (campo_addestramento.py): prontera.rsw senza i manichini 3D
        import campo_addestramento
        mappe.update(campo_addestramento.mappa_client(leggi_grf, dati_client))
        (uscita / "mappe.grf").write_bytes(crea_grf(mappe))
        print(f"mappe.grf: {len(mappe)} file (mappe hardcore)")
        print(f"carte evolved: {len(carte)} voci in SystemEN/itemInfo_C.lua e nelle tabelle delle carte")
    grf = crea_grf(nostri)
    (uscita / "projectnt.grf").write_bytes(grf)
    (uscita / "DATA.INI").write_bytes((DATA_INI_2022 if traduzione else DATA_INI).encode("ascii"))
    if traduzione:
        files = leggi_cartella(traduzione)
        for nome in [n for n in files if n.lower() in ESCLUSI]:
            del files[nome]
            print(f"  escluso {nome}")
        togli_voci_mancanti(files, dati_client)
        aggiungi_icone(files)
        (uscita / "traduzione.grf").write_bytes(crea_grf(files))
        print(f"traduzione.grf: {len(files)} file")
    print(f"Patch creata in {uscita} per il server {ip}")


if __name__ == "__main__":
    main()
