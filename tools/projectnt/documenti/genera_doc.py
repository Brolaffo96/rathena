"""Genera i documenti HTML per Google Drive (carte, mappe) dai file del server.

Uso: python tools/projectnt/documenti/genera_doc.py
Scrive carte.html e mappe.html in questa cartella (non vanno su Git). skill.html e futuro.html
si scrivono a mano. Poi si caricano su Drive (cartella Project NT/documenti), vedi CLAUDE.md.
carte_decisioni.py: lo script di ogni carta; carte_originali.json: Id, nome e script originali.
Il testo del gruppo e' in C:/Users/sanzo/Downloads/Card_modificate.txt.
"""
import html, json, re, sys
from pathlib import Path

QUI = Path(__file__).resolve().parent
REPO = Path("C:/Users/sanzo/OneDrive/Documenti/ProgettiMiei/ProjectNT/rAthena/rathena")
sys.path.insert(0, str(QUI))
from carte_decisioni import N, SALTATE, COMBO, EVOLVED  # noqa: E402

e = html.escape
STILE = ("<style>body{font-family:Arial;font-size:10pt} table{border-collapse:collapse} "
         "td,th{border:1px solid #999;padding:4px;vertical-align:top} th{background:#e7f1fb}</style>")


def pagina(titolo, corpo):
    return f"<html><head><meta charset='utf-8'><title>{e(titolo)}</title>{STILE}</head><body>{corpo}</body></html>"


def tabella(intestazione, righe):
    h = "".join(f"<th>{e(x)}</th>" for x in intestazione)
    r = "".join("<tr>" + "".join(f"<td>{c}</td>" for c in riga) + "</tr>" for riga in righe)
    return f"<table><tr>{h}</tr>{r}</table>"


