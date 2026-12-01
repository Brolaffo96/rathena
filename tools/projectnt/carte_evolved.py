"""Project NT: carte evolved (versioni piu' forti di 52 carte, create dall'NPC Evolutore).

Tutto parte dalla tabella EVOLVED qui sotto. Dopo una modifica:
    python tools/projectnt/carte_evolved.py
rigenera i file del server:
    db/import/item_db_evolved.yml      le carte evolved (oggetti nuovi, ID 490000 + numero della carta)
    db/import/item_combos_evolved.yml  le combo delle carte normali rifatte con le evolved
    npc/custom/projectnt/evolutore.txt l'NPC Evolutore a Prontera
poi in gioco: @reloaditemdb e @reloadscript (le combo nuove vogliono il riavvio del map-server).
Il client (nome, descrizione, immagine) lo aggiorna crea_patch_client.py, che usa voci_client().

Regole decise dal gruppo (28/11/2026): l'evoluzione consuma piu' copie della carta piu'
zeny/materiali, non fallisce, le evolved si scambiano e si vendono, nome "Evolved X Card".
Le ricette senza numeri nel file delle carte usano RICETTA_BASE (provvisoria).
Effetti: quello che il file delle carte nomina sostituisce il valore originale; quello che non
nomina (immunita', penalita', bonus di classe) resta come nella carta normale.
"""
import re
import sys
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
ID_BASE = 490000 - 4000  # Evolved Andre Card (4043) -> 490043

# Ricetta di chi non ne ha una nel file delle carte: copie della carta (tutte consumate) e zeny.
RICETTA_BASE = (5, 100000)

# Materiali: (id oggetto, quantita', raffinamento minimo). 0 = qualsiasi raffinamento.
APPLE_OF_ARCHER, COTTON_SHIRT_SLOT = 2285, 2302

