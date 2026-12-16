"""Adattatore per il coordinatore locale. Non invia tasti e non esegue il login."""
from .protocol import ACTIONS, WAIT, load, require, save, ticks


def session_id(meta):
    return {k: meta[k] for k in ("pid", "start", "dll", "scene_hash", "mode")}


def validate_journal(journal, meta, rows):
    plan = "".join("GWPQ" if r["departure"] == "G" else "GQWP" for r in rows)
    require(journal["session"] == session_id(meta) and journal["frequency"] == meta["frequency"]
            and journal["segments"] and journal["paused"] is False and journal["pending"] is None
            and journal["plan"] == plan == "".join(r["code"] for r in journal["done"]),
            "Sessione incompleta")
    last = meta["start"] - 1
    for segment in journal["segments"]:
        ticks(segment["start"])
        require(last < segment["start"] <= journal["tick"] and segment["backend"] in ("DXGI", "GDI"),
                "Segmento non valido")
        last = segment["start"]
    last = journal["segments"][0]["start"]
    for i, action in enumerate(journal["done"]):
        row = rows[i // 4]
        key = {"W": "geffen", "P": "prontera"}.get(action["code"], action["code"])
        ticks(action["enter"], action["visible"])
        require(last < action["enter"] < action["visible"] == row[key]
                and row["start"] <= action["enter"] and action["phase"] == "submitted",
                "Azione estranea al ciclo")
        last = action["visible"]
        if key in ("G", "Q"):
            require(action["pixels"] == row[key + "_pixels"], "Conferma visiva diversa")
    require(last <= journal["tick"], "Checkpoint incompleto")


class Journal:
    def __init__(self, path, plan, session, frequency):
        ticks(frequency)
        require(session and isinstance(plan, str) and plan and all(code in ACTIONS for code in plan),
                "Piano errato")
        self.path = path
        self.frequency = frequency
        self.state = load(path) if path.exists() else dict(
            session=session, frequency=frequency, plan=plan, done=[], pending=None,
            segments=[], pauses=[], paused=True, tick=0)
        s = self.state
        require((s["session"], s["plan"], s["frequency"]) == (session, plan, frequency)
                and "".join(r["code"] for r in s["done"]) == plan[:len(s["done"])],
                "Sessione o piano diverso")
        self.ready = False

    def write(self, tick):
        self.state["tick"] = tick
        try:
            save(self.path, self.state)
        except BaseException:
            self.ready = False
            raise

    def pause(self, tick, reason):
        self.ready = False
        self.state["paused"] = True
        self.state["pauses"].append(dict(tick=tick, reason=reason))
        self.write(max(tick, self.state["tick"]))

    def guard(self, tick, *, foreground, human_input, **_):
        ticks(tick)
        if foreground is not True or human_input is not False or tick <= self.state["tick"]:
            self.pause(tick, "focus/input/QPC")
            raise ValueError("Pausa per focus, input o tick")

    def resume(self, tick, backend, *, idle_pixels, scene_hash, **guard):
        self.ready = False
        self.guard(tick, **guard)
        s = self.state
        require(backend in ("DXGI", "GDI") and scene_hash == s["session"]["scene_hash"]
                and type(idle_pixels) is int and 0 <= idle_pixels <= 300, "Acquisizione non verificata")
        s["segments"].append(dict(start=tick, backend=backend))
        s["paused"] = False
        self.write(tick)
        self.ready = True

    def step(self, tick, phase, **data):
        self.guard(tick, **data)
        s = self.state
        require(self.ready and not s["paused"], "Riprendere solo dopo il controllo")
        pending = s["pending"]
        if phase == "typing":
            n = len(s["done"])
            require(not pending and n < len(s["plan"]) and data["code"] == s["plan"][n],
                    "Comando sospeso o fuori sequenza")
            if data["code"] in "GQ":
                previous = next((r for r in reversed(s["done"]) if r["code"] in "GQ"), None)
                require(not previous or tick >= previous["visible"] + WAIT * self.frequency,
                        "Attendere la scadenza")
                require(data["clear"] is True and data["resources"] is True, "Campo o risorse")
            require(data["empty"] is True, "Controllare la chat")
            s["pending"] = dict(code=data["code"], phase=phase, started=tick)
        elif phase == "cleared":
            require(pending and pending["phase"] in ("typing", "typed") and data["empty"] is True,
                    "Invio possibile, vietato ripetere")
            s.setdefault("cancelled", []).append(pending)
            s["pending"] = None
        elif phase == "confirmed":
            require(pending and pending["phase"] == "submitted", "Invio non confermato")
            code = pending["code"]
            if code in "GQ":
                require(type(data["pixels"]) is int and 1000 <= data["pixels"] <= 435*337
                        and tick - pending["enter"] < 20 * self.frequency, "Campo assente")
                pending["pixels"] = data["pixels"]
            else:
                require(data["map"] == {"W": "geffen", "P": "prontera"}[code], "Mappa errata")
            s["done"].append(dict(pending, visible=tick))
            s["pending"] = None
        else:
            transitions = {"typing": "typed", "typed": "sending", "sending": "submitted"}
            require(pending and transitions.get(pending["phase"]) == phase, "Transizione non valida")
            if phase == "sending":
                require(data["verified"] is True, "Controllare il testo prima di Invio")
                pending["sending"] = tick
            if phase == "submitted":
                ticks(data["enter"])
                require(pending["sending"] < data["enter"] <= tick
                        and (data["enter"] > s["tick"] or data.get("receipt") is True),
                        "Invio ambiguo")
                pending["enter"] = data["enter"]
            pending["phase"] = phase
        self.write(tick)


def capture(journal, clock, primary, fallback, validate, guard):
    """Interrompi il comando in corso anche quando il ripiego funziona."""
    journal.guard(clock(), **guard())
    try:
        frame = primary()
    except OSError:
        frame = None
    journal.guard(clock(), **guard())
    try:
        if frame is not None and validate(frame):
            return frame
    except (ValueError, OSError):
        pass
    journal.pause(clock(), "DXGI")
    journal.guard(clock(), **guard())
    frame = fallback()
    journal.guard(clock(), **guard())
    require(validate(frame), "Ripiego GDI non verificato")
    return frame  # ripresa esplicita obbligatoria


def transitions(rows, frequency):
    require(len(rows) == 8, "Servono otto cicli")
    for r in rows:
        start, g, q, away, back, end = (r[k] for k in ("start", "G", "Q", "geffen", "prontera", "end"))
        ticks(start, g, q, away, back, end)
        require(start + 7*frequency <= g and g + WAIT*frequency <= q
                and away < back and max(q, back) < end - 9*frequency,
                "Sequenza di viaggio errata")
        kind = r["departure"]
        require((kind == "expired" and q + WAIT*frequency <= away)
                or (kind == "G" and g < away < g + 9*frequency and back < q)
                or (kind == "Q" and q < away < q + WAIT*frequency), "Partenza non coerente")
        require(all(type(r[k]) is int and 1000 <= r[k] <= 435*337 for k in ("G_pixels", "Q_pixels"))
                and type(r["return_pixels"]) is int and 0 <= r["return_pixels"] <= 300,
                "Campo assente o residuo")
        require(kind != "G" or q + WAIT*frequency <= end - 9*frequency,
                "Recupero finale incompleto")
    require(sorted(r["departure"] for r in rows) == ["G", "G", "Q", "Q"] + ["expired"]*4,
            "Distribuzione dei viaggi errata")
    return [[r["start"], r["end"]] for r in rows]
