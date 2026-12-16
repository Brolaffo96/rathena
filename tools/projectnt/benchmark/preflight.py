"""Confronta osservazioni indipendenti e profilo, senza acquisire testo o credenziali."""
from .protocol import SCENE, digest, load, profile, require, ticks


def check(root, meta):
    from .report import validate_provenance
    profile(meta)
    validate_provenance(meta)
    manifest, seen = load(root / "manifest.json"), load(root / "observed.json")
    for key in ("profile", "harness", "revision", "dll", "exe", "mode", "release"):
        require(manifest[key] == meta[key] and type(manifest[key]) is type(meta[key]),
                f"Manifest diverso: {key}")
    for key in (*SCENE, "pid", "exe", "dll", "scene_hash", "frequency", "hz", "cpu", "gpu"):
        require(seen[key] == meta[key] and type(seen[key]) is type(meta[key]), f"Scena diversa: {key}")
    require(seen["native_login"] is True and seen["foreground"] is True
            and seen["human_input"] is False and seen["isolated"] is True
            and seen["useskill"] is True, "Accesso, isolamento, focus o input non validi")
    ticks(seen["sp"], seen["gems"])
    required = dict(acceptance=8, stability=8).get(meta["mode"], 1)
    require(seen["sp"] >= 100 and seen["gems"] >= required, "Risorse insufficienti")
    if meta["mode"] in ("acceptance", "cold"):
        require(seen["interruptions"] == [] and seen["recording"] is False,
                "Serie interrotta o registrata")
    return dict(verified=True, mode=meta["mode"], profile=meta["profile"], observed=seen)


def engine(game):
    import configparser
    config = configparser.ConfigParser(interpolation=None)
    raw = (game / "projectnt_diagnosi.ini").read_bytes()
    config.read_string(raw.removeprefix(b"\xef\xbb\xbf").decode("latin1"))
    require(config.get("motore", "d3d11", fallback=None) == "1"
            and config.get("motore", "vsync", fallback=None) == "0", "Configurazione motore errata")


def live(root, meta):
    """Controllo Windows successivo al login, solo lettura."""
    import ctypes as c
    import json
    import subprocess
    from ctypes import wintypes as w
    from .workspace import private
    import os
    require(os.name == "nt", "Controllo dal vivo solo su Windows")
    check(root, meta)
    user, kernel = c.windll.user32, c.windll.kernel32
    user.GetForegroundWindow.restype = w.HWND
    user.SetThreadDpiAwarenessContext.restype = c.c_void_p
    old = user.SetThreadDpiAwarenessContext(c.c_void_p(-4))
    require(old, "DPI non verificati")
    try:
        hwnd = w.HWND(user.GetForegroundWindow())
        pid, rect = w.DWORD(), w.RECT()
        user.GetWindowThreadProcessId(hwnd, c.byref(pid))
        require(pid.value == meta["pid"] and user.GetClientRect(hwnd, c.byref(rect))
                and (rect.right, rect.bottom) == (1792, 1008), "PID o dimensioni errati")
        info = (w.DWORD * 2)(8, 0)
        require(user.GetLastInputInfo(info) and (kernel.GetTickCount() - info[1]) % 2**32 >= 5000,
                "Input recente")
        query = ("$ErrorActionPreference='Stop'; $p=Get-Process -Id " + str(pid.value)
                 + "; [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false); "
                 + "@{exe=$p.Path; dll=($p.Modules | Where-Object ModuleName -eq projectnt.dll).FileName}"
                 + " | ConvertTo-Json")
        result = json.loads(subprocess.check_output(["powershell.exe", "-NoProfile", "-Command", query],
                                                    encoding="utf-8"))
        game = private(root / "client")
        engine(game)
        freq = c.c_longlong()
        require(kernel.QueryPerformanceFrequency(c.byref(freq)) and freq.value == meta["frequency"],
                "Frequenza QPC diversa")
        for key, name in (("exe", "ProjectNT.exe"), ("dll", "projectnt.dll")):
            path = private(result[key])
            require(path == game / name and digest(path) == meta[key], f"Binario errato: {key}")
        current = (w.DWORD * 2)(8, 0)
        require(user.GetForegroundWindow() == hwnd.value and user.GetLastInputInfo(current)
                and current[1] == info[1], "Focus o input cambiati")
        return dict(pid=pid.value, last_input=info[1], window=hwnd.value)
    finally:
        user.SetThreadDpiAwarenessContext(c.c_void_p(old))
