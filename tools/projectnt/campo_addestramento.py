"""Project NT: campo di addestramento di Prontera con i manichini di prova (Progetti futuri, punto 16).

Uso, dalla cartella principale del repository:
    python tools/projectnt/campo_addestramento.py
Scrive i file del server:
    db/import/mob_db_dummy.yml                    il manichino (mostro 21065: il client lo conosce gia')
    npc/custom/projectnt/campo_addestramento.txt  manichini, Dummy Trainer, Kafra del campo e
                                                  le funzioni delle Kafra con "Prontera Training Ground"
poi riavvio del map-server (mostro nuovo). Il client: prontera.rsw senza i 4 manichini 3D della mappa
(in mappe.grf), lo fa crea_patch_client.py con mappa_client().

Decisioni di Simone (28/11/2026):
- i 4 manichini 3D del campo a sud-est di Prontera (intorno a 220,54) si tolgono e al loro posto
  ci sono i nostri, che mostrano il danno (DPS) e si "trasformano" in un mostro scelto;
- una Kafra sulle mattonelle grigie a destra: salvataggio, deposito, deposito della gilda,
  teletrasporto, carretto;
- le Kafra di Prontera hanno la destinazione "Prontera Training Ground".
Le funzioni F_KafSet e F_KafTele si copiano da npc/kafras/functions_kafras.txt con la destinazione
in piu' (rAthena usa l'ultima definita): dopo un aggiornamento di rAthena si rilancia questo script.
"""
import re
import struct
from pathlib import Path

RADICE = Path(__file__).resolve().parents[2]
MAPPA = "prontera"
DUMMY_ID = 21065                     # Training Dummy (Medium) del kRO: sprite della barricata
DUMMY_HP = 100_000_000
MANICHINI = [(216, 60), (224, 60), (216, 48), (224, 48)]  # dove c'erano i manichini 3D
TRAINER = (229, 54, 2)               # NPC che trasforma i manichini (visibile da ogni lato)
KAFRA = (233, 56, 2)                 # Kafra del campo, sulle mattonelle grigie
ARRIVO = (220, 53)                   # dove porta il teletrasporto delle Kafra
DESTINAZIONE = "Prontera Training Ground"
PREZZO = 0                           # zeny del teletrasporto verso il campo
FONTANA = ("Prontera Fountain", 156, 191, 0)  # in piu' nella Kafra del campo: nome, x, y, zeny
SECONDI_FINE = 5                     # secondi senza danni dopo i quali il manichino da' il riepilogo
SECONDI_RESET = 60                   # un manichino trasformato che nessuno colpisce torna normale


MOB_DB = f"""# Generato da tools/projectnt/campo_addestramento.py: non modificarlo a mano.
# Manichino del campo di addestramento: non si muove, non attacca, non da' EXP ne' drop.
Header:
  Type: MOB_DB
  Version: 5

Body:
  - Id: {DUMMY_ID}
    AegisName: S_DUMMY_100_MEDIUM
    Name: Training Dummy
    Level: 1
    Hp: {DUMMY_HP}
    Size: Medium
    Race: Formless
    Element: Neutral
    ElementLevel: 1
    WalkSpeed: 1000
    # Senza DamageMotion il client non mostra l'aspetto del critico (rathena/rathena#6639)
    DamageMotion: 480
    Ai: 06
    Modes:
      KnockBackImmune: true
      TeleportBlock: true
"""


