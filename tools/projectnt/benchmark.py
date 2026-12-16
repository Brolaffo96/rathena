"""Prontera, PresentMon 1.10. Vedi client/test_prestazioni.md."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
from benchmark import cli
from benchmark.report import measure, trace, validate_provenance
from benchmark.protocol import WAIT
import statistics
import subprocess
import time


SPELLS = ("Gravitation", "Quagmire") * 6



def save(path, data):
    path.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def preflight(root, meta, *, baseline=False):
    frames, settings = trace(root / "idle.csv", meta)
    hz, freq = meta["hz"], meta["frequency"]
    if not 0 < hz < 1000 or frames[-1][0] - frames[0][0] < 3 * freq:
        raise ValueError("Frequenza errata o traccia a riposo incompleta")
    fps = 1000 / statistics.mean(ms for _, ms in frames)
    print(f"Riposo {fps:.2f} FPS, schermo {hz} Hz")
    if fps <= hz * 1.05:
        raise ValueError("Possibile limite FPS o margine insufficiente")
    if not baseline:
        reference = meta.get("reference_fps")
        if (type(reference) not in (int, float) or not math.isfinite(reference) or reference <= 0):
            raise ValueError("reference_fps obbligatorio, numero finito positivo")
        if abs(fps - reference) > 0.05 * reference:
            raise ValueError(f"Riposo {fps:.2f} FPS oltre il 5% da reference_fps {reference}")
    return fps, settings, frames[-1][0]


def validate_timing(meta, first_qpc):
    if not isinstance(meta.get("source"), str) or not meta["source"].strip():
        raise ValueError("Descrivere in source come sono stati ottenuti i marcatori")
    marks, freq = meta["marks"], meta["frequency"]
    if not isinstance(marks, list) or any(type(t) is not int for t in marks):
        raise ValueError("Servono marcatori QPC interi")
    if len(marks) != len(SPELLS) or any(b - a < WAIT * freq for a, b in zip(marks, marks[1:])):
        raise ValueError("Servono sei coppie distanziate di almeno 10 secondi per lancio")
    timing = meta.get("timing")
    commands, delay_ms = meta.get("commands"), meta.get("delay_ms")
    if timing == "manual":
        if marks[0] < first_qpc:
            raise ValueError("Marcatore manuale fuori traccia")
        if commands is not None or delay_ms is not None:
            raise ValueError("timing manual non ammette commands o delay_ms")
    elif timing == "calibrated":
        if (not isinstance(commands, list) or len(commands) != len(marks)
                or any(type(c) is not int for c in commands)
                or any(a >= b for a, b in zip(commands, commands[1:]))
                or not isinstance(delay_ms, list) or len(delay_ms) != 2
                or not all(type(d) in (int, float)
                           and math.isfinite(d) and d > 0 for d in delay_ms)):
            raise ValueError("timing calibrated richiede 12 comandi interi e due delay_ms positivi finiti")
        if any(t != c + round(delay_ms[i % 2] * freq / 1000) for i, (t, c) in enumerate(zip(marks, commands))):
            raise ValueError("Comandi non coerenti con i marcatori: verifica la calibrazione")
        if commands[0] < first_qpc:
            raise ValueError("Primo comando fuori traccia")
        if any(c < t + WAIT * freq for t, c in zip(marks, commands[1:])):
            raise ValueError("Comando durante la misura del campo precedente")
    else:
        raise ValueError(f"timing obbligatorio: usa calibrated o manual, ricevuto {timing!r}")
    return timing


def report(root):
    meta = json.loads((root / "run.json").read_text(encoding="utf-8-sig"))
    if "harness" in meta:
        raise ValueError("Usare il comando dedicato del protocollo versionato")
    if meta.get("recording") is not False:
        raise ValueError("report richiede recording esplicito false (--no-recording)")
    validate_provenance(meta)
    idle, settings, idle_end = preflight(root, meta)
    frames, current = trace(root / "fields.csv", meta)
    if idle_end >= frames[0][0]:
        raise ValueError("Il riposo deve terminare prima della traccia delle magie")
    if current != settings:
        raise ValueError("Presentazione diversa dal riposo")
    timing = validate_timing(meta, frames[0][0])
    marks, freq = meta["marks"], meta["frequency"]
    rows = [dict(spell=spell, qpc=t, **measure(frames, t, freq, startup=timing == "calibrated"))
            for spell, t in zip(SPELLS, marks)]
    summary = dict(mode="exploratory", idle_fps=idle, recording=meta["recording"], reference_fps=meta["reference_fps"],
                   timing=timing, source=meta["source"], sync_interval=0, **settings)
    summary.update({key: meta[key] for key in ("cpu", "gpu", "exe", "dll", "resolution", "scale", "pid")})
    for spell in dict.fromkeys(SPELLS):
        summary[spell] = {
            key: statistics.median(r[key] for r in rows if r["spell"] == spell)
            for key in ("peak_ms", "fps", "p99_ms") if rows[0][key] is not None
        }
    with (root / "casts.csv").open("w", newline="") as dst:
        writer = csv.DictWriter(dst, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    save(root / "summary.json", summary)
    print(json.dumps(summary, indent=2))


def capture(args):
    import ctypes as ct
    from ctypes import wintypes
    import winsound

    # Usa solo i moduli del PID scelto. Non leggere righe di comando o dati di accesso.
    query = r"""
    $ErrorActionPreference = 'Stop'
    $p = Get-Process -Id PID_NUMBER
    $dll = $p.Modules | Where-Object ModuleName -eq 'projectnt.dll'
    if (!$dll) { throw 'projectnt.dll non caricata' }
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
    @{exe=$p.Path; dll=$dll.FileName; cpu=$env:PROCESSOR_IDENTIFIER} | ConvertTo-Json
    """
    meta = json.loads(subprocess.check_output([
        "powershell.exe", "-NoProfile", "-Command", query.replace("PID_NUMBER", str(args.pid))
    ], encoding="utf-8"))
    for key in ("exe", "dll"):
        with Path(meta[key]).open("rb") as binary:
            meta[key] = hashlib.file_digest(binary, "sha256").hexdigest()
    root = args.root
    root.mkdir(parents=True)
    kernel = ct.WinDLL("kernel32", use_last_error=True)
    user = ct.WinDLL("user32", use_last_error=True)
    freq = ct.c_longlong()
    if not kernel.QueryPerformanceFrequency(ct.byref(freq)):
        raise ct.WinError(ct.get_last_error())
    meta.update(pid=args.pid, frequency=freq.value, hz=args.hz, gpu=args.gpu,
                resolution=args.resolution, scale=args.scale, source="manual Ctrl+F8", marks=[],
                timing="manual", recording=False, reference_fps=args.reference_fps)
    validate_provenance(meta)
    save(root / "run.json", meta)

    def command(name, seconds):
        return [args.presentmon, "-process_id", str(args.pid), "-qpc_time", "-no_top",
                "-timed", str(seconds), "-terminate_after_timed", "-terminate_on_proc_exit",
                "-output_file", root / (name + ".csv")]

    print("Torna in gioco entro 5 s. Attendi il segnale dopo il riposo.", flush=True)
    time.sleep(5)
    subprocess.run(command("idle", 6), check=True, timeout=30)
    preflight(root, meta)
    # MOD_CONTROL | MOD_NOREPEAT. Solo la combinazione registrata genera WM_HOTKEY.
    if not user.RegisterHotKey(None, 1, 0x4002, 0x77):
        raise ct.WinError(ct.get_last_error())
    try:
        with subprocess.Popen(command("fields", 180)) as proc:
            try:
                time.sleep(2)
                if proc.poll() is None:
                    winsound.MessageBeep()
                msg = wintypes.MSG()
                tick = ct.c_longlong()
                while proc.poll() is None:
                    if user.PeekMessageW(ct.byref(msg), None, 0x312, 0x312, 1):
                        if not kernel.QueryPerformanceCounter(ct.byref(tick)):
                            raise ct.WinError(ct.get_last_error())
                        meta["marks"].append(tick.value)
                        save(root / "run.json", meta)
                        print("Comparsa", len(meta["marks"]), tick.value, flush=True)
                    time.sleep(0.002)
                if proc.returncode:
                    raise ValueError(f"PresentMon: {proc.returncode}")
            finally:
                if proc.poll() is None:
                    proc.terminate()
    finally:
        user.UnregisterHotKey(None, 1)
    report(root)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True, dest="command")
    cli.configure(commands)
    commands.add_parser("report").add_argument("root", type=Path)
    check = commands.add_parser("check")
    check.add_argument("root", type=Path)
    check.add_argument("--hz", type=float, required=True)
    check.add_argument("--frequency", type=int, required=True)
    check.add_argument("--reference-fps", type=float)
    live = commands.add_parser("capture")
    live.add_argument("root", type=Path)
    live.add_argument("--presentmon", type=Path, required=True)
    live.add_argument("--pid", type=int, required=True)
    live.add_argument("--hz", type=float, required=True)
    live.add_argument("--gpu", required=True)
    live.add_argument("--resolution", required=True)
    live.add_argument("--scale", type=float, required=True)
    live.add_argument("--no-recording", action="store_true", required=True)
    live.add_argument("--reference-fps", type=float, required=True)
    args = parser.parse_args()
    try:
        if hasattr(args, "handler"):
            print(json.dumps(args.handler(args), indent=2, allow_nan=False))
        elif args.command == "capture":
            capture(args)
        elif args.command == "check":
            preflight(args.root, vars(args), baseline=args.reference_fps is None)
        else:
            report(args.root)
    except (OSError, ValueError, KeyError, TypeError, IndexError, OverflowError, subprocess.SubprocessError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