# Carta normale: (script della evolved, righe della descrizione nel client, ricetta o None)
# ricetta = (copie, zeny, [materiali])
EVOLVED = {
    "Andre Card": ("bonus bBaseAtk,35;", ["ATK +35"], None),
    "Andre Egg Card": ("bonus bMaxHPrate,9;", ["MaxHP +9%"], None),
    "Archer Skeleton Card": ("bonus bLongAtkRate,20;", ["Ranged physical damage +20%"],
                             (25, 100000, [(APPLE_OF_ARCHER, 25, 0)])),
    "Byorgue Card": ("if (BaseJob == Job_Rogue) {\n   bonus bMatkRate,15;\n   bonus2 bAddClass,Class_All,15;\n}",
                     ["Rogue/Stalker:", "ATK +15%", "MATK +15%"], (4, 100000, [])),
    "Cecil Damon Card": ("bonus bAspdRate,7;\nbonus bHit,-10;", ["ASPD +7%", "HIT -10"], (3, 100000, [])),
    "Condor Card": ("bonus bFlee,25;\nbonus bBaseAtk,10;", ["FLEE +25", "ATK +10"], None),
    "Chonchon Card": ("bonus bAgi,3;\nbonus bFlee,10;", ["AGI +3", "FLEE +10",
                      "Set with Dragon Fly Card: AGI +5, FLEE +20"], None),
    "Desert Wolf Card": ("bonus2 bAddSize,Size_Small,25;\nbonus bBaseAtk,10;",
                         ["Physical damage against Small size monsters +25%", "ATK +10"], None),
    "Deviruchi Card": ("bonus bStr,4;\nbonus2 bResEff,Eff_Blind,10000;", ["STR +4", "Immune to Blind"], None),
    "Drops Card": ("bonus bDex,2;\nbonus bHit,3;", ["DEX +2", "HIT +3"],
                   (30, 100000, [(COTTON_SHIRT_SLOT, 10, 7)])),
    "Earth Deleter Card": ("bonus bSPrecovRate,-100;\nbonus bSPGainValue,15;",
                           ["Natural SP recovery -100%", "Gain 15 SP when killing a monster with melee attacks",
                            "Drains 100 SP when unequipped"], None),
    "Echio Card": ("bonus bBaseAtk,25;\nif (BaseClass == Job_Swordman)\n   bonus bMaxHP,1000;",
                   ["ATK +25", "Swordman classes: MaxHP +1000"], None),
    "Eggyra Card": ("bonus bSPrecovRate,25;\nbonus2 bSkillAtk,\"KN_BOWLINGBASH\",10;",
                    ["SP recovery +25%", "Bowling Bash damage +10%"], None),
    "Elder Willow Card": ("bonus bInt,4;\nbonus bMatk,15;", ["INT +4", "MATK +15"], None),
    "Fabre Card": ("bonus bVit,2;\nbonus bMaxHP,200;", ["VIT +2", "MaxHP +200"], None),
    "Female Thief Bug Card": ("bonus bAgi,2;\nbonus bFlee,5;", ["AGI +2", "FLEE +5"], None),
    "Hornet Card": ("bonus bStr,2;\nbonus bBaseAtk,7;", ["STR +2", "ATK +7"], None),
    "Howard Alt-Eisen Card": ("bonus bHit,30;", ["HIT +30", "No ASPD penalty"], None),
    "Hydra Card": ("bonus2 bAddRace,RC_DemiHuman,25;\nbonus2 bAddRace,RC_Player_Human,25;",
                   ["Physical damage against Demi-Human +25%"], None),
    "Incubus Card": ("bonus bInt,-3;\nbonus bSPrecovRate,-20;\nbonus bMaxSP,250;",
                     ["INT -3", "SP recovery -20%", "MaxSP +250",
                      "Set with Evolved Succubus Card: INT +6, VIT +6, HP/SP recovery +30%,",
                      "HP/SP recovered by items +10%"], None),
    "Kathryne Keyron Card": ("bonus bCastrate,-15;\nbonus bMatkRate,5;", ["Cast time -15%", "MATK +5%"], None),
    "Kobold Card": ("bonus bStr,2;\nbonus bCritical,8;", ["STR +2", "CRIT +8"], None),
    "Kukre Card": ("bonus bAgi,4;", ["AGI +4"], None),
    "Laurell Weinder Card": ("bonus2 bSkillAtk,\"WZ_FROSTNOVA\",3;\nbonus2 bSkillAtk,\"WZ_STORMGUST\",6;",
                             ["Storm Gust damage +6%", "Frost Nova damage +3%", "Drains 50 SP when unequipped"], None),
    "Male Thief Bug Card": ("bonus bAgi,5;", ["AGI +5"], None),
    "Mantis Card": ("bonus bStr,5;", ["STR +5"], None),
    "Margaretha Sorin Card": ("bonus bInt,1;\nbonus5 bAutoSpellWhenHit,\"PR_LEXDIVINA\",5,150,BF_MAGIC,1;\n"
                              "bonus bHealPower,30;",
                              ["INT +1", "15% chance to cast Lex Divina Lv5 on the attacker",
                               "when hit by magic", "Heal effectiveness +30%"], None),
    "Metaling Card": ("bonus3 bAutoSpell,\"ST_FULLSTRIP\",5,50;",
                      ["5% chance to cast Full Strip Lv5 on the target", "when dealing physical damage"], None),
    "Necromancer Card": ("bonus bInt,1;\nbonus2 bIgnoreMdefClassRate,Class_Normal,5;\n"
                         "bonus2 bIgnoreMdefClassRate,Class_Boss,5;",
                         ["INT +1", "Ignores 5% MDEF of all monsters", "(any weapon, any class)"], None),
    "Nightmare Card": ("bonus2 bResEff,Eff_Sleep,10000;\nbonus bAgi,3;", ["AGI +3", "Immune to Sleep"], None),
    "Peco Peco Card": ("bonus bMaxHPrate,17;", ["MaxHP +17%"], None),
    "Picky Card": ("bonus bStr,3;\nbonus bBaseAtk,30;", ["STR +3", "ATK +30"], None),
    "Picky Egg Card": ("bonus bVit,3;\nbonus bMaxHP,1000;", ["VIT +3", "MaxHP +1000"], None),
    "Porcellio Card": ("bonus bBaseAtk,40;\nbonus bDef,-10;", ["ATK +40", "DEF -10"], None),
    "Poring Card": ("bonus bLuk,5;\nbonus bFlee2,1;", ["LUK +5", "Perfect Dodge +1"], None),
    "Pupa Card": ("bonus bMaxHP,1300;", ["MaxHP +1300"], None),
    "Raydric Card": ("bonus2 bSubEle,Ele_Neutral,30;", ["Damage from Neutral property -30%"], None),
    "Rocker Card": ("bonus bDex,3;\nbonus bBaseAtk,10;", ["DEX +3", "ATK +10"], None),
    "Roda Frog Card": ("bonus bMaxHP,800;\nbonus bMaxSP,100;", ["MaxHP +800", "MaxSP +100"], None),
    "Seyren Windsor Card": ("bonus bStr,5;\nbonus bBaseAtk,10;", ["STR +5", "ATK +10", "(any refine level)"], None),
    # Sidewinder: come la normale (Double Attack Lv 2) + i doppi colpi possono essere critici.
    # Il critico non e' un bonus di rAthena: lo fa src/custom/projectnt_carte.hpp (guarda la carta nell'arma).
    "Sidewinder Card": ('skill "TF_DOUBLE",2;', ["Enables Level 2 Double Attack.",
                                                "If Double Attack is learned at a higher level, that level is used.",
                                                "Double Attack hits can be critical."], None),
    "Sohee Card": ("bonus bMaxSPrate,25;\nbonus bSPrecovRate,3;", ["MaxSP +25%", "SP recovery +3%"], None),
    "Soldier Skeleton Card": ("bonus bCritical,10;\nbonus bCritAtkRate,10;", ["CRIT +10", "Critical damage +10%"], None),
    "Spore Card": ("bonus bVit,4;\nbonus bMaxHP,100;", ["VIT +4", "MaxHP +100"], None),
    "Succubus Card": ("bonus bVit,-3;\nbonus bHPrecovRate,-20;\nbonus bMaxHP,1500;",
                      ["VIT -3", "HP recovery -20%", "MaxHP +1500",
                       "Set with Evolved Incubus Card: INT +6, VIT +6, HP/SP recovery +30%,",
                       "HP/SP recovered by items +10%"], None),
    "Thief Bug Card": ("bonus bAgi,4;", ["AGI +4"], None),
    "Thief Bug Egg Card": ("bonus bMaxHP,800;\nbonus bVit,5;", ["MaxHP +800", "VIT +5"], None),
    "Whisper Card": ("bonus bFlee,35;\nbonus2 bSubEle,Ele_Ghost,-50;",
                     ["FLEE +35", "Damage from Ghost property +50%"], None),
    "Wild Rose Card": ("bonus bAgi,3;\nbonus bFlee,20;\nbonus2 bSkillAtk,\"AS_SONICBLOW\",5;\n"
                       "if (BaseClass == Job_Thief)\n   bonus bFlee2,5;",
                       ["AGI +3", "FLEE +20", "Sonic Blow damage +5%", "Thief classes: Perfect Dodge +5"], None),
    "Willow Card": ("bonus bMaxSP,120;\nbonus bCastrate,-5;", ["MaxSP +120", "Cast time -5%"], None),
    # Wootan Shooter (01/12/2026): come la normale (Chain Action Lv 2) + i doppi colpi possono essere critici,
    # come la Sidewinder; carta del copricapo. Il critico lo fa src/custom/projectnt_carte.hpp (chain_critico).
    "Wootan Shooter Card": ('skill "GS_CHAINACTION",2;', ["Enables Level 2 Chain Action.",
                                                         "If Chain Action is learned at a higher level, that level is used.",
                                                         "Chain Action hits can be critical.",
                                                         "Gunslinger: Chain Action works with any weapon",
                                                         "(not only with a Revolver)."], None),
    "Wolf Card": ("bonus bBaseAtk,30;\nbonus bCritical,1;", ["ATK +30", "CRIT +1"], None),
    "Yoyo Card": ("bonus bFlee2,10;\nbonus bAgi,1;", ["Perfect Dodge +10", "AGI +1"], None),
    "Zerom Card": ("bonus bDex,5;", ["DEX +5"], None),
}