NPC = r"""//===== Project NT ===========================================
//= Campo di addestramento di Prontera: manichini di prova, Dummy Trainer, Kafra del campo.
//= Generato da tools/projectnt/campo_addestramento.py: non modificarlo a mano.
//============================================================

// Manichini: ogni secondo si guarda quanti HP hanno perso; sopra la testa compaiono DPS e totale.
// Dopo @@FINE@@ secondi senza danni il manichino dice il riepilogo e torna pieno.
// Un manichino trasformato che nessuno colpisce per @@RESET@@ secondi torna un manichino normale.
// Variabili per manichino: .gid, .tipo (mostro, 0 = normale), .owner (chi l'ha trasformato),
// .uso (ultima trasformazione o colpo, in ms), .attivo (colpito negli ultimi @@FINE@@ secondi).
-	script	ProjectNT_Dummy	-1,{
OnInit:
	setarray .x, @@X@@;
	setarray .y, @@Y@@;
	for (.@i = 0; .@i < getarraysize(.x); .@i++) {
		// le celle dei vecchi manichini 3D (la sua e quelle a ovest, sud e sud-ovest) erano muri
		setcell "@@MAPPA@@", .x[.@i] - 1, .y[.@i] - 1, .x[.@i], .y[.@i], cell_walkable, true;
		setcell "@@MAPPA@@", .x[.@i] - 1, .y[.@i] - 1, .x[.@i], .y[.@i], cell_shootable, true;
		callsub S_Crea, .@i;
	}
	initnpctimer;
	end;

S_Crea:
	.@i = getarg(0);
	monster "@@MAPPA@@", .x[.@i], .y[.@i], "Training Dummy", @@ID@@, 1, strnpcinfo(3) + "::OnMorto";
	.gid[.@i] = $@mobid[0];
	.attivo[.@i] = 0;
	if (.tipo[.@i])
		callfunc "F_PNT_Dummy", .@i, .tipo[.@i], .owner[.@i];
	getunitdata .gid[.@i], .@u;  // getunitdata riempie un array: .@u[UMOB_HP], .@u[UMOB_MAXHP]...
	.hp[.@i] = .@u[UMOB_HP];
	return;

// Non dovrebbe succedere (si curano sempre), ma se un manichino muore si rifa'
OnMorto:
	for (.@i = 0; .@i < getarraysize(.x); .@i++)
		if (!unitexists(.gid[.@i]))
			callsub S_Crea, .@i;
	end;

OnTimer1000:
	.@ora = gettimetick(0);
	for (.@i = 0; .@i < getarraysize(.x); .@i++) {
		.@gid = .gid[.@i];
		if (!unitexists(.@gid))
			continue;
		getunitdata .@gid, .@u;
		.@hp = .@u[UMOB_HP];
		.@max = .@u[UMOB_MAXHP];
		.@danno = .hp[.@i] - .@hp;
		if (.@danno > 0) {
			if (!.attivo[.@i]) {
				.attivo[.@i] = 1;
				.inizio[.@i] = .@ora - 1000;
				.totale[.@i] = 0;
			}
			.totale[.@i] += .@danno;
			.ultimo[.@i] = .@ora;
			.uso[.@i] = .@ora;
		}
		if (.attivo[.@i]) {
			.@durata = max(1000, .ultimo[.@i] - .inizio[.@i]);
			.@dps = .totale[.@i] * 1000 / .@durata;
			if (.@ora - .ultimo[.@i] >= @@FINE@@ * 1000) {
				unittalk .@gid, "Total: " + F_InsertComma(.totale[.@i]) + " damage in " + (.@durata / 1000) + " s (DPS " + F_InsertComma(.@dps) + ")";
				.attivo[.@i] = 0;
				.@hp = .@max;
				setunitdata .@gid, UMOB_HP, .@max;
			} else if (.@danno > 0)
				unittalk .@gid, "DPS " + F_InsertComma(.@dps) + " | Total " + F_InsertComma(.totale[.@i]);
		}
		// Sempre lontano dalla morte
		if (.@hp < .@max / 2) {
			.@hp = .@max;
			setunitdata .@gid, UMOB_HP, .@max;
		}
		.hp[.@i] = .@hp;
		// Trasformato ma nessuno lo usa da @@RESET@@ secondi: torna normale
		if (.tipo[.@i] && !.attivo[.@i] && .@ora - .uso[.@i] >= @@RESET@@ * 1000) {
			callfunc "F_PNT_Dummy", .@i, 0, 0;
			unittalk .@gid, "No one is training with me: back to a normal dummy.";
		}
	}
	initnpctimer;
	end;
}

// 1 se il manichino getarg(0) e' libero per il giocatore: nessuno lo sta colpendo e non e' trasformato
// da un altro giocatore da meno di @@RESET@@ secondi. Chi l'ha trasformato puo' sempre cambiarlo.
function	script	F_PNT_DummyLibero	{
	.@i = getarg(0);
	if (getvariableofnpc(.owner[.@i], "ProjectNT_Dummy") == getcharid(0))
		return 1;
	if (getvariableofnpc(.attivo[.@i], "ProjectNT_Dummy"))
		return 0;
	if (getvariableofnpc(.tipo[.@i], "ProjectNT_Dummy") && gettimetick(0) - getvariableofnpc(.uso[.@i], "ProjectNT_Dummy") < @@RESET@@ * 1000)
		return 0;
	return 1;
}

// Trasforma il manichino getarg(0) nel mostro getarg(1) (0 = manichino normale): stesso aspetto,
// livello, taglia, razza, elemento, DEF, MDEF e statistiche. Non cambia la classe (Boss/normale).
// getarg(2): il personaggio che l'ha trasformato (0 = nessuno).
function	script	F_PNT_Dummy	{
	.@gid = getvariableofnpc(.gid[getarg(0)], "ProjectNT_Dummy");
	.@mob = getarg(1);
	set getvariableofnpc(.tipo[getarg(0)], "ProjectNT_Dummy"), .@mob;
	set getvariableofnpc(.owner[getarg(0)], "ProjectNT_Dummy"), (.@mob ? getarg(2) : 0);
	set getvariableofnpc(.uso[getarg(0)], "ProjectNT_Dummy"), gettimetick(0);
	if (!.@mob)
		.@mob = @@ID@@;
	setunitdata .@gid, UMOB_CLASS, .@mob;  // aspetto (sprite) del mostro
	setunitdata .@gid, UMOB_LEVEL, getmonsterinfo(.@mob, MOB_LV);
	setunitdata .@gid, UMOB_SIZE, getmonsterinfo(.@mob, MOB_SIZE);
	setunitdata .@gid, UMOB_RACE, getmonsterinfo(.@mob, MOB_RACE);
	setunitdata .@gid, UMOB_ELETYPE, getmonsterinfo(.@mob, MOB_ELEMENT);
	setunitdata .@gid, UMOB_ELELEVEL, getmonsterinfo(.@mob, MOB_ELEMENTLV);
	setunitdata .@gid, UMOB_DEF, getmonsterinfo(.@mob, MOB_DEF);
	setunitdata .@gid, UMOB_MDEF, getmonsterinfo(.@mob, MOB_MDEF);
	setunitdata .@gid, UMOB_STR, getmonsterinfo(.@mob, MOB_STR);
	setunitdata .@gid, UMOB_AGI, getmonsterinfo(.@mob, MOB_AGI);
	setunitdata .@gid, UMOB_VIT, getmonsterinfo(.@mob, MOB_VIT);
	setunitdata .@gid, UMOB_INT, getmonsterinfo(.@mob, MOB_INT);
	setunitdata .@gid, UMOB_DEX, getmonsterinfo(.@mob, MOB_DEX);
	setunitdata .@gid, UMOB_LUK, getmonsterinfo(.@mob, MOB_LUK);
	getunitdata .@gid, .@u;
	setunitdata .@gid, UMOB_HP, .@u[UMOB_MAXHP];
	setunitname .@gid, (getarg(1) ? "Dummy: " + getmonsterinfo(.@mob, MOB_NAME) : "Training Dummy");
	return;
}

@@MAPPA@@,@@TRAINER@@	script	Dummy Trainer	4_M_KNIGHT_BLACK,{
	setarray .@nomi$, "Top left", "Top right", "Bottom left", "Bottom right";
	mes "[Dummy Trainer]";
	mes "Hit the dummies to measure your damage: above each dummy you will see your ^0000FFDPS^000000 and the total damage.";
	mes "I can also turn a dummy into a monster: same look, level, size, race, element, DEF and MDEF.";
	mes "A dummy that no one attacks for @@RESET_MIN@@ goes back to normal.";
	next;
	switch (select("Transform a dummy:Reset my dummies:Leave")) {
	case 1:
		break;
	case 2:
		.@n = 0;
		for (.@i = 0; .@i < 4; .@i++) {
			if (callfunc("F_PNT_DummyLibero", .@i) && getvariableofnpc(.tipo[.@i], "ProjectNT_Dummy")) {
				callfunc "F_PNT_Dummy", .@i, 0, 0;
				.@n++;
			}
		}
		mes "[Dummy Trainer]";
		mes (.@n ? "Done: " + .@n + " dummies are back to normal." : "There is nothing to reset: busy dummies belong to other players.");
		close;
	default:
		close;
	}
	// Elenco con lo stato: [FREE] verde, [BUSY] rosso, e il mostro attuale
	.@liberi = 0;
	.@menu$ = "";
	for (.@i = 0; .@i < 4; .@i++) {
		.@libero[.@i] = callfunc("F_PNT_DummyLibero", .@i);
		.@liberi += .@libero[.@i];
		.@tipo = getvariableofnpc(.tipo[.@i], "ProjectNT_Dummy");
		.@menu$ += .@nomi$[.@i] + (.@tipo ? " (" + getmonsterinfo(.@tipo, MOB_NAME) + ")" : "")
			+ (.@libero[.@i] ? " ^00AA00[FREE]^000000" : " ^FF0000[BUSY]^000000") + ":";
	}
	.@menu$ += "All four" + (.@liberi == 4 ? " ^00AA00[FREE]^000000" : " ^FF0000[BUSY]^000000");
	mes "[Dummy Trainer]";
	mes "Which dummy?";
	next;
	.@d = select(.@menu$) - 1;
	if ((.@d < 4 && !.@libero[.@d]) || (.@d == 4 && .@liberi < 4)) {
		mes "[Dummy Trainer]";
		mes "That dummy is ^FF0000busy^000000: another player is training with it.";
		mes "Choose a free one, or wait: a dummy that no one attacks for @@RESET_MIN@@ goes back to normal.";
		close;
	}
	mes "[Dummy Trainer]";
	mes "Write the ID of the monster (for example 1002 for Poring).";
	mes "Write 0 to turn it back into a normal dummy.";
	next;
	input .@mob, 0, 99999;
	if (.@mob && getmonsterinfo(.@mob, MOB_LV) < 0) {
		mes "[Dummy Trainer]";
		mes "I don't know any monster with ID " + .@mob + ".";
		close;
	}
	// Di nuovo: qualcuno puo' averlo preso mentre scrivevi
	for (.@i = 0; .@i < 4; .@i++) {
		if ((.@d == 4 || .@d == .@i) && !callfunc("F_PNT_DummyLibero", .@i)) {
			mes "[Dummy Trainer]";
			mes "Too late: another player has just started using " + (.@d == 4 ? "one of the dummies" : "that dummy") + ".";
			close;
		}
	}
	for (.@i = 0; .@i < 4; .@i++)
		if (.@d == 4 || .@d == .@i)
			callfunc "F_PNT_Dummy", .@i, .@mob, getcharid(0);
	mes "[Dummy Trainer]";
	if (.@mob)
		mes "Done: the " + (.@d == 4 ? "dummies now behave" : "dummy now behaves") + " like ^0000FF" + getmonsterinfo(.@mob, MOB_NAME) + "^000000 (level " + getmonsterinfo(.@mob, MOB_LV) + ").";
	else
		mes "Done: back to a normal dummy.";
	close;
}

// Kafra del campo: salvataggio, deposito, deposito della gilda, teletrasporto, carretto
@@MAPPA@@,@@KAFRA@@	script	Kafra Employee#pnt_campo	113,{
	cutin "kafra_05", 2;
	callfunc "F_KafSet";
	// Qui il campo stesso non serve: al suo posto la fontana di Prontera
	for (.@k = 0; .@k < getarraysize(@wrpD$); .@k++) {
		if (@wrpD$[.@k] == "@@DEST@@") {
			@wrpD$[.@k] = "@@FONTANA@@";
			@wrpP[.@k] = @@PREZZO_FONTANA@@;
			@wrpC$[.@k] = @wrpD$[.@k] + " -> " + @wrpP[.@k] + " z";
		}
	}
	mes "[Kafra Employee]";
	mes "Welcome to the Prontera Training Ground!";
	mes "How may I assist you?";
	next;
	while (true) {
		switch (select("Save:Use Storage:Use Guild Storage:Use Teleport Service:Rent a Pushcart:Cancel")) {
		case 1:
			savepoint "@@MAPPA@@", @@SALVA@@, 1, 1;
			callfunc "F_KafEnd", 0, 1, "at the Prontera Training Ground";
			end;
		case 2:
			callfunc "F_KafStor", 0, 40, 0;
			next;
			break;
		case 3:
			callfunc "F_KafStor", 1, 0;
			next;
			break;
		case 4:
			callfunc "F_KafTele", 0;
			next;
			break;
		case 5:
			if (callfunc("F_KafCart", 0, 800) == 1)
				next;
			break;
		default:
			callfunc "F_KafEnd", 0, 0;
			end;
		}
	}
}

// Funzioni delle Kafra copiate da npc/kafras/functions_kafras.txt con "@@DEST@@" in piu'
@@FUNZIONI@@
"""


