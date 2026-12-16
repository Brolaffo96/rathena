// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

/**
 * Custom Atcommands
 * Place the body of custom atcommands in this file.
 * Format:
 *	ACMD_FUNC(command_name)
 *	{
 *		<code>;
 *	}
 **/

//ACMD_FUNC(newcommand)
//{
//	clif_displaymessage(fd, "It works!");
//	clif_specialeffect(&sd->bl, EF_HEARTCASTING, AREA);
//	return 0;
//}

#include <sstream>
#include <string>
#include <vector>

#include <custom/projectnt_mercato.hpp>
#include <custom/projectnt_dll.hpp>

ACMD_FUNC(refineui2)
{
	nullpo_retr(-1, sd);
	if (!battle_config.feature_refineui || sd->state.refineui_open) {
		clif_displaymessage(fd, msg_txt(sd, sd->state.refineui_open ? 775 : 774));
		return -1;
	}
	if (sd->pnt_dll < projectnt::raffina::rete::VERSIONE) {
		clif_displaymessage(fd, "Multi Refiner requires the Project NT client.");
		return -1;
	}
	if (projectnt::raffina::apri(*sd, 0) >= 0) {
		clif_displaymessage(fd, "Cannot open Multi Refiner right now.");
		return -1;
	}
	return 0;
}

// Project NT: @buffs <skill> [<skill> ...]
// Lancia su di te (o, con #buffs <nome>, su un altro giocatore) le skill indicate, al livello massimo,
// senza costo in SP, tempo di lancio, ritardo o requisiti (arma, oggetti).
// Le skill si scrivono come ID (29) o nome interno (AL_INCAGI), separate da spazi:
//   @buffs 29 34 33 361     -> Increase AGI, Blessing, Angelus, Assumptio
// Le skill di attacco, quelle a terra e le passive vengono saltate.
ACMD_FUNC(buffs)
{
	nullpo_retr(-1, sd);

	if (!message || !*message) {
		clif_displaymessage(fd, "Uso: @buffs <skill> [<skill> ...] (ID o nome, es. @buffs 29 34 AL_ANGELUS)");
		clif_displaymessage(fd, "Le skill vengono lanciate al livello massimo, senza costo.");
		return -1;
	}

	char buf[CHAT_SIZE_MAX];
	int32 fatti = 0;

	// Prima si dividono tutte le parole, poi si lanciano le skill: non usare strtok qui,
	// perche' clif_displaymessage lo usa a sua volta e il ciclo si fermerebbe alla prima skill.
	std::vector<std::string> parole;
	{
		std::string lista = message;
		for (char& ch : lista)
			if (ch == ',')
				ch = ' ';
		std::istringstream in(lista);
		std::string parola;
		while (in >> parola)
			parole.push_back(parola);
	}

	for (const std::string& parola : parole) {
		const char* tok = parola.c_str();
		uint16 skill_id = 0;
		if (ISDIGIT(tok[0])) {
			int32 n = atoi(tok);
			if (n > 0 && n <= UINT16_MAX)
				skill_id = static_cast<uint16>(n);
		} else
			skill_id = skill_name2id(tok);

		if (skill_id == 0 || !skill_db.find(skill_id)) {
			safesnprintf(buf, sizeof(buf), "%s: skill inesistente.", tok);
			clif_displaymessage(fd, buf);
			continue;
		}

		int32 inf = skill_get_inf(skill_id);
		if (inf == INF_PASSIVE_SKILL || (inf & (INF_ATTACK_SKILL | INF_GROUND_SKILL))) {
			safesnprintf(buf, sizeof(buf), "%s (%s): non e' un buff (passiva, di attacco o a terra), saltata.", tok, skill_get_name(skill_id));
			clif_displaymessage(fd, buf);
			continue;
		}

		uint16 skill_lv = static_cast<uint16>(skill_get_max(skill_id));
		if (skill_lv == 0)
			skill_lv = 1;

		// Canzoni ed ensemble (aree che seguono chi canta): si da' direttamente il loro status, per tutta
		// la durata della canzone, senza area e senza compagno (solo con questo comando)
		if (sc_type sc = skill_get_sc(skill_id); sc != SC_NONE && skill_get_inf2_(skill_id, { INF2_ISSONG, INF2_ISENSEMBLE }))
			sc_start(sd, sd, sc, 100, skill_lv, skill_get_time(skill_id, skill_lv));
		else
			skill_castend_nodamage_id(sd, sd, skill_id, skill_lv, gettick(), 0);
		safesnprintf(buf, sizeof(buf), "%s livello %d", skill_get_desc(skill_id), skill_lv);
		clif_displaymessage(fd, buf);
		fatti++;
	}

	if (fatti == 0)
		return -1;
	return 0;
}

