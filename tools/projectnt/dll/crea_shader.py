"""Project NT: compila gli shader del motore Direct3D 11 (motore_shader.hlsl) in motore_shader.inc.

Gli shader compilati (bytecode) finiscono dentro projectnt.dll: il gioco non ha bisogno di d3dcompiler_47.dll,
che su alcuni Windows (7, versioni "alleggerite") manca e lasciava il motore Classic.
Usa fxc.exe del Windows SDK (installato con Visual Studio). Lo lancia Visual Studio da solo quando
motore_shader.hlsl cambia (CustomBuild in projectnt_dll.vcxproj); a mano: python crea_shader.py
"""
import glob
import os
import subprocess
import sys
import tempfile
from pathlib import Path

QUI = Path(__file__).resolve().parent
SORGENTE = QUI / "motore_shader.hlsl"
USCITA = QUI / "motore_shader.inc"

# (funzione nel file .hlsl, modello, nome dell'array nel .inc)
SHADER = [
    ("vs", "vs_4_0", "SHADER_VS"),
    ("ps", "ps_4_0", "SHADER_PS"),
    ("ps_piatto", "ps_4_0", "SHADER_PS_PIATTO"),
    ("vs_strato", "vs_4_0", "SHADER_VS_STRATO"),
    ("ps_strato", "ps_4_0", "SHADER_PS_STRATO"),
    ("ps_luci", "ps_4_0", "SHADER_PS_LUCI"),
    ("vs_ombra", "vs_4_0", "SHADER_VS_OMBRA"),
    ("ps_ombra", "ps_4_0", "SHADER_PS_OMBRA"),
    ("vs_ombra_punto", "vs_4_0", "SHADER_VS_OMBRA_PUNTO"),
    ("ps_ombra_punto", "ps_4_0", "SHADER_PS_OMBRA_PUNTO"),
]


def trova_fxc():
    radice = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Windows Kits", "10", "bin")
    candidati = sorted(glob.glob(os.path.join(radice, "10.*", "x64", "fxc.exe")),
                       key=lambda p: [int(x) for x in Path(p).parent.parent.name.split(".")])
    if not candidati:
        sys.exit("crea_shader.py: fxc.exe non trovato (serve il Windows SDK di Visual Studio)")
    return candidati[-1]


def main():
    fxc = trova_fxc()
    righe = ["// Generato da crea_shader.py da motore_shader.hlsl: non modificare a mano.", ""]
    with tempfile.TemporaryDirectory() as tmp:
        for entrata, modello, nome in SHADER:
            uscita = Path(tmp) / f"{entrata}.cso"
            esito = subprocess.run([fxc, "/nologo", "/O3", "/T", modello, "/E", entrata, "/Fo", str(uscita),
                                    str(SORGENTE)], capture_output=True, text=True)
            if esito.returncode != 0:
                sys.exit(f"crea_shader.py: shader {entrata} non compilato\n{esito.stdout}{esito.stderr}")
            dati = uscita.read_bytes()
            righe.append(f"const unsigned char {nome}[{len(dati)}] = {{")
            for i in range(0, len(dati), 20):
                righe.append("\t" + ", ".join(f"0x{b:02x}" for b in dati[i:i + 20]) + ",")
            righe.append("};")
            righe.append("")
    testo = "\r\n".join(righe)
    if not USCITA.exists() or USCITA.read_bytes() != testo.encode("ascii"):
        USCITA.write_bytes(testo.encode("ascii"))
    print(f"crea_shader.py: {len(SHADER)} shader in {USCITA.name} ({Path(fxc).parent.parent.name})")


if __name__ == "__main__":
    main()
