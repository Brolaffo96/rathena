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
in skill_client.py (livello massimo, SP, portate e descrizioni delle nostre skill).
I GRF grandi (stylist.grf, traduzione.grf) si rifanno solo se i loro ingressi sono cambiati;
--tutto li rifa' comunque.
La traduzione si genera con tools/projectnt/client/genera_traduzione.py.
"""
import hashlib
import ipaddress
import json
import os
import re
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from skill_client import (NUOVE, correggi_skilldescript, correggi_skillid, correggi_skillinfo,  # noqa: E402
                          correggi_skilltreeview)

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

# Livello massimo, SP, portate e descrizioni delle skill: tools/projectnt/skill_client.py
SKILLDESCRIPT = "data\\luafiles514\\lua files\\skillinfoz\\skilldescript.lub"
# Skill nuove (skill_client.NUOVE): id, posto nella finestra delle skill, icone copiate da una skill esistente
SKILLID = "data\\luafiles514\\lua files\\skillinfoz\\skillid.lub"
SKILLTREEVIEW = "data\\luafiles514\\lua files\\skillinfoz\\skilltreeview.lub"
ICONA_TEXTURE = "data\\texture\\유저인터페이스\\item\\{}.bmp"   # finestra delle skill
ICONA_SPRITE = "data\\sprite\\아이템\\{}.{}"                    # barra delle skill (spr e act)

# Testi del client (riga N+1 = messaggio N). Mercato (src/custom/projectnt_mercato.cpp): il negozio si apre con
# l'esito 3 del pacchetto 0x0A28, che chiude la finestra del Vending senza aprire "My Shop" e scrive in chat il
# messaggio 3229 ("Unable to open a shop at the current location", mai usato da rAthena).
MSGSTRINGTABLE = "data\\msgstringtable.txt"
MSG_CAMBIATI = {3229: "Your shop is open."}


def correggi_msgstringtable(dati):
    righe = dati.split(b"\r\n")
    for n, testo in MSG_CAMBIATI.items():
        assert righe[n].endswith(b"#"), f"msgstringtable: riga {n + 1} inattesa"
        righe[n] = testo.encode("latin-1") + b"#"
    return b"\r\n".join(righe)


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


IMPRONTE = ".impronte_projectnt.json"   # nella cartella di uscita: da cosa e' stato fatto ogni GRF grande


def impronta(*sorgenti):
    """Impronta degli ingressi di un GRF: contenuto degli script .py, dimensione e data degli altri file
    (le cartelle si guardano tutte, i GRF dei dati sono troppo grandi per leggerli)."""
    h = hashlib.sha256()
    for s in sorgenti:
        s = Path(s)
        if not s.exists():
            h.update(f"manca {s}".encode())
            continue
        for f in sorted(s.rglob("*")) if s.is_dir() else [s]:
            if not f.is_file():
                continue
            h.update(str(f).encode())
            if f.suffix == ".py":
                h.update(f.read_bytes())
            else:
                st = f.stat()
                h.update(f"{st.st_size} {st.st_mtime_ns}".encode())
    return h.hexdigest()


class GrfGrandi:
    """Salta i GRF grandi (stylist, traduzione) se i loro ingressi non sono cambiati dall'ultima volta."""

    def __init__(self, uscita, tutto):
        self.uscita, self.tutto = uscita, tutto
        self.file = uscita / IMPRONTE
        self.dati = json.loads(self.file.read_text()) if self.file.exists() else {}

    def da_rifare(self, nome, imp):
        if self.tutto or self.dati.get(nome) != imp or not (self.uscita / nome).exists():
            return True
        print(f"{nome}: invariato, non lo rifaccio (--tutto per rifarlo comunque)")
        return False

    def fatto(self, nome, imp):
        self.dati[nome] = imp
        self.file.write_text(json.dumps(self.dati, indent=1))


