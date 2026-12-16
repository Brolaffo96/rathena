"""Comandi del protocollo versionato. Nessun avvio o invio di tasti."""
from pathlib import Path
import time

from . import compare, preflight, report, stability, workspace
from .protocol import MODES, delays, load, require, save, ticks
from .session import transitions, validate_journal


def configure(commands):
    for name in (*MODES, "calibrate", "preflight", "compare", "prepare", "verify"):
        p = commands.add_parser(name)
        p.add_argument("root", type=Path)
        p.set_defaults(handler=run)
        if name == "prepare":
            p.add_argument("original", type=Path)
            p.add_argument("dll", type=Path)
            for flag in ("expected", "exe", "revision"):
                p.add_argument("--" + flag, required=True)
            p.add_argument("--mode", choices=MODES, required=True)
            p.add_argument("--release", action="store_true")
        elif name == "verify":
            p.add_argument("--seal", required=True)
            p.add_argument("--reclaim", action="store_true")
        elif name == "compare":
            p.add_argument("candidate", type=Path)
        elif name == "preflight":
            p.add_argument("--live", action="store_true")
            p.add_argument("--idle", action="store_true",
                           help="Verifica calibrazione, riferimento e riposo prima dei lanci")


def comparison(root, other):
    a, b = (load(p / "summary.json") for p in (root, other))
    x, y = a["conditions"], b["conditions"]
    require(x["mode"] == y["mode"], "Modalità diverse")
    diff = compare.differences(x, y)
    changes = sorted(set(diff) - {"revision", "dll", "pid", "start"})
    result = dict(differences=diff, review=changes,
                  observations=compare.differences(a["observed"], b["observed"]))
    if x["mode"] == "visual":
        result.update(compare.compare(a, b))
    elif x["mode"] == "acceptance":
        result["presentation"] = compare.differences(a["presentation"], b["presentation"])
        result["delta"] = {spell: {k: b[spell][k] - a[spell][k] for k in a[spell]}
                           for spell in ("Gravitation", "Quagmire")}
        result["idle_change_pct"] = 100 * (b["idle_fps"] / a["idle_fps"] - 1)
    elif x["mode"] == "stability":
        result["final_delta"] = [a["final_delta"], b["final_delta"]]
        result["gaps"] = [a["gaps"], b["gaps"]]
    else:
        result["results"] = [{k: v for k, v in s.items() if k != "conditions"} for s in (a, b)]
    return result


def auxiliary(root, meta):
    freq = meta["frequency"]
    mode = meta["mode"]
    if mode == "cold":
        event = load(root / "cold.json")
        frames, settings = report.trace(root / "cold.csv", meta)
        enter, mark = event["enter"], event["visible"]
        ticks(enter, mark, event["previous"])
        require(event["first"] is True and event["code"] == "G"
                and meta["start"] <= frames[0][0] < enter < mark < enter + 10*freq
                and 0 < mark - event["previous"] <= .02*freq
                and event["pixels"] >= 1000, "Prima comparsa non confermata")
        if (root / "calibration.json").exists():
            require(frames[-1][0] < load(root / "calibration.json")[0]["enter"],
                    "Calibrazione precedente o sovrapposta")
        return dict(presentation=settings, delay_ms=1000*(mark-enter)/freq,
                    **report.measure(frames, mark, freq, startup=True))
    if mode == "visual":
        idle = (root / "idle.rgb").read_bytes()
        files = sorted((root / "frames").glob("*.rgb"), key=lambda p: int(p.stem))
        samples = [(int(p.stem), compare.pixels(workspace.private(p).read_bytes(), idle)) for p in files]
        require(samples and samples[0][0] >= meta["start"], "Ritagli assenti o precedenti")
        return compare.curve(samples, freq)
    if mode == "diagnostic":
        counters = load(root / "counters.json")
        require(meta["probes"] is True and isinstance(counters, dict) and counters
                and all(type(v) in (int, float) and 0 <= v < float("inf") for v in counters.values()),
                "Contatori non validi")
        return dict(counters=counters)
    rows = load(root / "cycles.json")
    cycles = transitions(rows, freq)
    samples = load(root / "samples.json")
    require(cycles[0][0] >= meta["start"] and samples and samples[0][0] <= cycles[0][0]
            and samples[-1][0] >= cycles[-1][1] - freq, "Copertura incompleta")
    journal = load(root / "journal.json")
    validate_journal(journal, meta, rows)
    return dict(segments=journal["segments"], pauses=journal["pauses"],
                **stability.summarize(samples, cycles, freq))


def run(args):
    root, command = workspace.private(args.root), args.command
    if command == "prepare":
        return workspace.prepare(args.original, root, args.dll, args.expected, args.exe,
                                 args.revision, args.mode, args.release)
    if command == "verify":
        return workspace.verify(root, args.seal, args.reclaim)
    if command == "compare":
        return comparison(root, workspace.private(args.candidate))
    meta = load(root / "run.json")
    if command == "acceptance":
        return report.report(root)
    status = preflight.check(root, meta)
    if command == "preflight":
        if args.idle:
            require(meta["mode"] == "acceptance", "Riposo richiesto per acceptance")
            rates, settings, _, first = report.idle_check(root, meta)
            calibration = load(root / "calibration.json")
            status.update(reference_fps=rates[0], idle_fps=rates[1], presentation=settings,
                          delay_ticks=delays(calibration, meta["frequency"], meta["start"]))
            require(calibration[-1]["recovered"] < first, "Calibrazione non separata")
        if args.live:
            time.sleep(6)
            status.update(preflight.live(root, meta))
        return status
    if command == "calibrate":
        return dict(delay_ticks=delays(load(root / "calibration.json"), meta["frequency"], meta["start"]))
    require(command == meta["mode"], "Modalità diversa dal manifest")
    require(not (root / "summary.json").exists(), "Rapporto già presente")
    result = dict(conditions=meta, observed=status["observed"], **auxiliary(root, meta))
    save(root / "summary.json", result)
    return result
