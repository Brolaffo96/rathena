"""Crea ProjectNT.exe (o una variante di prova) dall'eseguibile originale con WARP_console.

Uso:
    python tools/projectnt/client/crea_eseguibile.py
        ProjectNT.exe con la sessione ProjectNT_2022.yml (e il font scelto qui sotto in FONT) che carica la nostra
        estensione projectnt.dll (dal 05/12/2026, per la patch agli amici) e copia la DLL compilata nel client
    python tools/projectnt/client/crea_eseguibile.py --senza-dll
        ProjectNT_SenzaDLL.exe: come prima del 05/12/2026, senza l'estensione (per capire se un problema e' della DLL)
    python tools/projectnt/client/crea_eseguibile.py NOME "Font" [ALTEZZA_IN_PIU]
        variante di prova ProjectNT_NOME.exe con quel font (es. Tahoma 1)
    python tools/projectnt/client/crea_eseguibile.py --dll
        ProjectNT_DLL.exe, uguale a ProjectNT.exe (la usa Simone per le prove; patch WARP CustomDLL con
        tools/projectnt/dll/projectnt_dll.yml).

Il font si cambia con le patch WARP CustomFontName + CustomFontCharset (ANSI: con il set coreano
del langtype 0 Windows ripiega su un font coreano, Gulim, poco leggibile) + CustomFontHgtOffset.
Gli input vanno nella sezione inputs della sessione come testo esadecimale: il nome del font e il
charset come stringhe con \\0 finale. L'altezza WARP la scrive sbagliata (sempre +16): lo script
la corregge dopo, direttamente nell'eseguibile (vedi ADD_ALTEZZA). Niente spessore (CustomFont*Weight):
WARP_console genera codice non valido con quei valori.
Dopo aver rifatto ProjectNT.exe: se serve, disattiva_dpi.py NON va applicato (scartato).
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

QUI = Path(__file__).resolve().parent
SESSIONE = QUI / "ProjectNT_2022.yml"
WARP = Path("C:/ProjectNT/WARP")
CLIENT = Path("C:/ProjectNT/Client2022")
ORIGINALE = CLIENT / "2022-04-06_Ragexe_1648707856.exe"
# Font scelto il 27/11/2026: Tahoma, 2 pixel piu' alto (le cifre della barra HP/SP si tagliano appena
# in alto: si sistemera' con l'estensione del client). None = font predefinito del client.
FONT = ("Tahoma", 2)
# Estensione del client (tools/projectnt/dll): specifica della patch CustomDLL e DLL compilata (Release/Win32)
DLL_DIR = QUI.parent / "dll"
DLL_SPEC = DLL_DIR / "projectnt_dll.yml"
DLL_FILE = DLL_DIR / "bin" / "Release" / "projectnt.dll"

# WARP_console scrive male i valori numerici della sessione: l'altezza in piu' esce sempre +16.
# Si corregge dopo, nel codice che WARP aggiunge: mov eax,[esp+4] / add eax,XX / mov [esp+4],eax
ADD_ALTEZZA = bytes.fromhex("8b44240483c0")
DOPO_ALTEZZA = bytes.fromhex("89442404")


def input_testo(nome, valore):
    return (f"    ${nome}:\n        data: '{(valore.encode('ascii') + bytes(1)).hex()}'\n"
            f"        display: \"{valore}\"\n        type: 10\n    \n")


def sessione_con_font(font, altezza, dll=False):
    t = SESSIONE.read_text(encoding="utf-8")
    inp, patch = "", []
    if font:
        inp += input_testo("newFont", font) + input_testo("newFontCharset", "ANSI")
        patch += ["CustomFontName", "CustomFontCharset"]
    if dll:
        # Input di tipo file: WARP vuole solo il percorso (display), come $translationFile
        inp += (f"    $customDLL:\n        data: ''\n        display: \"{DLL_SPEC.as_posix()}\"\n"
                f"        type: 10\n    \n")
        patch.append("CustomDLL")
    if font and altezza:
        inp += (f"    $fontHgtOff:\n        data: '{altezza & 0xFF:02x}'\n"
                f"        display: \"{altezza}\"\n        type: 10\n    \n")
        patch.append("CustomFontHgtOffset")
    t = t.replace("inputs:\n", "inputs:\n" + inp, 1).rstrip("\n") + "\n"
    return t + "".join(f"    - {p}\n" for p in patch)


def crea(uscita, font=None, altezza=0, dll=False):
    if dll and not DLL_FILE.exists():
        sys.exit(f"Manca {DLL_FILE}: compila prima tools/projectnt/dll/projectnt_dll.vcxproj (Release / Win32)")
    with tempfile.TemporaryDirectory() as tmp:
        ses = SESSIONE
        if font or dll:
            ses = Path(tmp) / "sessione.yml"
            ses.write_text(sessione_con_font(font, altezza, dll), encoding="utf-8", newline="\n")
        r = subprocess.run([str(WARP / "win32" / "WARP_console.exe"), "-using", str(ses),
                            "-from", str(ORIGINALE), "-to", str(uscita)],
                           cwd=WARP, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode != 0 or "Cancelled" in r.stdout:
        sys.exit(f"WARP non ha applicato tutto ({r.returncode})")
    if font and altezza:
        dati = bytearray(Path(uscita).read_bytes())
        i = dati.find(ADD_ALTEZZA)
        assert i >= 0 and dati.count(ADD_ALTEZZA) == 1, "codice dell'altezza non trovato"
        j = i + len(ADD_ALTEZZA)
        assert dati[j + 1:j + 1 + len(DOPO_ALTEZZA)] == DOPO_ALTEZZA, "codice dell'altezza inatteso"
        dati[j] = altezza & 0xFF
        Path(uscita).write_bytes(bytes(dati))
        print(f"Altezza del font corretta a +{altezza}")
    # Stella del critico anche sul totale del doppio colpo critico (Evolved Sidewinder)
    import patch_doppio_critico
    dati = bytearray(Path(uscita).read_bytes())
    if patch_doppio_critico.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Stella del critico sul totale del doppio colpo applicata")
    # Aspetto dello Stylist (terza/quarta classe) solo come sprite, senza cambiare le schede delle skill
    import patch_aspetto
    dati = bytearray(Path(uscita).read_bytes())
    if patch_aspetto.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Aspetto dello Stylist solo come sprite applicato")
    # Colore (palette) che non esiste: si usa il colore 0 invece di chiudere il gioco
    import patch_palette
    dati = bytearray(Path(uscita).read_bytes())
    if patch_palette.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Colore mancante = colore normale applicato")
    # Titolo su una riga sua sopra il nome (invece di "[Titolo] Nome")
    import patch_titolo
    dati = bytearray(Path(uscita).read_bytes())
    if patch_titolo.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Titolo sopra il nome applicato")
    # Avanzamento delle quest di caccia ("Mostro [ n / tot ]") piu' in alto, sopra la testa
    import patch_caccia
    dati = bytearray(Path(uscita).read_bytes())
    if patch_caccia.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Avanzamento delle quest di caccia piu' in alto applicato")
    # Tasto tenuto premuto = la skill si rilancia anche per Call Spirits (prima solo Rolling Cutter)
    import patch_continuo
    dati = bytearray(Path(uscita).read_bytes())
    if patch_continuo.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Uso continuo delle skill (tasto tenuto premuto) applicato")
    # Mercato: Import automatico nella finestra del Vending quando si modifica il negozio
    import patch_import
    dati = bytearray(Path(uscita).read_bytes())
    if patch_import.applica(dati):
        Path(uscita).write_bytes(bytes(dati))
        print("Import automatico nella modifica del negozio applicato")

    # Large Address Aware (09/12/2026): il gioco e' a 32 bit e senza questo bit ha solo 2 GB di indirizzi. Col motore
    # nuovo il driver NVIDIA (NvMemMapStorage.dll) mappa file di cache da 512 MB e, senza spazio, si chiudeva con
    # 0xc0000005. Con il bit, su Windows a 64 bit, gli indirizzi diventano 4 GB.
    import struct
    dati = bytearray(Path(uscita).read_bytes())
    pe = struct.unpack_from("<I", dati, 0x3c)[0]
    car = struct.unpack_from("<H", dati, pe + 22)[0]
    struct.pack_into("<H", dati, pe + 22, car | 0x20)
    Path(uscita).write_bytes(bytes(dati))
    print("Large Address Aware (4 GB di indirizzi) applicato")


    if dll:
        shutil.copy2(DLL_FILE, CLIENT / DLL_FILE.name)
        print(f"{DLL_FILE.name} copiata in {CLIENT}")


if __name__ == "__main__":
    if sys.argv[1:] == ["--dll"]:
        crea(CLIENT / "ProjectNT_DLL.exe", *(FONT or (None, 0)), dll=True)
    elif sys.argv[1:] == ["--senza-dll"]:
        crea(CLIENT / "ProjectNT_SenzaDLL.exe", *(FONT or (None, 0)))
    elif len(sys.argv) > 2:
        crea(CLIENT / f"ProjectNT_{sys.argv[1]}.exe", sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 0)
    else:
        crea(CLIENT / "ProjectNT.exe", *(FONT or (None, 0)), dll=True)