# ---------------------------------------------------------------- carte
NOTE = {
    "Aliza Card": "Il 25% vale per Bard e Dancer.",
    "Ambernite Card": "I bonus si sommano: DEF 5, poi 10 da +7, poi 15 da +9.",
    "Ancient Mummy Card": "Tolto l'autocast di Signum Crucis. Combo con Mummy: Magnum Break +10% al posto di Perfect Hit +20.",
    "Anolian Card": "Livello fisso 3 (prima 10 se la skill era imparata a 10).",
    "Arc Angeling Card": "Soglia VIT 77, come la LUK di prima. Bonus sulle cure di HP e SP degli oggetti.",
    "Arclouze Card": "DA CONFERMARE: letto come totale (5, poi 7 da +7, poi 9 da +9). Tolto il limite di raffinamento +5.",
    "Argos Card": "PARZIALE: manca \"niente costo in zeny\" (serve C++). Tolte resistenza a Stone Curse e DEF.",
    "Aster Card": "Resta ATK +5. Seal normale (1317) e Seal di gilda (1533).",
    "Banshee Card": "DA CONFERMARE: resta solo per i Mage. SP +100, HP +100 (prima -100), Thunderstorm +20% al posto di Napalm e Soul Strike.",
    "Bapho Jr. Card": "DA CONFERMARE: CRIT 1, che diventa 5 da +7 e 7 da +9 (non si sommano).",
    "Blue Acidus Card": "Niente condizione di raffinamento. SP dagli oggetti +10%.",
    "Bongun Card": "Tolti la spinta e il danno in piu' subito dai Munak.",
    "Bow Guardian Card": "Solo con arco: HIT +5, CRIT +5, Sharp Shooting +20% al posto di Arrow Shower +50%.",
    "Cat O' Nine Tails Card": "PARZIALE: riflette solo la magia a bersaglio singolo, non quella ad area.",
    "Chepet Card": "PARZIALE: l'autocast ha ancora il ritardo normale dopo il lancio.",
    "Chimera Card": "12% per tutte le classi (prima 9% per Assassin).",
    "Cornutus Card": "DEF 7 in totale. Resta l'armatura indistruttibile.",
    "Crab Card": "Resta ATK +5. Combo con Shell Fish e Aster invariata.",
    "Dark Illusion Card": "Resta il cast -10%.",
    "Death Word Card": "Tolto il bonus a Napalm Beat e Soul Strike.",
    "Disguise Card": "12% per tutti, senza condizione di VIT.",
    "Eclipse Card": "Tolta VIT +1. Cura ricevuta +15% da skill e da oggetti. Combo con Lunatic: VIT +5 al posto di Flee +18.",
    "Executioner Card": "DEF 6 in totale (1 + 5).",
    "Gazeti Card": "",
    "Geographer Card": "Tolto l'autocast di Blessing. Combo invariata.",
    "Giant Whisper Card": "DA CONFERMARE: restano le soglie a 80. Con VIT 80 HP +7%, con LUK 80 CRIT +10.",
    "Gibbet Card": "I bonus si sommano (5, poi 10 da +7, poi 13 da +9). Tolto il limite di raffinamento +5.",
    "Goat Card": "DA CONFERMARE: tenuta MDEF 5. Tolto il limite di raffinamento +5.",
    "Gold Acidus Card": "Tolti i bonus di HP e SP. Solo Monk e Champion.",
    "Grizzly Card": "12% (la combo con Bigfoot resta).",
    "Harpy Card": "Sotto +7: resistenza Neutral 15%. Da +7: 20% e danno ai Demi-Human +5%.",
    "Hatii Bebe Card": "Tolto l'autocast. La carta da' Frost Diver liv. 1, la combo con Hatii il liv. 5.",
    "Ifrit Card": "DA CONFERMARE: valori fissi al posto di quelli per job level. Resta l'autocast di Earthquake.",
    "Injustice Card": "PARZIALE: resta il ritardo dell'autocast. Con Zherlthsh: Sonic Blow liv. 10 al posto di ATK +20 e LUK +3.",
    "Kapha Card": "DA CONFERMARE: sotto +7 MDEF 8; da +7 MDEF 15 e DEF 5.",
    "Karakasa Card": "12% per tutti, senza condizione di STR.",
    "Kasa Card": "Danno fisico e magico contro i mostri di fuoco. Tolti gli autocast.",
    "Killer Mantis Card": "Combo nuova con la Mantis Card normale: ATK +20.",
    "Lord of The Dead Card": "Coma 1% sui mostri normali (non sui boss).",
    "Lude Card": "Solo Super Novice. Tolto l'autocast di Endure.",
    "Maya Card": "PARZIALE: riflette solo la magia a bersaglio singolo.",
    "MasterSmith Card": "Solo Whitesmith (classe trascendente). Tolta la rottura dell'equipaggiamento.",
    "Megalith Card": "I bonus si sommano (7, poi 12 da +7). Tolto il limite di raffinamento.",
    "Moonlight Flower Card": "HP e SP massimi +20%, oltre alla velocita'.",
    "Muka Card": "Bonus sulle cure degli oggetti al posto della rigenerazione naturale.",
    "Mutant Dragonoid Card": "Magnum Break liv. 3, o 10 se imparata a 10.",
    "Nine Tail Card": "A +9 AGI +3 al posto di Flee +20.",
    "Nightmare Terror Card": "12% (la combo con Nightmare lo alza ancora).",
    "Orc Zombie Card": "Bonus dato da uno script (npc/custom/projectnt/carte_exp.txt), per chi da' il colpo finale.",
    "Owl Duke Card": "Con Owl Baron: Impositio liv. 5 al posto del Lightning Bolt.",
    "Pest Card": "12% per tutti, senza condizione di INT.",
    "Poisonous Toad Card": "PARZIALE: resta il ritardo dell'autocast.",
    "Quve Card": "Solo Super Novice. Tolto l'autocast di Increase AGI.",
    "Ragged Zombie Card": "DA CONFERMARE: combo con Zombie Slaughter: danno +5% ai Demi-Human al posto degli SP.",
    "Raggler Card": "Tolte STR e VIT.",
    "Remover Card": "DA CONFERMARE: tolti HP +800 e rigenerazione.",
    "Savage Card": "Savage e Savage Babe.",
    "Sea-Otter Card": "Bonus dato da uno script (carte_exp.txt), per chi da' il colpo finale.",
    "Seal Card (Fur Seal)": "Resta il bonus per gli Acolyte.",
    "Sidewinder Card": "Double Attack liv. 2 (10%), solo con pugnale come prima.",
    "Skeleton Card": "Stun 10% in totale (2 + 8).",
    "Solider Card": "DA CONFERMARE: tenuta MDEF 2.",
    "Sting Card": "Resta DEF 2. Tolto MDEF +5 a +9.",
    "Tower Keeper Card": "Carta invariata: cambia la combo (DEF +10 al posto di +3, MDEF +3).",
    "Vagabond Wolf Card": "La combo vale anche con la Evolved Wolf Card.",
    "Vitata Card": "Resta il costo in SP +25%.",
    "White Lady Card": "Resta il costo in SP +15%.",
    "Yao Jun Card": "Bonus dato da uno script (carte_exp.txt), per chi da' il colpo finale.",
    "Zombie Card": "Bonus sulle cure degli oggetti al posto della rigenerazione naturale.",
    "Zombie Slaughter Card": "Resta HP +50 per uccisione.",
    "Ungoliant Card": "Bonus sulle cure degli oggetti al posto della rigenerazione. Resta l'immunita' al sanguinamento.",
    "Wooden Golem Card": "Bonus sulle cure degli oggetti al posto della rigenerazione. Resta DEF +1.",
}