MERCATO_URL = "http://p.nt/"  # uguale a PREFISSO in tools/projectnt/dll/chi_vende.cpp


def oggetti_comprabili():
    """Id degli oggetti con il flag BuyingStore (quelli che un buying store puo' comprare), dall'item_db del server."""
    db = Path(__file__).resolve().parents[2] / "db"
    file = sorted((db / "pre-re").glob("item_db*.yml")) + sorted((db / "import").glob("item_db*.yml"))
    flag = {}
    for f in file:
        id_ = None
        for riga in f.read_text(encoding="utf-8", errors="replace").splitlines():
            m = re.match(r"\s*- Id:\s*(\d+)", riga)
            if m:
                id_ = int(m.group(1))
                continue
            m = re.match(r"\s+BuyingStore:\s*(true|false)", riga)
            if m and id_ is not None:
                flag[id_] = m.group(1) == "true"
    return sorted(i for i, si in flag.items() if si)


def riga_mercato_lua():
    """Tabella PNT_Comprabili e funzione PNT_Market(ItemID), messe in cima a itemInfo_f.lua."""
    ids = oggetti_comprabili()
    righe = ["PNT_Comprabili = {"]
    for k in range(0, len(ids), 20):
        righe.append("\t" + " ".join("[%d]=true," % i for i in ids[k:k + 20]))
    righe.append("}")
    righe.append("function PNT_Market(ItemID)")
    # Il client manda a capo le descrizioni dopo ~26 caratteri visibili: "Market: Who sells  |  Who buys" (30) non ci
    # stava ("buys" ripetuto sotto). Testo scelto da Simone il 06/12/2026: "Market: Sellers | Buyers" (24).
    # Niente 0xA0 come spazio: il client lo legge come primo byte di un carattere coreano.
    righe.append('\tlocal riga = "^0000CCMarket:^000000 <URL>Sellers<INFO>%ss" .. ItemID .. "</INFO></URL>"'
                 % MERCATO_URL)
    righe.append("\tif PNT_Comprabili[ItemID] then")
    righe.append('\t\triga = riga .. "^000000 | <URL>Buyers<INFO>%sb" .. ItemID .. "</INFO></URL>"'
                 % MERCATO_URL)
    righe.append("\tend")
    righe.append("\tAddItemIdentifiedDesc(ItemID, riga)")
    righe.append("end")
    return ("\r\n".join(righe) + "\r\n").encode("latin-1")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    args = sys.argv[1:]
    tutto = "--tutto" in args  # rifa' anche i GRF grandi che non sono cambiati
    if tutto:
        args.remove("--tutto")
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
    grandi = GrfGrandi(uscita, tutto)
    cartella_script = Path(__file__).resolve().parent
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
        for nome, funz in ((SKILLID, correggi_skillid), (SKILLTREEVIEW, correggi_skilltreeview)):
            testo = (traduzione / nome.replace("\\", "/")).read_bytes().decode("latin-1")
            nostri[nome] = funz(testo).encode("latin-1")
        nostri[MSGSTRINGTABLE] = correggi_msgstringtable((traduzione / MSGSTRINGTABLE.replace("\\", "/")).read_bytes())
        for n, s in NUOVE.items():
            nostri[ICONA_TEXTURE.format(n.lower())] = leggi_grf(dati_client, ICONA_TEXTURE.format(s["icona"]))
            for est in ("spr", "act"):
                nostri[ICONA_SPRITE.format(n.lower(), est)] = leggi_grf(dati_client, ICONA_SPRITE.format(s["icona"], est))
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
        imp = impronta(cartella_script / "stylist_palette.py", dati_client, stylist_palette.PACCHETTI,
                       stylist_palette.CLIENT_2023)
        if grandi.da_rifare("stylist.grf", imp):
            file_stylist, massimi, saltati = stylist_palette.file_client(dati_client)
            for riga in saltati:
                if "sistemate" in riga:
                    print(f"  {riga}")
            (uscita / "stylist.grf").write_bytes(crea_grf(file_stylist))
            grandi.fatto("stylist.grf", imp)
            print(f"stylist.grf: {len(file_stylist)} file; nel server e nell'NPC servono {massimi}")
        # Frammenti delle carte (frammenti_carte.py): sprite, icona e immagine fatte dalla carta
        import frammenti_carte
        nostri.update(frammenti_carte.grafica(leggi_grf, dati_client))
        (uscita / "SystemEN").mkdir(exist_ok=True)
        (uscita / "SystemEN/itemInfo_C.lua").write_bytes(lua)
        # Missions Board (missioni.py): titolo e descrizione delle quest delle missioni nel registro delle quest
        import missioni
        quest = (traduzione / "SystemEN/OngoingQuests.lub").read_bytes().decode("latin-1")
        k = quest.rstrip().rfind("}")
        quest = quest[:k] + missioni.voci_client().replace("\n", "\r\n") + quest[k:]
        (uscita / "SystemEN/OngoingQuests.lub").write_bytes(quest.encode("latin-1"))
        # Niente "[ExampleRO]" dopo il nome delle carte evolved e delle voci modificate
        cfg = (traduzione / "SystemEN/itemInfo.lua").read_bytes()
        cfg, n = re.subn(rb"(?m)^DisplayCustomServer = \d", b"DisplayCustomServer = 0", cfg)
        assert n == 1, "DisplayCustomServer non trovato in SystemEN/itemInfo.lua"
        (uscita / "SystemEN/itemInfo.lua").write_bytes(cfg)
        # Riga "Market: Who sells | Who buys" (06/12/2026, prototipo B scelto da Simone) sotto "Item ID", al posto del link
        # "Divine-Pride.net": testo vero della descrizione con due link <URL>, cosi' scorre e si adatta alla finestra come
        # le altre righe. Il clic lo ferma la DLL (chi_vende.cpp, ShellExecuteA con l'indirizzo che comincia con
        # MERCATO_URL) e apre il catalogo. "Who buys" solo per gli oggetti con il flag BuyingStore (item_db del server).
        cfg2 = (uscita / "SystemEN/itemInfo.lua").read_bytes()
        cfg2, n = re.subn(rb"(?m)^DisplayDatabase = \w+", b"DisplayDatabase = false", cfg2)
        assert n == 1, "DisplayDatabase non trovato in SystemEN/itemInfo.lua"
        (uscita / "SystemEN/itemInfo.lua").write_bytes(cfg2)
        fun = (traduzione / "SystemEN/LuaFiles514/itemInfo_f.lua").read_bytes()
        segno = b"if DisplayServer == 3 and DESC.Server ~= nil and DESC.Custom == nil then"
        assert fun.count(segno) == 1, "riga dopo Item ID non trovata in SystemEN/LuaFiles514/itemInfo_f.lua"
        fun = fun.replace(segno, b"PNT_Market(ItemID) " + segno)  # Lua: piu' istruzioni sulla stessa riga
        fun = riga_mercato_lua() + fun
        (uscita / "SystemEN/LuaFiles514").mkdir(parents=True, exist_ok=True)
        (uscita / "SystemEN/LuaFiles514/itemInfo_f.lua").write_bytes(fun)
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
    if traduzione and grandi.da_rifare("traduzione.grf", imp := impronta(Path(__file__), traduzione, dati_client)):
        files = leggi_cartella(traduzione)
        for nome in [n for n in files if n.lower() in ESCLUSI]:
            del files[nome]
            print(f"  escluso {nome}")
        togli_voci_mancanti(files, dati_client)
        aggiungi_icone(files)
        (uscita / "traduzione.grf").write_bytes(crea_grf(files))
        grandi.fatto("traduzione.grf", imp)
        print(f"traduzione.grf: {len(files)} file")
    print(f"Patch creata in {uscita} per il server {ip}")


if __name__ == "__main__":
    main()
