"""Copia isolata. Il sigillo restituito da prepare resta fuori dalla copia."""
import os
from pathlib import Path
import re
import shutil
import subprocess

from .protocol import MODES, PROFILE, VERSION, digest, load, require, save


def private(path):
    path = Path(path).absolute()
    require(".." not in path.parts, "Percorso ambiguo")
    for p in (path, *path.parents):
        require(not p.is_symlink() and not p.is_junction() and not (p / ".git").exists(),
                "Usare una cartella privata senza collegamenti e fuori da Git")
    return path.resolve()


def inventory(base):
    require(base.is_dir(), "Cartella mancante")
    files = {}
    for folder, dirs, names in base.walk(on_error=raise_error):
        require(all(name.lower() != ".git" for name in dirs + names), "Repository nella copia")
        for name in dirs + names:
            path = folder / name
            require(not path.is_symlink() and not path.is_junction(), "Collegamento inatteso")
            if name in names:
                require(path.is_file(), "File speciale")
                files[path.relative_to(base).as_posix()] = path
    return files


def raise_error(error):
    raise error


def prepare(original, root, dll, expected, exe, revision, mode, release):
    original, root = private(original), private(root)
    require(not root.exists() and root.parent.is_dir() and not root.is_relative_to(original),
            "Destinazione nuova e separata obbligatoria")
    require(re.fullmatch("[0-9a-f]{40}", revision) and mode in MODES
            and (release or mode == "diagnostic") and digest(dll) == expected
            and digest(original / "ProjectNT.exe") == exe, "Manifest non verificato")
    files = inventory(original)
    total = sum(p.stat().st_size for p in files.values()) + dll.stat().st_size
    require(shutil.disk_usage(root.parent).free >= total + 1024**3, "Spazio insufficiente")
    root.mkdir()
    game = root / "client"
    game.mkdir()
    hashes = {}
    for name, path in files.items():
        hashes[name] = digest(path)
        if (path.name.lower() in ("projectnt.dll", "grid7.csv")
                or path.name.lower().startswith("stages.") or path.suffix.lower() in (".log", ".dmp")):
            continue
        target = game / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
        require(digest(target) == hashes[name], "Copia errata")
    shutil.copyfile(dll, game / "projectnt.dll")
    require(digest(game / "projectnt.dll") == expected and digest(game / "ProjectNT.exe") == exe,
            "Binari inattesi")
    save(root / "manifest.json", dict(profile=PROFILE, harness=VERSION, revision=revision,
                                      dll=expected, exe=exe, release=release, mode=mode))
    receipt = root / "original.json"
    save(receipt, dict(root=str(root), path=str(original), files=hashes,
                       manifest=digest(root / "manifest.json"), identity=game.stat().st_ino))
    return dict(seal=digest(receipt), bytes_required=total)


def inactive():
    require(os.name == "nt", "Rilascio solo su Windows")
    shell = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
    subprocess.run([shell, "-NoProfile", "-NonInteractive", "-Command",
                    "$ErrorActionPreference='Stop'; if (Get-Process | Where-Object ProcessName -eq ProjectNT) {exit 1}"],
                   check=True, creationflags=subprocess.CREATE_NO_WINDOW)


def verify(root, seal, reclaim=False):
    root = private(root)
    receipt = root / "original.json"
    require(digest(receipt) == seal, "Sigillo errato")
    baseline = load(receipt)
    original = private(baseline["path"])
    game = private(root / "client")
    require(str(root) == baseline["root"] and game.stat().st_ino == baseline["identity"]
            and digest(root / "manifest.json") == baseline["manifest"]
            and not root.is_relative_to(original) and not original.is_relative_to(root),
            "Cartella estranea o manifest cambiato")
    files = inventory(original)
    require({name: digest(path) for name, path in files.items()} == baseline["files"],
            "Installazione originale cambiata")
    candidates = []
    for name, path in inventory(game).items():
        if (path.suffix.lower() == ".grf" and name in files and path.stat().st_nlink == 1
                and not path.samefile(files[name]) and digest(path) == baseline["files"][name]):
            candidates.append((name, path, path.stat().st_size))
    size = sum(entry[2] for entry in candidates)
    if reclaim:
        inactive()
        for name, path, _ in candidates:
            require(private(path).is_relative_to(game) and game.stat().st_ino == baseline["identity"]
                    and path.stat().st_nlink == 1 and not path.samefile(files[name])
                    and digest(path) == digest(files[name]) == baseline["files"][name], "Archivio cambiato")
            inactive()
            path.unlink()
    return dict(originals=len(files), duplicate_bytes=size, reclaimed_bytes=size if reclaim else 0)
