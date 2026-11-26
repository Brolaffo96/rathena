"""Crea ProjectNT.exe (o una variante di prova) dall'eseguibile originale con WARP_console.

Uso:
    python tools/projectnt/client/crea_eseguibile.py
        ProjectNT.exe con la sessione ProjectNT_2022.yml (e il font scelto qui sotto in FONT)
    python tools/projectnt/client/crea_eseguibile.py NOME "Font" [ALTEZZA_IN_PIU]
        variante di prova ProjectNT_NOME.exe con quel font (es. Tahoma 1)

Il font si cambia con le patch WARP CustomFontName + CustomFontCharset (ANSI: con il set coreano
del langtype 0 Windows ripiega su un font coreano, Gulim, poco leggibile) + CustomFontHgtOffset.
Gli input vanno nella sezione inputs della sessione come testo esadecimale: il nome del font e il
charset come stringhe con \\0 finale, l'altezza come un byte (02 = +2).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

QUI = Path(__file__).resolve().parent
SESSIONE = QUI / "ProjectNT_2022.yml"
WARP = Path("C:/ProjectNT/WARP")
CLIENT = Path("C:/ProjectNT/Client2022")
ORIGINALE = CLIENT / "2022-04-06_Ragexe_1648707856.exe"
FONT = None  # es. ("Tahoma", 0) quando il gruppo ha scelto; None = font predefinito del client


def input_testo(nome, valore):
    return (f"    ${nome}:\n        data: '{(valore.encode('ascii') + bytes(1)).hex()}'\n"
            f"        display: \"{valore}\"\n        type: 10\n    \n")


def sessione_con_font(font, altezza):
    t = SESSIONE.read_text(encoding="utf-8")
    inp = input_testo("newFont", font) + input_testo("newFontCharset", "ANSI")
    patch = ["CustomFontName", "CustomFontCharset"]
    if altezza:
        inp += (f"    $fontHgtOff:\n        data: '{altezza & 0xFF:02x}'\n"
                f"        display: \"{altezza}\"\n        type: 10\n    \n")
        patch.append("CustomFontHgtOffset")
    t = t.replace("inputs:\n", "inputs:\n" + inp, 1).rstrip("\n") + "\n"
    return t + "".join(f"    - {p}\n" for p in patch)


def crea(uscita, font=None, altezza=0):
    with tempfile.TemporaryDirectory() as tmp:
        ses = SESSIONE
        if font:
            ses = Path(tmp) / "sessione.yml"
            ses.write_text(sessione_con_font(font, altezza), encoding="utf-8", newline="\n")
        r = subprocess.run([str(WARP / "win32" / "WARP_console.exe"), "-using", str(ses),
                            "-from", str(ORIGINALE), "-to", str(uscita)],
                           cwd=WARP, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode != 0 or "Cancelled" in r.stdout:
        sys.exit(f"WARP non ha applicato tutto ({r.returncode})")


if __name__ == "__main__":
    if len(sys.argv) > 2:
        crea(CLIENT / f"ProjectNT_{sys.argv[1]}.exe", sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 0)
    else:
        crea(CLIENT / "ProjectNT.exe", *(FONT or (None, 0)))