def leggi_testo():
    righe = open("C:/Users/sanzo/Downloads/Card_modificate.txt", encoding="utf-8").read().splitlines()
    carte, cur = {}, None
    for i, l in enumerate(righe):
        if i + 1 < len(righe) and righe[i + 1].startswith("Slot:"):
            cur = l.strip()
            carte[cur] = {"slot": righe[i + 1].split(":", 1)[1].strip(), "orig": [], "mod": []}
            stato = None
            continue
        if cur is None:
            continue
        if l.startswith("Original Effect:"):
            stato = "orig"
        elif "----> MODIFIED EFFECT" in l:
            stato = "mod"
            carte[cur]["mod"].append(l.split(":", 1)[1].strip())
        elif l.strip() and stato == "orig" and not l.startswith("Slot:"):
            carte[cur]["orig"].append(l.strip())
        elif l.strip() and stato == "mod":
            carte[cur]["mod"].append(l.strip())
    for c in carte.values():
        c["orig"] = " ".join(c["orig"])
        c["mod"] = " ".join(c["mod"]).replace(" ,", ",")
    return carte


def doc_evolved():
    sys.path.insert(0, str(QUI.parent))
    import carte_evolved as ce
    nomi = {}
    for l in (REPO / "db/pre-re/item_db_equip.yml").read_text(encoding="utf-8").split("\n  - Id: ")[1:]:
        m = re.match(r"(\d+)\n    AegisName: \S+\n    Name: (.+)", l)
        if m:
            slot = re.search(r"\n    Slots: (\d+)", l)
            nomi[int(m.group(1))] = m.group(2).strip() + (f" [{slot.group(1)}]" if slot else "")
    righe = []
    for k in ce.carte_originali():
        ric = [f"{k['copie']} x {k['nome']}"]
        ric += [f"{q} x {'+' + str(r) + ' ' if r else ''}{nomi.get(i, i)}" for i, q, r in k["materiali"]]
        ric.append(f"{k['zeny']:,} zeny".replace(",", "."))
        righe.append([f"<b>{e(k['evo_nome'])}</b><br>ID {k['evo_id']}", e(", ".join(k["descr"])),
                      "<br>".join(e(x) for x in ric)])
    base = ce.RICETTA_BASE
    return ["<h2>Carte evolved (52)</h2>",
            "<p>Versioni piu' forti di 52 carte, create dall'NPC <b>Evolutore di Carte</b> a Prontera (163, 189). "
            "L'evoluzione consuma tutte le copie richieste della carta, gli zeny e gli eventuali materiali, e non "
            "fallisce mai. Le evolved si possono scambiare e vendere. La carta normale resta com'era.</p>",
            f"<p><b>Ricetta provvisoria:</b> dove il file delle carte non indica una ricetta servono {base[0]} copie "
            f"della carta e {base[1]:,} zeny. Si cambia in <i>tools/projectnt/carte_evolved.py</i>.</p>".replace(",", "."),
            "<p>Quello che il file delle carte non nomina (immunita', penalita', bonus di classe) resta come nella "
            "carta normale. Le combo della carta normale valgono anche con la evolved. Combo nuove: Evolved Chonchon "
            "+ Dragon Fly (AGI +5, FLEE +20) ed Evolved Incubus + Evolved Succubus (INT +6, VIT +6, rigenerazione "
            "+30%, cure degli oggetti +10%).</p>",
            tabella(["Carta evolved", "Effetto", "Ricetta"], righe)]


