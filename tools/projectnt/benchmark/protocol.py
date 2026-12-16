"""Protocollo condiviso. Tutti i tempi assoluti sono tick QPC."""
import hashlib
import json
import os
import tempfile
import re
from pathlib import Path

VERSION = "1.0"
PROFILE = "prontera-2x-on-v1"
SCENE = dict(resolution="896x504", scale=2, window="1792x1008", minimap=True,
             chat="open-empty", location="Prontera 151,179", d3d11=True, vsync=False)
ACTIONS = {"G": "@useskill 484 5 self", "Q": "@useskill 92 2 self",
           "W": "@warp geffen 119 59", "P": "@warp prontera 151 179"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as src:
        return hashlib.file_digest(src, "sha256").hexdigest()


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def save(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, mode="w", encoding="utf-8", delete=False) as stream:
        tmp = Path(stream.name)
        try:
            json.dump(data, stream, indent=2, allow_nan=False)
            stream.flush()
            os.fsync(stream.fileno())
        except BaseException:
            stream.close()
            tmp.unlink()
            raise
    try:
        tmp.replace(path)
    finally:
        tmp.unlink(missing_ok=True)


MODES = ("acceptance", "diagnostic", "visual", "stability", "cold")
WAIT = 10  # G5 dura 9 s, Q2 dura 10 s. Attendere anche il recupero osservato.


def ticks(*values):
    require(all(type(v) is int and v > 0 for v in values), "Tick QPC non validi")


def profile(meta):
    require(meta["harness"] == VERSION and meta["profile"] == PROFILE
            and re.fullmatch("[0-9a-f]{40}", meta["revision"]), "Versione incompatibile")
    require(all(meta[k] == v and type(meta[k]) is type(v) for k, v in SCENE.items()),
            "Scena diversa dal profilo")
    ticks(meta["frequency"], meta["start"], meta["pid"])
    require(type(meta["hz"]) in (int, float) and 0 < meta["hz"] < 1000
            and re.fullmatch("[0-9a-f]{64}", meta["scene_hash"]), "Metadati incompleti")
    require(meta["mode"] in MODES, "Modalità sconosciuta")
    if meta["mode"] != "diagnostic":
        require(meta["release"] is True and meta["probes"] is False, "Richiesta Release senza sonde")
    if meta["mode"] in ("acceptance", "cold"):
        require(meta["recording"] is False and meta["metrics"] == "PresentMon-v1-QPC",
                "Solo PresentMon esterno senza video")


def delays(rows, freq, start):
    require(len(rows) == 4, "Servono due coppie di calibrazione")
    last = start
    values = []
    for code, row in zip("GQGQ", rows):
        t, a, b, end = (row[k] for k in ("enter", "previous", "visible", "recovered"))
        ticks(t, a, b, end)
        require(row["code"] == code and last <= t < b < t + WAIT * freq
                and 0 < b - a <= .02 * freq and b + WAIT * freq <= end,
                "Calibrazione incompleta o incerta")
        values.append(b - t)
        last = end + 1
    return [round((a + b) / 2) for a, b in zip(values, values[2:])]