// Project NT: @achieve <id achievement>
// Completa subito un achievement (ricompense e titolo compresi), come il comando di script achievementcomplete.
// Serve per provare i titoli: es. @achieve 200000 da' il titolo 1000 "Junction of life".
ACMD_FUNC(achieve)
{
	nullpo_retr(-1, sd);

	int32 id = 0;
	if (!message || sscanf(message, "%11d", &id) < 1 || !achievement_db.exists(id)) {
		clif_displaymessage(fd, "Uso: @achieve <id> (un achievement che esiste in achievement_db)");
		return -1;
	}
	int32 i;
	ARR_FIND(0, sd->achievement_data.count, i, sd->achievement_data.achievements[i].achievement_id == id);
	if (i == sd->achievement_data.count)
		achievement_add(sd, id);
	achievement_update_achievement(sd, id, true);
	clif_displaymessage(fd, "Achievement completato: prendi la ricompensa dalla finestra degli achievement.");
	return 0;
}

// Project NT: @provacelle <da> <a>
// Mostra in fila gli effetti a terra con id da..a (al massimo 60), visti solo da te, per scegliere quelli
// delle celle libere e occupate del mercato (projectnt_mercato_cella_si / _no in conf/import/battle_conf.txt).
ACMD_FUNC(provacelle)
{
	nullpo_retr(-1, sd);

	int32 da = 0, a = 0;
	if (!message || sscanf(message, "%11d %11d", &da, &a) < 1) {
		clif_displaymessage(fd, "Uso: @provacelle <da> <a> (es. @provacelle 126 185)");
		return -1;
	}
	if (a == 0)
		a = da;
	projectnt::mercato::prova_celle(*sd, da, a);
	return 0;
}

// Project NT: mercato. @market apre il catalogo dei negozi (ricerca universale), con l'acquisto a distanza.
ACMD_FUNC(market)
{
	nullpo_retr(-1, sd);

	// @market da solo apre il catalogo, @market <nome o id> cerca subito (nome parziale, senza maiuscole).
	// I messaggi li manda apri_catalogo: niente "@market failed".
	projectnt::mercato::apri_catalogo(*sd, message);
	return 0;
}

// Project NT: @settings [scheda] apre la finestra Project NT Settings dell'estensione del client
// (tools/projectnt/dll/impostazioni.cpp). Senza la DLL non c'e' nessuna finestra: lo si dice in inglese.
ACMD_FUNC(settings)
{
	nullpo_retr(-1, sd);

	if (!projectnt::dll::apri_impostazioni(*sd, message)) {
		clif_displaymessage(fd, sd->pnt_dll == 0 ? "The Project NT settings need the Project NT client (start the game with Avvia_ProjectNT.exe)."
		                                         : "Your client is out of date: start the game with Avvia_ProjectNT.exe to update it.");
		return -1;
	}
	return 0;
}

// Project NT: mercato. @provanegozi <quanti>: negozi finti (solo in memoria) per provare il catalogo; 0 li toglie.
ACMD_FUNC(provanegozi)
{
	nullpo_retr(-1, sd);

	int32 quanti = -1;
	if (!message || sscanf(message, "%11d", &quanti) < 1 || quanti < 0) {
		clif_displaymessage(fd, "Uso: @provanegozi <quanti> (es. @provanegozi 300), @provanegozi 0 li toglie");
		return -1;
	}
	int32 n = projectnt::mercato::prova_negozi(*sd, quanti);
	char testo[CHAT_SIZE_MAX];
	if (quanti == 0)
		safesnprintf(testo, sizeof(testo), "Negozi di prova tolti: %d.", n);
	else
		safesnprintf(testo, sizeof(testo), "Negozi di prova creati: %d (solo in memoria, spariscono al riavvio).", n);
	clif_displaymessage(fd, testo);
	return 0;
}