# Come per le carte normali, svuotano gli SP quando si tolgono
UNEQUIP = {"Earth Deleter Card": "heal 0,-100;", "Laurell Weinder Card": "heal 0,-50;"}

# Combo con uno script diverso da quello della carta normale (chiave: insieme dei nomi Aegis)
# Combo con le evolved diverse dalla combo normale: carte -> (script, testo per il client)
COMBO_NUOVE = {
    frozenset({"Evolved_Chonchon_Card", "Dragon_Fly_Card"}):
        ("bonus bAgi,5;\nbonus bFlee,20;", "AGI +5, FLEE +20"),
    frozenset({"Evolved_Succubus_Card", "Evolved_Incubus_Card"}):
        ("bonus bHPrecovRate,30;\nbonus bSPrecovRate,30;\nbonus bVit,6;\nbonus bInt,6;\n"
         "bonus bAddItemHealRate,10;\nbonus bAddItemSPHealRate,10;",
         "VIT +6, INT +6, HP and SP recovery +30%, healing items +10%"),
    # Vagabond Wolf: "combo with evolved wolf atk +15" (il FLEE +18 della combo resta)
    frozenset({"Evolved_Wolf_Card", "Vagabond_Wolf_Card"}):
        ("bonus bFlee,18;\nbonus bBaseAtk,15;", "FLEE +18, ATK +15"),
}

POSIZIONI = {"Right_Hand": "Weapon", "Left_Hand": "Shield", "Armor": "Armor", "Garment": "Garment",
             "Shoes": "Footgear", "Both_Accessory": "Accessory", "Head_Low": "Headgear"}


