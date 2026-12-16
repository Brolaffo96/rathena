"""Analisi offline di tracce PresentMon con metriche v1."""
import csv
import math
import re
import statistics

from .protocol import WAIT, ticks, load, save, require, delays, digest

SPELLS = ("Gravitation", "Quagmire") * 6
ACTIVE_END = 3.5


def trace(path, meta):
    frames = []
    settings = None
    freq = meta["frequency"]
    if type(freq) is not int or freq <= 0:
        raise ValueError("Frequenza QPC non valida")
    with path.open(encoding="utf-8-sig", newline="") as src:
        for row in csv.DictReader(src):
            qpc = int(row["QPCTime"])
            ticks(qpc)
            ms = float(row["msBetweenPresents"])
            if int(row["SyncInterval"]) != 0:
                raise ValueError("SyncInterval diverso da zero")
            current = dict(pid=int(row["ProcessID"]), swap_chain=row["SwapChainAddress"],
                           allows_tearing=row["AllowsTearing"], present_mode=row["PresentMode"],
                           flags=row["PresentFlags"])
            if "pid" in meta and current["pid"] != meta["pid"]:
                raise ValueError("PID inatteso")
            if settings is not None and current != settings:
                raise ValueError("Presentazione variabile")
            settings = current
            if not math.isfinite(ms) or ms <= 0 or (frames and qpc <= frames[-1][0]):
                raise ValueError("Tempi non validi")
            # PresentMon v1 misura il tempo dal Present precedente in questa catena.
            if frames and abs((qpc - frames[-1][0]) * 1000 / freq - ms) > 0.01:
                raise ValueError("Traccia incompleta o frequenza QPC errata")
            frames.append((qpc, ms))
    if len(frames) < 2:
        raise ValueError("Traccia vuota")
    return frames, settings


def measure(frames, mark, freq, *, startup):
    def window(start, end):
        a, b = mark + start * freq, mark + end * freq
        if frames[0][0] > a or frames[-1][0] < b:
            raise ValueError("Finestra incompleta")
        values = [ms for qpc, ms in frames if a <= qpc < b]
        if not values:
            raise ValueError("Finestra vuota")
        return values

    active = sorted(window(0.5, ACTIVE_END))
    return dict(peak_ms=max(window(-0.05, 0.45)) if startup else None,
                fps=1000 / statistics.mean(active),
                p99_ms=active[math.ceil(len(active) * 0.99) - 1])


def validate_provenance(meta):
    """La provenienza dell'hardware deve essere completa e nel formato del capture."""
    for key in ("cpu", "gpu", "exe", "dll"):
        value = meta.get(key)
        if not isinstance(value, str) or not value.strip():
            raise ValueError(f"Provenienza mancante o vuota: {key}")
    for key in ("exe", "dll"):
        if not re.fullmatch(r"[0-9a-fA-F]{64}", meta[key]):
            raise ValueError(f"{key}: servono 64 cifre esadecimali per SHA-256")
    resolution = meta.get("resolution")
    if not isinstance(resolution, str) or not re.fullmatch(r"[1-9][0-9]*x[1-9][0-9]*", resolution):
        raise ValueError("resolution non valida: atteso WIDTHxHEIGHT con lati interi positivi")
    scale = meta.get("scale")
    if type(scale) not in (int, float) or not math.isfinite(scale) or scale <= 0:
        raise ValueError("scale deve essere un numero finito positivo")
    pid = meta.get("pid")
    if type(pid) is not int or pid <= 0:
        raise ValueError("pid deve essere un intero positivo")



def idle_check(root, meta):
    last = meta["start"]
    previous = None
    rates = []
    for name in ("reference", "idle"):
        frames, settings = trace(root / (name + ".csv"), meta)
        require(frames[0][0] > last and frames[-1][0] - frames[0][0] >= 5.95 * meta["frequency"],
                "Finestre di riposo incomplete o sovrapposte")
        require(settings["flags"] == settings["allows_tearing"] == "0"
                and settings["present_mode"] and settings["swap_chain"]
                and previous in (None, settings), "Presentazione incoerente")
        if not rates:
            first = frames[0][0]
        last, previous = frames[-1][0], settings
        rates.append(1000 / statistics.mean(ms for _, ms in frames))
    require(min(rates) > meta["hz"] * 1.05 and abs(rates[1] / rates[0] - 1) <= .05,
            "Riposo limitato o instabile")
    return rates, previous, last, first