// Project NT: mercato. @provavendite <giorni>: vendite finte nello storico nei giorni prima di oggi (massimo 30), per
// provare la Price history. @provavendite 0 svuota TUTTO lo storico delle vendite (solo sul server di prova).
ACMD_FUNC(provavendite)
{
	nullpo_retr(-1, sd);

	int32 giorni = -1;
	if (!message || sscanf(message, "%11d", &giorni) < 1 || giorni < 0) {
		clif_displaymessage(fd, "Uso: @provavendite <giorni> (es. @provavendite 30), @provavendite 0 svuota tutto lo storico");
		return -1;
	}
	int32 n = projectnt::mercato::prova_vendite(giorni);
	char testo[CHAT_SIZE_MAX];
	if (n < 0)
		safesnprintf(testo, sizeof(testo), "Storico delle vendite non disponibile (tabella pnt_mercato_vendite, vedi la console).");
	else if (giorni == 0)
		safesnprintf(testo, sizeof(testo), "Storico delle vendite svuotato.");
	else
		safesnprintf(testo, sizeof(testo), "Vendite finte scritte: %d, negli ultimi %d giorni prima di oggi.", n, std::min(giorni, 30));
	clif_displaymessage(fd, testo);
	return 0;
}

// Project NT: mercato. @pricecheck <nome o id dell'oggetto>: prezzi nei negozi e vendite degli ultimi 7 giorni.
ACMD_FUNC(pricecheck)
{
	nullpo_retr(-1, sd);

	if (!projectnt::mercato::attivo()) {
		clif_displaymessage(fd, "The market is not available.");
		return -1;
	}
	if (!message || !*message) {
		clif_displaymessage(fd, "Usage: @pricecheck <item name or id> (e.g. @pricecheck red pot, @pricecheck 501)");
		return -1;
	}
	projectnt::mercato::controlla_prezzo(*sd, message); // nome parziale (senza maiuscole e spazi) o id
	return 0;
}

// Project NT: mercato. @marketlog [nome del personaggio | id dell'oggetto] [quante righe]: registro delle vendite dei
// negozi (chi ha comprato cosa, da chi, prezzo, fee, tassa). Per i GM (non nel gruppo dei giocatori).
ACMD_FUNC(marketlog)
{
	nullpo_retr(-1, sd);

	if (!projectnt::mercato::attivo()) {
		clif_displaymessage(fd, "The market is not available.");
		return -1;
	}
	projectnt::mercato::registro(*sd, message);
	return 0;
}

// Project NT: @pntping [testo]
// Prova dei pacchetti fra il server e l'estensione del client (src/custom/projectnt_dll.hpp): la DLL scrive il testo
// sullo schermo e risponde; il server scrive in chat il tempo di andata e ritorno.
ACMD_FUNC(pntping)
{
	nullpo_retr(-1, sd);
	if (projectnt::dll::versione(*sd) == 0) {
		clif_displaymessage(fd, "Project NT DLL: your client has no Project NT DLL (or it did not say hello).");
		return -1;
	}
	const char* testo = (message != nullptr && *message != '\0') ? message : "Ping from the server!";
	projectnt::dll::manda_ping(*sd, testo);
	clif_displaymessage(fd, "Project NT DLL: ping sent.");
	return 0;
}

// Project NT: scheda Loot di Project NT Settings (src/custom/projectnt_loot.hpp). @autoloot, @alootid e @autoloottype
// (ACMD_DEF2 in atcommand.cpp) cambiano le voci salvate del personaggio invece dello stato di rAthena.
#include <custom/projectnt_loot.hpp>
ACMD_FUNC(pnt_autoloot)
{
	nullpo_retr(-1, sd);
	return projectnt::loot::cmd_autoloot(fd, *sd, message);
}

ACMD_FUNC(pnt_alootid)
{
	nullpo_retr(-1, sd);
	return projectnt::loot::cmd_alootid(fd, *sd, message);
}

ACMD_FUNC(pnt_autoloottype)
{
	nullpo_retr(-1, sd);
	return projectnt::loot::cmd_autoloottype(fd, *sd, message);
}