def carte_originali():
    """Id, nome Aegis, posizione e script delle carte normali, letti dal database Pre-Renewal."""
    testo = (RADICE / "db/pre-re/item_db_etc.yml").read_text(encoding="utf-8")
    per_nome = {}
    for b in re.split(r"\n(?=  - Id: )", testo):
        m = re.match(r"  - Id: (\d+)\n    AegisName: (\S+)\n    Name: (.+)\n    Type: Card\n", b)
        if not m:
            continue
        loc = re.search(r"\n    Locations:\n((?:      \w+: true\n)+)", b)
        per_nome.setdefault(m.group(3).strip(), {
            "id": int(m.group(1)), "aegis": m.group(2),
            "loc": re.findall(r"(\w+): true", loc.group(1)) if loc else []})
    carte = []
    for nome, (script, descr, ricetta) in EVOLVED.items():
        o = per_nome[nome]
        copie, zeny, mat = ricetta or (*RICETTA_BASE, [])
        carte.append({**o, "nome": nome, "evo_id": ID_BASE + o["id"], "evo_aegis": "Evolved_" + o["aegis"],
                      "evo_nome": "Evolved " + nome, "script": script, "descr": descr,
                      "copie": copie, "zeny": zeny, "materiali": mat})
    return carte


def rientra(testo, spazi):
    return "".join(" " * spazi + r + "\n" for r in testo.split("\n"))


def item_db(carte):
    out = ["# Generato da tools/projectnt/carte_evolved.py: non modificarlo a mano.\n",
           "Header:\n  Type: ITEM_DB\n  Version: 3\n\nBody:\n"]
    for c in carte:
        out.append(f"  - Id: {c['evo_id']}\n    AegisName: {c['evo_aegis']}\n    Name: {c['evo_nome']}\n"
                   f"    Type: Card\n    Buy: 20\n    Weight: 10\n    Locations:\n")
        out += [f"      {l}: true\n" for l in c["loc"]]
        out.append("    Script: |\n" + rientra(c["script"], 6))
        if c["nome"] in UNEQUIP:
            out.append("    UnEquipScript: |\n" + rientra(UNEQUIP[c["nome"]], 6))
    return "".join(out)


def tutte_le_carte():
    """Nome Aegis -> Id di tutte le carte del database Pre-Renewal."""
    testo = (RADICE / "db/pre-re/item_db_etc.yml").read_text(encoding="utf-8")
    return {a: int(i) for i, a in re.findall(r"  - Id: (\d+)\n    AegisName: (\S+)\n    Name: .+\n    Type: Card\n", testo)}


