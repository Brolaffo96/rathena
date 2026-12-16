"""Verifica in una copia temporanea da x86 Native Tools di Visual Studio."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

TESTS = Path(__file__).resolve().parent
DLL = TESTS.parent


def build(work, toolset):
    for path in DLL.iterdir():
        if path.suffix in {".py", ".cpp", ".hpp", ".inc", ".hlsl", ".def", ".vcxproj"}:
            shutil.copyfile(path, work / path.name)
    shader = work / "motore_shader.inc"
    expected = shader.read_text(encoding="ascii")
    shader.unlink()
    subprocess.run([sys.executable, "crea_shader.py"], cwd=work, check=True)
    if shader.read_text(encoding="ascii") != expected:
        sys.exit("motore_shader.inc non aggiornato. Rigenerare con crea_shader.py")
    cmd = ["msbuild", "projectnt_dll.vcxproj", "/nologo", "/verbosity:minimal",
           "/p:Configuration=Release", "/p:Platform=Win32"]
    if toolset:
        cmd.append("/p:PlatformToolset=" + toolset)
    subprocess.run(cmd, cwd=work, check=True)
    if not (work / "bin/Release/projectnt.dll").is_file():
        sys.exit("DLL Release Win32 mancante")


def rendering(work):
    # Compilare le funzioni della DLL con un dispositivo fittizio, senza duplicarle.
    source = (work / "motore_dispositivo.cpp").read_text(encoding="utf-8")

    def extract(name, start, stop):
        def position(pattern):
            matches = list(re.finditer(pattern, source))
            if len(matches) != 1:
                sys.exit(f"Confini di {name} cambiati in motore_dispositivo.cpp")
            return matches[0].start()

        a, b = position(start), position(stop)
        if a >= b:
            sys.exit(f"Ordine inatteso delle funzioni di {name}")
        line = source.count("\n", 0, a) + 1
        (work / name).write_text(f'#line {line} "motore_dispositivo.cpp"\n' + source[a:b],
                                 encoding="utf-8")

    draw = r"const\s+VoceCampo\s*\*\s*Dispositivo::disegna_campo\s*\("
    extract("campo.inc", r"struct\s+VerticeCampo\s*\{", draw)
    extract("vertici.inc", r"bool\s+Dispositivo::carica_vertici\s*\(",
            r"HRESULT\s+Dispositivo::DrawPrimitive\s*\(")
    extract("disegno.inc", draw, r"namespace\s*\{\s*const\s+VoceCampo\s*\*\s*__fastcall\s+gruppo_campo\b")
    extract("marcatura.inc", r"void\s+fine_campo\s*\(\s*\)\s*\{", r"HRESULT\s+Direct3D::CreateDevice\s*\(")
    for test in ("render", "warp"):
        subprocess.run(["cl", "/nologo", "/std:c++17", "/EHsc", "/utf-8", "/O2", "/I.",
                        TESTS / (test + ".cpp")], cwd=work, check=True)
        subprocess.run([work / (test + ".exe")], cwd=work, check=True, timeout=60)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolset", choices=["v143", "v145"])
    parser.add_argument("--export", type=Path, help="nuova cartella per la DLL verificata")
    args = parser.parse_args()
    if args.export and args.export.exists():
        parser.error("Scegliere una nuova cartella di destinazione")
    obj = DLL / "obj"
    obj.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=obj) as tmp:
        work = Path(tmp)
        build(work, args.toolset)
        rendering(work)
        if args.export:
            args.export.mkdir(parents=True)
            shutil.copyfile(work / "bin/Release/projectnt.dll", args.export / "projectnt.dll")


if __name__ == "__main__":
    main()