def funzioni_kafra():
    testo = (RADICE / "npc/kafras/functions_kafras.txt").read_text(encoding="utf-8").replace("\r\n", "\n")

    def funzione(nome):
        m = re.search(r"(?ms)^function\tscript\t" + nome + r"\t\{\n.*?^\}\n", testo)
        assert m, nome
        return m.group(0)
    kafset, kaftele = funzione("F_KafSet"), funzione("F_KafTele")
    # destinazione nell'elenco delle Kafra di Prontera
    m = re.search(r'(if \(\.@map\$ == "prontera"\) \{\n\t\tsetarray @wrpD\$\[0\], )(.*?);\n\t\tsetarray @wrpP\[0\], (.*?);', kafset)
    assert m, "elenco di Prontera non trovato in F_KafSet"
    kafset = kafset.replace(m.group(0), f'{m.group(1)}{m.group(2)}, "{DESTINAZIONE}";\n\t\tsetarray @wrpP[0], {m.group(3)}, {PREZZO};')
    # dove porta
    a = '\telse if (@wrpD$[.@j] == "Umbala")'
    assert a in kaftele, "F_KafTele cambiata"
    kaftele = kaftele.replace(a, f'\telse if (@wrpD$[.@j] == "{DESTINAZIONE}") warp "{MAPPA}", {ARRIVO[0]}, {ARRIVO[1]};\n'
                              f'\telse if (@wrpD$[.@j] == "{FONTANA[0]}") warp "{MAPPA}", {FONTANA[1]}, {FONTANA[2]};\n' + a)
    return kaftele + "\n" + kafset