def combo_originali():
    """Combo Pre-Renewal e del nostro import: carte (tupla ordinata) -> script."""
    combo = {}
    for f in ["db/pre-re/item_combos.yml", "db/import/item_combos.yml"]:  # l'import vince
        testo = (RADICE / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        for b in re.split(r"\n(?=  - Combos:)", testo):
            s = re.search(r"\n    Script: \|\n((?:      .*\n?|\s*\n)+)", b)
            if not s:
                continue
            script = "\n".join(r[6:] for r in s.group(1).rstrip().split("\n"))
            for gruppo in re.findall(r"      - Combo:\n((?:          - \S+\n)+)", b):
                combo[tuple(sorted(re.findall(r"- (\S+)", gruppo)))] = script
    return combo


def varianti_combo(carte):
    """Ogni combo che usa una delle 52 carte, in tutte le versioni (normale compresa, maschera 0):
    (carte della versione, script, Id delle evolved che non devono essere indossate)."""
    evo = {c["aegis"]: c for c in carte}
    for carte_combo, script in combo_originali().items():
        idx = [i for i, a in enumerate(carte_combo) if a in evo]
        if not idx:
            continue
        for maschera in range(2 ** len(idx)):  # ogni scelta di carte normali da sostituire
            nuova, vietate = list(carte_combo), []
            for k, i in enumerate(idx):
                if maschera >> k & 1:
                    nuova[i] = evo[nuova[i]]["evo_aegis"]
                else:
                    vietate.append(evo[nuova[i]]["evo_id"])
            yield nuova, COMBO_NUOVE.get(frozenset(nuova), (script,))[0], vietate


def combo_db(carte):
    """Ogni combo che usa una delle 52 carte si rifa' con la evolved (anche insieme ad altre evolved).
    Vale una sola versione per volta, quella con piu' evolved: una versione con una carta normale non
    vale se e' indossata anche la evolved di quella carta (es. Wolf + Evolved Wolf + Vagabond Wolf
    da' solo la combo della evolved). Anche la combo normale si ridichiara qui con questo controllo."""
    out = ["# Generato da tools/projectnt/carte_evolved.py: non modificarlo a mano.\n",
           "Header:\n  Type: COMBO_DB\n  Version: 1\n\nBody:\n"]
    n = 0
    for nuova, script, vietate in varianti_combo(carte):
        if vietate:
            script = f"if (!isequippedcnt({','.join(map(str, vietate))})) {{\n" + rientra(script, 1).rstrip("\n") + "\n}"
        out.append("  - Combos:\n      - Combo:\n" + "".join(f"          - {a}\n" for a in nuova))
        out.append("    Script: |\n" + rientra(script, 6))
        n += 1
    return "".join(out), n


def npc(carte):
    righe = []
    for i, c in enumerate(carte):
        mat = ",".join(f"{m[0]}:{m[1]}:{m[2]}" for m in c["materiali"])
        righe.append(f'\tsetarray .carta[{i}], {c["id"]}; setarray .evo[{i}], {c["evo_id"]}; '
                     f'setarray .copie[{i}], {c["copie"]}; setarray .zeny[{i}], {c["zeny"]}; '
                     f'setarray .mat$[{i}], "{mat}";')
    import frammenti_carte  # fusione dei frammenti: stesso NPC
    righe.append(frammenti_carte.dati_npc(frammenti_carte.lista()))
    return NPC.replace("@@DATI@@", "\n".join(righe))


NPC = r"""//===== Project NT ===========================================
//= Card Researcher: due servizi.
//= - Evoluzione: trasforma una carta normale nella sua versione Evolved. Servono N copie della carta
//=   (tutte consumate), gli zeny e gli eventuali materiali. Non fallisce. Materiali "+7": raffinati
//=   almeno a +7, non indossati. Ricette in tools/projectnt/carte_evolved.py.
//= - Fusione: N frammenti della carta di un MVP o miniboss + zeny -> la carta.
//=   Ricetta in tools/projectnt/frammenti_carte.py.
//= Generato da tools/projectnt/carte_evolved.py: non modificarlo a mano.
//============================================================
prontera,163,189,4	script	Card Researcher	4_M_SAGE_C,{
	mes "[Card Researcher]";
	mes "I study the secrets of monster cards.";
	mes "I can ^0000FFevolve^000000 a card into a stronger version, or ^0000FFfuse^000000 card fragments into a complete card.";
	next;
	switch (select("Evolve a card:Fuse card fragments:Leave")) {
	case 1:
		break;
	case 2:
		goto L_Fondi;
	default:
		mes "[Card Researcher]";
		mes "Come back anytime.";
		close;
	}
	mes "[Card Researcher]";
	mes "Bring me several copies of the same card and I will fuse them into a stronger ^0000FFEvolved^000000 card.";
	mes "I never fail.";
	next;
	.@menu$ = "";
	for (.@i = 0; .@i < .n; .@i++)
		.@menu$ += getitemname(.carta[.@i]) + " (you have " + countitem(.carta[.@i]) + "/" + .copie[.@i] + ")" + ":";
	.@menu$ += "Nothing, thanks";
	.@s = select(.@menu$) - 1;
	if (.@s >= .n) {
		mes "[Card Researcher]";
		mes "Come back anytime.";
		close;
	}
	.@carta = .carta[.@s];
	.@evo = .evo[.@s];
	mes "[Card Researcher]";
	mes "For ^0000FF" + getitemname(.@evo) + "^000000 you need:";
	mes "- " + .copie[.@s] + " x " + getitemname(.@carta) + " (you have " + countitem(.@carta) + ")";
	.@ok = (countitem(.@carta) >= .copie[.@s]);
	.@nmat = 0;
	if (.mat$[.@s] != "") {
		explode(.@m$, .mat$[.@s], ",");
		.@nmat = getarraysize(.@m$);
		for (.@j = 0; .@j < .@nmat; .@j++) {
			explode(.@p$, .@m$[.@j], ":");
			.@mid[.@j] = atoi(.@p$[0]);
			.@mqt[.@j] = atoi(.@p$[1]);
			.@mref[.@j] = atoi(.@p$[2]);
			.@hai = callsub(S_Conta, .@mid[.@j], .@mref[.@j]);
			mes "- " + .@mqt[.@j] + " x " + (.@mref[.@j] ? "+" + .@mref[.@j] + " " : "") + getitemname(.@mid[.@j]) + (getitemslots(.@mid[.@j]) ? " [" + getitemslots(.@mid[.@j]) + "]" : "") + " (you have " + .@hai + ")";
			if (.@hai < .@mqt[.@j])
				.@ok = 0;
		}
	}
	if (.zeny[.@s])
		mes "- " + F_InsertComma(.zeny[.@s]) + " zeny";
	if (Zeny < .zeny[.@s])
		.@ok = 0;
	if (!.@ok) {
		mes "You are missing something: come back when you have everything.";
		close;
	}
	next;
	if (select("Evolve the card:Never mind") == 2) {
		mes "[Card Researcher]";
		mes "As you wish.";
		close;
	}
	if (!checkweight(.@evo, 1)) {
		mes "[Card Researcher]";
		mes "You are carrying too much weight.";
		close;
	}
	// Controllo di nuovo: l'inventario puo' essere cambiato mentre il dialogo era aperto
	if (countitem(.@carta) < .copie[.@s] || Zeny < .zeny[.@s])
		end;
	for (.@j = 0; .@j < .@nmat; .@j++)
		if (callsub(S_Conta, .@mid[.@j], .@mref[.@j]) < .@mqt[.@j])
			end;
	delitem .@carta, .copie[.@s];
	for (.@j = 0; .@j < .@nmat; .@j++)
		callsub S_Togli, .@mid[.@j], .@mqt[.@j], .@mref[.@j];
	Zeny -= .zeny[.@s];
	getitem .@evo, 1;
	specialeffect2 EF_REFINEOK;
	mes "[Card Researcher]";
	mes "Here you are: ^0000FF" + getitemname(.@evo) + "^000000!";
	close;

// Fusione dei frammenti: l'elenco mostra solo i frammenti che il giocatore ha
L_Fondi:
	.@menu$ = "";
	.@n = 0;
	for (.@i = 0; .@i < getarraysize(.fr); .@i++) {
		if (countitem(.fr[.@i])) {
			.@idx[.@n] = .@i;
			.@n++;
			.@menu$ += getitemname(.fc[.@i]) + " (you have " + countitem(.fr[.@i]) + "/" + .fn + "):";
		}
	}
	mes "[Card Researcher]";
	if (!.@n) {
		mes "You have no card fragments.";
		mes "MVPs and mini-bosses sometimes drop a fragment of their card: bring me " + .fn + " of the same kind.";
		close;
	}
	mes "Which card do you want to restore?";
	next;
	.@s = select(.@menu$ + "Nothing, thanks") - 1;
	if (.@s >= .@n) {
		mes "[Card Researcher]";
		mes "Come back anytime.";
		close;
	}
	.@fr = .fr[.@idx[.@s]];
	.@carta = .fc[.@idx[.@s]];
	mes "[Card Researcher]";
	mes "For ^0000FF" + getitemname(.@carta) + "^000000 you need:";
	mes "- " + .fn + " x " + getitemname(.@fr) + " (you have " + countitem(.@fr) + ")";
	mes "- " + F_InsertComma(.fz) + " zeny";
	if (countitem(.@fr) < .fn || Zeny < .fz) {
		mes "You are missing something: come back when you have everything.";
		close;
	}
	next;
	if (select("Fuse the fragments:Never mind") == 2) {
		mes "[Card Researcher]";
		mes "As you wish.";
		close;
	}
	if (!checkweight(.@carta, 1)) {
		mes "[Card Researcher]";
		mes "You are carrying too much weight.";
		close;
	}
	// Controllo di nuovo: l'inventario puo' essere cambiato mentre il dialogo era aperto
	if (countitem(.@fr) < .fn || Zeny < .fz)
		end;
	delitem .@fr, .fn;
	Zeny -= .fz;
	getitem .@carta, 1;
	specialeffect2 EF_REFINEOK;
	mes "[Card Researcher]";
	mes "Here you are: ^0000FF" + getitemname(.@carta) + "^000000!";
	close;

// Quanti oggetti getarg(0) non indossati e raffinati almeno a getarg(1) ha il giocatore
S_Conta:
	if (getarg(1) == 0)
		return countitem(getarg(0));
	getinventorylist;
	.@c = 0;
	for (.@k = 0; .@k < @inventorylist_count; .@k++)
		if (@inventorylist_id[.@k] == getarg(0) && @inventorylist_refine[.@k] >= getarg(1) && !@inventorylist_equip[.@k])
			.@c += @inventorylist_amount[.@k];
	return .@c;

// Toglie getarg(1) oggetti getarg(0) raffinati almeno a getarg(2) (prima i meno raffinati)
S_Togli:
	if (getarg(2) == 0) {
		delitem getarg(0), getarg(1);
		return;
	}
	.@resta = getarg(1);
	for (.@r = getarg(2); .@r <= 20 && .@resta > 0; .@r++) {
		getinventorylist;
		for (.@k = @inventorylist_count - 1; .@k >= 0 && .@resta > 0; .@k--) {
			if (@inventorylist_id[.@k] == getarg(0) && @inventorylist_refine[.@k] == .@r && !@inventorylist_equip[.@k]) {
				.@q = min(.@resta, @inventorylist_amount[.@k]);
				delitemidx @inventorylist_idx[.@k], .@q;
				.@resta -= .@q;
			}
		}
	}
	return;

OnInit:
@@DATI@@
	.n = getarraysize(.carta);
	end;
}
"""


def voci_client(carte, iteminfo_trad, prefissi_trad, illust_kro, postfissi_kro):
    """File del client: itemInfo_C.lua (in SystemEN, fuori dai GRF) e tre tabelle per projectnt.grf.
    I nomi coreani delle risorse e delle immagini si copiano dalla carta normale (byte cp949)."""
    def voce(tabella, id_):
        m = re.search(rb"(?m)^" + str(id_).encode() + rb"#(.*?)#", tabella)
        return m.group(1) if m else None
    def blocco(id_):  # la voce completa di una carta nella traduzione
        m = re.search(rb"(?m)^\t\[" + str(id_).encode() + rb"\] = \{\r?\n.*?^\t\},?\r?\n", iteminfo_trad, re.S)
        return m.group(0) if m else None
    def nome(id_):
        m = re.search(rb"identifiedDisplayName = \"([^\"]*)\"", blocco(id_) or b"")
        return m.group(1).decode("ascii", "replace") if m else ""

    # Note sulle combo: sulle carte compagne ("vale anche con la Evolved X") e sulle evolved
    ids, per_evo = tutte_le_carte(), {c["evo_aegis"]: c for c in carte}
    blu = lambda t: "^0000FF" + t + "^000000"
    note = {}  # id della carta -> righe da aggiungere
    def nota(id_, riga):
        if riga not in note.setdefault(id_, []):
            note[id_].append(riga)
    for nuova, _, vietate in varianti_combo(carte):
        evolute = [a for a in nuova if a in per_evo]
        if not evolute:
            continue
        speciale = COMBO_NUOVE.get(frozenset(nuova))
        nomi = lambda escludi: " + ".join(per_evo[a]["evo_nome"] if a in per_evo else nome(ids[a])
                                          for a in nuova if a != escludi)
        for a in nuova:
            if a in per_evo:
                c = per_evo[a]
                if speciale:
                    if not any(r.startswith("Set with") for r in c["descr"]):  # gia' scritta nella tabella
                        nota(c["evo_id"], f"Combo with {blu(nomi(a))}: {speciale[1]}")
                else:
                    nota(c["evo_id"], f"Has the same combos as {blu(nome(c['id']))}.")
            elif speciale:
                nota(ids[a], f"Combo with {blu(nomi(a))}: {speciale[1]}")
            else:
                for e in evolute:
                    nota(ids[a], f"The combo also works with {blu(per_evo[e]['evo_nome'])}.")

    lua = [b"-- Project NT: generato da tools/projectnt/carte_evolved.py (carte evolved)\n", b"tbl_custom = {\n"]
    pref, ill, post = [], [], []
    for c in carte:
        m = re.search(rb"\[" + str(c["id"]).encode() + rb"\] = \{.*?identifiedResourceName = (\"[^\"]*\")", iteminfo_trad, re.S)
        risorsa = m.group(1) if m else b'""'
        pos = POSIZIONI.get(c["loc"][0] if c["loc"] else "", "Headgear")
        righe = c["descr"] + note.pop(c["evo_id"], []) + \
            ["Class:^6666CC Card^000000", f"Compound on:^FF0000 {pos}^000000", "Weight:^009900 1^000000"]
        descr = b",\n".join(b'\t\t\t"' + r.replace('"', '\\"').encode("ascii") + b'"' for r in righe)
        lua.append(b"\t[%d] = {\n\t\tunidentifiedDisplayName = \"%s\",\n\t\tunidentifiedResourceName = %s,\n"
                   b"\t\tunidentifiedDescriptionName = { \"...\" },\n\t\tidentifiedDisplayName = \"%s\",\n"
                   b"\t\tidentifiedResourceName = %s,\n\t\tidentifiedDescriptionName = {\n%s\n\t\t},\n"
                   b"\t\tslotCount = 0,\n\t\tClassNum = 0,\n\t\tcostume = false\n\t},\n"
                   % (c["evo_id"], c["evo_nome"].encode(), risorsa, c["evo_nome"].encode(), risorsa, descr))
        p = voce(prefissi_trad, c["id"])
        if p:
            pref.append(b"%d#Evolved %s#" % (c["evo_id"], p))
        i = voce(illust_kro, c["id"])
        if i:
            ill.append(b"%d#%s#" % (c["evo_id"], i))
        if re.search(rb"(?m)^" + str(c["id"]).encode() + rb"#", postfissi_kro):
            post.append(b"%d#" % c["evo_id"])
    # Frammenti delle carte degli MVP e dei miniboss (frammenti_carte.py), oggetti nuovi anche loro
    import frammenti_carte
    fr = frammenti_carte.lista()
    lua.append(frammenti_carte.voci_client(fr, {c["id"]: nome(c["id"]) for c in fr}))
    # Carte normali cambiate: la loro voce della traduzione con l'effetto nuovo (carte_descrizioni.py,
    # le 220 carte ribilanciate) e le note sulle combo con le evolved. I Card Set della traduzione restano.
    from carte_descrizioni import DESCR, SET_SOSTITUZIONI
    lua.append(b"}\n\ntbl_override = {\n")
    for id_ in sorted(set(note) | set(DESCR)):
        b = blocco(id_)
        assert b, id_
        b = b.replace(b"\r\n", b"\n")
        inizio = b.index(b"identifiedDescriptionName = {\n", b.index(b"identifiedDisplayName")) + len(b"identifiedDescriptionName = {\n")
        fine = b.index(b"\n\t\t}", inizio) + 1
        righe = b[inizio:fine].split(b"\n")[:-1]
        # fine dell'effetto: il primo Card Set, Class o Compound on (Ragged Zombie non ha Class)
        k = next(i for i, r in enumerate(righe) if re.match(rb'\t\t\t"(\^FFFFFF_|Class:|Compound on:)', r))
        testa = [b'\t\t\t"' + r.encode("ascii") + b'",' for r in DESCR[id_]] if id_ in DESCR else righe[:k]
        testa = [r if r.endswith(b",") else r + b"," for r in testa]
        resto = b"\n".join(righe[k:])
        for vecchio, nuovo in SET_SOSTITUZIONI.get(id_, []):
            assert vecchio.encode() in resto, (id_, vecchio)
            resto = resto.replace(vecchio.encode(), nuovo.encode())
        aggiunte = [b'\t\t\t"' + r.encode("ascii") + b'",' for r in note.get(id_, [])]
        corpo = b"\n".join(testa + aggiunte) + b"\n" + resto + b"\n"
        lua.append((b[:inizio] + corpo + b[fine:]).rstrip(b",\n") + b",\n")
    # Oggetti normali cambiati (oggetti_client.py): effetto nuovo ed eventuale numero di slot
    from oggetti_client import OGGETTI
    for id_, o in sorted(OGGETTI.items()):
        b = blocco(id_)
        assert b, id_
        b = b.replace(b"\r\n", b"\n")
        inizio = b.index(b"identifiedDescriptionName = {\n", b.index(b"identifiedDisplayName")) + len(b"identifiedDescriptionName = {\n")
        fine = b.index(b"\n\t\t}", inizio) + 1
        righe = b[inizio:fine].split(b"\n")[:-1]
        k = next(i for i, r in enumerate(righe) if re.match(rb'\t\t\t"Class:', r))
        testa = [b'\t\t\t"' + r.encode("ascii") + b'",' for r in o["descr"]]
        b = b[:inizio] + b"\n".join(testa + righe[k:]) + b"\n" + b[fine:]
        if "slot" in o:
            b, n = re.subn(rb"slotCount = \d+", b"slotCount = %d" % o["slot"], b)
            assert n == 1, id_
        lua.append(b.rstrip(b",\n") + b",\n")
    lua.append(b"}\n")

    def unisci(base, nuove):
        return base.rstrip(b"\r\n") + b"\r\n" + b"\r\n".join(nuove) + b"\r\n"
    return {"lua": b"".join(lua).replace(b"\n", b"\r\n"),
            "data\\cardprefixnametable.txt": unisci(prefissi_trad, pref),
            "data\\num2cardillustnametable.txt": unisci(illust_kro, ill),
            "data\\cardpostfixnametable.txt": unisci(postfissi_kro, post)}


def main():
    carte = carte_originali()
    assert len(carte) == len(EVOLVED), len(carte)  # ogni carta della tabella esiste nel database
    scrivi = [("db/import/item_db_evolved.yml", item_db(carte))]
    combo, n_combo = combo_db(carte)
    scrivi.append(("db/import/item_combos_evolved.yml", combo))
    scrivi.append(("npc/custom/projectnt/evolutore.txt", npc(carte)))
    for f, testo in scrivi:
        (RADICE / f).write_bytes(testo.replace("\n", "\r\n").encode("utf-8"))
        print(f"scritto {f}")
    print(f"{len(carte)} carte evolved, {n_combo} combo")


if __name__ == "__main__":
    sys.exit(main())