def doc_carte():
    t = leggi_testo()
    slot_it = {"Weapon": "Arma", "Armor": "Armatura", "Shield": "Scudo", "Garment": "Mantello",
               "Footgear": "Scarpe", "Accessory": "Accessorio", "Headgear": "Elmo"}
    parziali = [n for n in N if NOTE.get(n, "").startswith("PARZIALE")]
    conferma = [n for n in N if NOTE.get(n, "").startswith("DA CONFERMARE")]
    c = ["<h1>Project NT: modifiche alle carte</h1>",
         "<p>Aggiornato al 28 novembre 2026. Fonte: il file del gruppo \"Card_modificate\" (277 carte) e i file del server "
         "(<i>db/import/item_db.yml</i>, <i>db/import/item_combos.yml</i>, <i>npc/custom/projectnt/carte_exp.txt</i>).</p>",
         f"<p><b>{len(N)} carte modificate, 52 con una versione evolved, "
         f"{sum(1 for w in SALTATE.values() if w != EVOLVED)} ancora come l'originale.</b> "
         "Dove il testo descrive un effetto nuovo, sostituisce quello originale, tranne quando dice \"in aggiunta\". "
         "Dove cambia solo un numero, il resto della carta resta com'era. Le note \"DA CONFERMARE\" sono scelte "
         "nostre dove il testo si poteva leggere in due modi.</p>",
         "<p>Per tornare all'originale di una carta basta togliere la sua voce da <i>db/import/item_db.yml</i> "
         "e scrivere <b>@reloaditemdb</b> in gioco: gli originali del server non sono stati toccati.</p>",
         "<h2>Da decidere o non ancora fatte</h2>",
         "<h3>Da chiarire</h3><ul>"]
    for n, why in SALTATE.items():
        if why != EVOLVED and "evolved" not in why and "discutere" not in why:
            c.append(f"<li><b>{e(n)}</b>: {e(why)}</li>")
    c.append(f"<li><b>Golden Thief Bug Card</b>: {e(SALTATE['Golden Thief Bug Card'])}.</li></ul>")
    c.append("<h3>Fatte solo in parte (il resto richiede una modifica al C++)</h3><ul>")
    c += [f"<li><b>{e(n)}</b>: {e(NOTE[n][len('PARZIALE: '):])}</li>" for n in sorted(parziali)]
    c.append("</ul><h3>Scelte da confermare</h3><ul>")
    c += [f"<li><b>{e(n)}</b>: {e(NOTE[n][len('DA CONFERMARE: '):])}</li>" for n in sorted(conferma)]
    c.append("</ul>")
    c += doc_evolved()
    c.append("<h2>Combo modificate</h2>")
    c.append(tabella(["Carte", "Effetto nuovo della combo"],
                     [[e(d), e(s.replace(";\n", "; "))] for _, s, d in COMBO]))
    c.append("<p>Il testo della combo e' lo script del server: per esempio <i>bonus bVit,5</i> = VIT +5.</p>")
    for slot in ["Weapon", "Armor", "Shield", "Garment", "Footgear", "Headgear", "Accessory"]:
        righe = []
        for n in sorted(N):
            if t[n]["slot"] != slot:
                continue
            righe.append([f"<b>{e(n)}</b>", e(t[n]["orig"]), e(t[n]["mod"]), e(NOTE.get(n, ""))])
        c.append(f"<h2>Carte da {slot_it[slot].lower()} ({len(righe)})</h2>")
        c.append(tabella(["Carta", "Effetto originale", "Modifica", "Note"], righe))
    return pagina("Project NT: modifiche alle carte", "".join(c))