def npc():
    s = NPC
    for k, v in {"@@X@@": ", ".join(str(x) for x, _ in MANICHINI), "@@Y@@": ", ".join(str(y) for _, y in MANICHINI),
                 "@@MAPPA@@": MAPPA, "@@ID@@": str(DUMMY_ID), "@@FINE@@": str(SECONDI_FINE),
                 "@@TRAINER@@": ",".join(map(str, TRAINER)), "@@KAFRA@@": ",".join(map(str, KAFRA)),
                 "@@SALVA@@": f"{KAFRA[0] - 1}, {KAFRA[1]}", "@@DEST@@": DESTINAZIONE,
                 "@@FONTANA@@": FONTANA[0], "@@PREZZO_FONTANA@@": str(FONTANA[3]),
                 "@@RESET@@": str(SECONDI_RESET),
                 "@@RESET_MIN@@": f"{SECONDI_RESET // 60} minute" + ("s" if SECONDI_RESET >= 120 else ""),
                 "@@FUNZIONI@@": funzioni_kafra()}.items():
        s = s.replace(k, v)
    return s


# ---------------------------------------------------------------- client: prontera.rsw senza i manichini 3D
MODELLO_MANICHINO = "목각인형"  # "bambola di legno" nella cartella dei modelli di Prontera