def scores(rows):
    g, q = [dict((k, statistics.median(r[k] for r in group))
                 for k in ("fps", "p99_ms", "peak_ms")) for group in (rows[::2], rows[1::2])]
    loss = 100 * (q["fps"] - g["fps"]) / q["fps"]
    tail = g["p99_ms"] - q["p99_ms"]
    peak = statistics.median(a["peak_ms"] - b["peak_ms"] for a, b in zip(rows[::2], rows[1::2]))
    return dict(Gravitation=g, Quagmire=q, loss_pct=loss, tail_ms=tail, paired_peak_ms=peak,
                sustained_pass=loss <= 2 + 1e-9 and tail <= .2 + 1e-9, startup_pass=peak <= .5)


def analyze(root):
    meta = load(root / "run.json")
    require(meta["mode"] == "acceptance" and meta["recording"] is False, "Solo Release senza video")
    from .preflight import check
    seen = check(root, meta)["observed"]
    freq = meta["frequency"]
    rates, settings, last, first = idle_check(root, meta)
    frames, current = trace(root / "fields.csv", meta)
    require(current == settings and last < frames[0][0], "Presentazione o ordine errato")
    calibration = load(root / "calibration.json")
    offsets = delays(calibration, freq, meta["start"])
    require(calibration[-1]["recovered"] < first,
            "Calibrazione non separata")
    events = load(root / "events.json")
    require(len(events) == len(SPELLS), "Sei coppie complete obbligatorie")
    rows = []
    last = frames[0][0] + 6 * freq
    for i, (spell, event) in enumerate(zip(SPELLS, events)):
        t = event["enter"]
        mark = t + offsets[i % 2]
        require(type(t) is int and t >= last and event["spell"] == spell and event["mark"] == mark,
                "Sequenza, attesa o calibrazione errata")
        ticks(t, event["mark"], event["visible"], event["expired"], event["recovered"])
        require(all(type(event[k]) is int and 0 <= event[k] <= 435 * 337
                    for k in ("active_pixels", "expired_pixels", "recovered_pixels")),
                "Misura visiva non valida")
        require(event["expired"] >= mark + (9 if i % 2 == 0 else 10) * freq
                and event["visible"] < mark + 8 * freq, "Scadenza incompatibile")
        # I campioni fuori finestra provano la presenza e il successivo ritorno allo sfondo.
        require(mark + 3.52 * freq < event["visible"] < event["expired"] < event["recovered"]
                <= frames[-1][0] and event["active_pixels"] >= 1000
                and max(event["expired_pixels"], event["recovered_pixels"]) <= 300,
                "Campo assente o recupero incompleto")
        last = max(event["recovered"] + 1, mark + WAIT * freq)
        rows.append(dict(spell=spell, qpc=mark, onset="estimated", accepted="inferred",
                         created="inferred", enter=t, visible=event["visible"], expired=event["expired"],
                         recovered=event["recovered"], **measure(frames, mark, freq, startup=True)))
    require(frames[-1][0] >= events[-1]["expired"] + 2 * freq, "Coda assente")
    sensitivity = {}
    for delta in (-20, 20):
        sensitivity[str(delta)] = scores([
            measure(frames, row["qpc"] + delta * freq / 1000, freq, startup=True) for row in rows])
    inputs = ("manifest.json", "observed.json", "run.json", "events.json", "calibration.json", "reference.csv", "idle.csv", "fields.csv")
    return rows, dict(**scores(rows), conditions=meta, presentation=settings, reference_fps=rates[0],
                      observed=seen,
                      idle_fps=rates[1], delay_ms=[x * 1000 / freq for x in offsets],
                      sensitivity=sensitivity, hashes={p: digest(root / p) for p in inputs})


def report(root):
    rows, summary = analyze(root)
    require(not (root / "summary.json").exists(), "Rapporto già presente")
    with (root / "casts.csv").open("x", newline="") as dst:
        writer = csv.DictWriter(dst, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    save(root / "summary.json", summary)
    return summary
