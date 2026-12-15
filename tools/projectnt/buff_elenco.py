r"""Project NT: elenco degli stati con icona (buff, debuff, interruttori) per la scheda Buffs di Project NT Settings.

Scrive tools/projectnt/dll/buff_elenco.inc: una riga { efst, "nome", tipo, usato } per ogni stato che ha un nome nel
client. Lo usa la DLL (icone_buff.cpp) per le cornici colorate, l'ordine per tipo e la ricerca dei buff da nascondere.
- efst   = numero dello stato (enum efst_type di src/map/status.hpp, lo stesso del client);
- nome   = prima riga della descrizione dell'icona (stateiconinfo.lub del client, il primo GRF di DATA.INI che lo ha);
- tipo   = dal colore del titolo nella stessa riga: 0 buff, 1 debuff, 2 interruttore (Riding, Falcon...), 3 sistema;
- usato  = 1 se il nostro server puo' mostrare quell'icona (db/pre-re/status.yml + db/import/status.yml, piu' quelle
  mandate dal codice in src/map e src/custom): solo questi si trovano nella ricerca.

Va rifatto quando cambiano gli stati del server o le descrizioni delle icone nel client, poi si ricompila la DLL.
Uso: python tools/projectnt/buff_elenco.py [cartella del client]   (predefinita C:\ProjectNT\Client2022)
"""
import configparser
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bgm_mappe import leggi_grf  # noqa: E402

RADICE = Path(__file__).resolve().parents[2]
USCITA = Path(__file__).resolve().parent / "dll" / "buff_elenco.inc"
INFO = r"data\luafiles514\lua files\stateicon\stateiconinfo.lub"
TIPI = {"COLOR_TITLE_BUFF": 0, "COLOR_TITLE_DEBUFF": 1, "COLOR_TITLE_TOGGLE": 2, "COLOR_TITLE_SYSTEM": 3}


def descrizioni(client):
    ini = configparser.ConfigParser()
    ini.read(client / "DATA.INI")
    for k in sorted(ini["Data"], key=int):
        dati = leggi_grf(client / ini["Data"][k], INFO)
        if dati is None:
            continue
        if dati[:4] == b"\x1bLua":
            sys.exit(f"{ini['Data'][k]}: stateiconinfo.lub e' compilato, serve quello della traduzione")
        print(f"descrizioni da {ini['Data'][k]}")
        return dati.decode("latin-1")
    sys.exit("stateiconinfo.lub non trovato nei GRF del client")


def numeri():
    """EFST_NOME -> numero, dall'enum del server"""
    testo = (RADICE / "src/map/status.hpp").read_text(encoding="utf-8", errors="replace")
    corpo = testo[testo.index("enum efst_type"):]
    corpo = corpo[corpo.index("{") + 1:corpo.index("};")]
    corpo = re.sub(r"//[^\n]*|/\*.*?\*/", "", corpo, flags=re.S)
    out, n = {}, -1
    for voce in corpo.split(","):
        m = re.match(r"\s*(\w+)\s*(?:=\s*(-?\d+))?\s*$", voce)
        if m:
            n = int(m.group(2)) if m.group(2) else n + 1
            out[m.group(1)] = n
    return out


def usati():
    out = set()
    for f in ("db/pre-re/status.yml", "db/import/status.yml"):
        p = RADICE / f
        if p.exists():
            out |= set(re.findall(r"^\s+Icon:\s*(EFST_\w+)", p.read_text(encoding="utf-8"), re.M))
    # icone mandate direttamente dal codice (Riding, Falcon...), non da uno stato
    for p in list((RADICE / "src/map").glob("*.cpp")) + list((RADICE / "src/custom").glob("*.*pp")):
        out |= set(re.findall(r"\bEFST_\w+", p.read_text(encoding="utf-8", errors="replace")))
    return out


def main():
    client = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(r"C:\ProjectNT\Client2022")
    testo, num, server = descrizioni(client), numeri(), usati()
    righe = {}
    for m in re.finditer(r"StateIconList\[EFST_IDs\.(EFST_\w+)\]\s*=\s*\{(.*?)(?=\nStateIconList\[|\Z)", testo, re.S):
        nome_efst, corpo = m.groups()
        t = re.search(r'descript\s*=\s*\{\s*\{\s*"((?:[^"\\]|\\.)*)"\s*(?:,\s*(\w+))?', corpo)
        if nome_efst not in num or num[nome_efst] < 0 or not t or not t.group(1).strip():
            continue
        nome = re.sub(r"\^[0-9a-fA-F]{6}", "", t.group(1)).strip()
        if "%" in nome or not nome.isascii():
            continue
        righe[num[nome_efst]] = (nome, TIPI.get(t.group(2), 0), 1 if nome_efst in server else 0)
    if len(righe) < 100:
        sys.exit(f"solo {len(righe)} stati letti: formato cambiato?")
    with open(USCITA, "w", encoding="ascii", newline="\n") as f:
        f.write("// Generato da tools/projectnt/buff_elenco.py: non modificare a mano. { efst, nome, tipo, usato }\n")
        for n, (nome, tipo, uso) in sorted(righe.items()):
            f.write(f'{{ {n}, "{nome}", {tipo}, {uso} }},\n')
    conta = [sum(1 for r in righe.values() if r[1] == t and r[2]) for t in range(4)]
    print(f"{len(righe)} stati, {sum(conta)} usati dal server: {conta[0]} buff, {conta[1]} debuff, {conta[2]} interruttori, {conta[3]} sistema")


if __name__ == "__main__":
    main()