def mappa_client(leggi_grf, dati_grf, larghezza=312, altezza=392):
    """prontera.rsw senza i modelli 3D dei manichini vicini ai nostri e prontera.gat con le loro celle libere."""
    d = bytearray(leggi_grf(dati_grf, f"data\\{MAPPA}.rsw"))
    assert d[:4] == b"GRSW" and (d[4], d[5]) == (2, 1), "versione di prontera.rsw inattesa"
    p = 6 + 40 * 4 + 24 + 36 + 16  # nomi dei file, acqua, luce, terreno (versione 2.1)
    n = struct.unpack("<i", d[p:p + 4])[0]
    pos_n, p = p, p + 4
    togli = []
    for _ in range(n):
        inizio = p
        tipo = struct.unpack("<i", d[p:p + 4])[0]
        p += 4
        if tipo == 1:
            modello = bytes(d[p + 52:p + 132]).split(b"\0")[0].decode("cp949", "replace")
            x, _, z = struct.unpack("<3f", d[p + 212:p + 224])
            p += 248
            cx, cy = x / 5 + larghezza / 2, z / 5 + altezza / 2
            if MODELLO_MANICHINO in modello and any(abs(cx - mx) <= 2 and abs(cy - my) <= 2 for mx, my in MANICHINI):
                togli.append((inizio, p))
        elif tipo == 2:
            p += 108
        elif tipo == 3:
            p += 192
        elif tipo == 4:
            p += 116
        else:
            raise ValueError(f"oggetto sconosciuto {tipo} in {MAPPA}.rsw")
    assert len(togli) == len(MANICHINI), f"trovati {len(togli)} manichini 3D invece di {len(MANICHINI)}"
    for inizio, fine in reversed(togli):
        del d[inizio:fine]
    d[pos_n:pos_n + 4] = struct.pack("<i", n - len(togli))
    # prontera.gat: le celle dei vecchi manichini 3D (la sua e quelle a ovest, sud e sud-ovest) erano muri
    # (tipo 1): libere, come fa il server con setcell, altrimenti il client non fa attaccare da quei lati
    g = bytearray(leggi_grf(dati_grf, f"data\\{MAPPA}.gat"))
    assert g[:4] == b"GRAT", "prontera.gat inatteso"
    w, h = struct.unpack_from("<ii", g, 6)
    assert (w, h) == (larghezza, altezza), (w, h)
    for mx, my in MANICHINI:
        for x in (mx - 1, mx):
            for y in (my - 1, my):
                k = 14 + (y * w + x) * 20 + 16
                assert struct.unpack_from("<i", g, k)[0] in (0, 1), (x, y)
                struct.pack_into("<i", g, k, 0)
    return {f"data\\{MAPPA}.rsw": bytes(d), f"data\\{MAPPA}.gat": bytes(g)}


def main():
    (RADICE / "db/import/mob_db_dummy.yml").write_bytes(MOB_DB.replace("\n", "\r\n").encode("utf-8"))
    print("scritto db/import/mob_db_dummy.yml")
    (RADICE / "npc/custom/projectnt/campo_addestramento.txt").write_bytes(npc().replace("\n", "\r\n").encode("utf-8"))
    print("scritto npc/custom/projectnt/campo_addestramento.txt")


if __name__ == "__main__":
    main()