# ---------------------------------------------------------------- mappe
def leggi_spawn(p):
    mappe, cur, nomi = {}, None, {}
    for l in open(p, encoding="utf-8", errors="replace"):
        m = re.match(r"//\s*(\S+)\s+-\s+(.+)", l)
        if m:
            nomi[m.group(1)] = m.group(2).strip()
        if l.startswith("//") or not l.strip():
            continue
        parti = l.rstrip("\n").split("\t")
        if len(parti) < 4 or "monster" not in parti[1]:
            continue
        mappa = parti[0].split(",")[0]
        mob = parti[2]
        v = parti[3].split(",")
        mappe.setdefault(mappa, []).append((mob, int(v[1]), int(v[2]) if len(v) > 2 and v[2].strip() else 0, parti[1]))
    return mappe, nomi


def tempo(ms):
    if ms <= 5000:
        return "subito"
    s = ms // 1000
    if s < 60:
        return f"{s} s"
    if s < 3600:
        return f"{s // 60} min" + (f" {s % 60} s" if s % 60 else "")
    return f"{s // 3600} h" + (f" {s % 3600 // 60} min" if s % 3600 // 60 else "")


def doc_mappe():
    conf = (REPO / "npc/custom/projectnt/dungeon_rework.conf").read_text(encoding="utf-8")
    coppie = re.findall(r"delnpc: (\S+)\s+npc: npc/custom/projectnt/mobs/(\S+)", conf)
    file = [f for _, f in coppie]
    orig = {f: o for o, f in coppie}
    c = ["<h1>Project NT: modifiche alle mappe</h1>",
         "<p>Aggiornato al 28 novembre 2026. Per ora sono cambiati solo gli spawn dei dungeon: quantita' di mostri e "
         "tempi di respawn, dal foglio \"Dungeon\" del gruppo (righe con \"Si'\" in \"Modificato?\"). "
         "Nessuna mappa Renewal e' ancora stata aggiunta.</p>",
         "<p>Il server disattiva gli spawn originali di questi dungeon e carica le nostre copie in "
         "<i>npc/custom/projectnt/mobs/</i> (elenco in <i>npc/custom/projectnt/dungeon_rework.conf</i>). "
         "Gli originali sono intatti: per tornare indietro su un dungeon basta togliere le sue due righe dal file "
         "<i>.conf</i> e scrivere <b>@reloadscript</b>.</p>",
         "<p>Respawn \"subito\" = il mostro torna appena ucciso (nel file 0 o 5 secondi, il minimo che rAthena accetta).</p>"]
    import subprocess
    diff = subprocess.run(["git", "-C", str(REPO), "diff", "--name-only", "--", "npc/custom/projectnt/mobs"],
                          capture_output=True, text=True).stdout.split()
    if diff:
        c.append("<p><b>Attenzione:</b> in " + e(", ".join(Path(d).name for d in diff)) +
                 " ci sono cambiamenti di prova non ancora salvati su Git; qui sotto sono mostrati come sono ora.</p>")
    tot = 0
    for f in file:
        ora, nomi = leggi_spawn(REPO / "npc/custom/projectnt/mobs" / f)
        prima, _ = leggi_spawn(REPO / orig[f])
        sezione = []
        for mappa in ora:
            a, b = prima.get(mappa, []), ora[mappa]
            righe = []
            for i, (mob, q, t2, tipo) in enumerate(b):
                q0, t0 = (a[i][1], a[i][2]) if i < len(a) and a[i][0] == mob else (None, None)
                if q0 == q and (t0 == t2 or (t0 is not None and t0 <= 5000 and t2 <= 5000)):
                    continue
                righe.append([e(mob), "" if q0 is None else str(q0), str(q),
                              "" if t0 is None else e(tempo(t0)), e(tempo(t2))])
            if righe:
                tot += len(righe)
                titolo = mappa + (f" ({nomi[mappa]})" if mappa in nomi else "")
                sezione.append(f"<h3>{e(titolo)}</h3>")
                sezione.append(tabella(["Mostro", "Quantita' prima", "Quantita' ora", "Respawn prima", "Respawn ora"], righe))
        if sezione:
            c.append(f"<h2>{e(f.replace('.txt', ''))}</h2>")
            c += sezione
    c.insert(2, f"<p><b>{tot} spawn modificati in {len(file)} file di dungeon.</b></p>")
    return pagina("Project NT: modifiche alle mappe", "".join(c))


if __name__ == "__main__":
    (QUI / "carte.html").write_text(doc_carte(), encoding="utf-8")
    (QUI / "mappe.html").write_text(doc_mappe(), encoding="utf-8")
    print("ok")
