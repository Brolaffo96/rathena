// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

/**
 * Custom Script Commands
 * Place the body of custom script commands in this file.
 * Format:
 *	BUILDIN_FUNC(command_name)
 *	{
 *		<code>;
 *	}
 **/

//BUILDIN_FUNC(example)
//{
//	ShowInfo("buildin_example: It works!\n");
//	script_pushint(st,1);
//	return 0;
//}

// Project NT: aspetto della classe (projectnt_aspetto.hpp, NPC npc/custom/projectnt/stylist.txt)
#include <custom/projectnt_aspetto.hpp>
#include <custom/projectnt_mercato.hpp>

// pnt_aspetto_lista(<indice>): id della classe del n-esimo aspetto permesso al giocatore (0 = finiti)
BUILDIN_FUNC(pnt_aspetto_lista)
{
	map_session_data* sd;
	if (!script_rid2sd(sd)) {
		script_pushint(st, 0);
		return SCRIPT_CMD_SUCCESS;
	}
	int32 i = script_getnum(st, 2);
	std::vector<int32> aspetti = projectnt::aspetti_permessi(sd);
	script_pushint(st, (i >= 0 && i < static_cast<int32>(aspetti.size())) ? aspetti[i] : 0);
	return SCRIPT_CMD_SUCCESS;
}

// pnt_aspetto(<id classe>): mostra il personaggio come quella classe (0 = classe vera). Restituisce 1 se va bene.
BUILDIN_FUNC(pnt_aspetto)
{
	map_session_data* sd;
	if (!script_rid2sd(sd)) {
		script_pushint(st, 0);
		return SCRIPT_CMD_SUCCESS;
	}
	int32 id = script_getnum(st, 2);
	bool ok = (id == 0);
	for (int32 a : projectnt::aspetti_permessi(sd))
		if (a == id)
			ok = true;
	if (ok) {
		pc_setglobalreg(sd, add_str("PNT_LOOK"), id);
		projectnt::aggiorna_aspetto(sd);
	}
	script_pushint(st, ok ? 1 : 0);
	return SCRIPT_CMD_SUCCESS;
}

// Project NT: mercato (custom/projectnt_mercato.cpp). Comandi dell'NPC PNT_Negozio (i cloni ne sono duplicati).
// pnt_negozio_tempo(): secondi che restano se il clone e' del giocatore, -1 se non e' suo.
BUILDIN_FUNC(pnt_negozio_tempo)
{
	map_session_data* sd;
	if (!script_rid2sd(sd)) {
		script_pushint(st, -1);
		return SCRIPT_CMD_SUCCESS;
	}
	script_pushint(st, projectnt::mercato::secondi_rimasti(*sd, st->oid));
	return SCRIPT_CMD_SUCCESS;
}

// pnt_negozio_apri: mostra al giocatore la lista degli oggetti del clone.
BUILDIN_FUNC(pnt_negozio_apri)
{
	map_session_data* sd;
	if (script_rid2sd(sd))
		projectnt::mercato::mostra_lista(*sd, st->oid);
	return SCRIPT_CMD_SUCCESS;
}

// pnt_negozio_chiudi(): il proprietario chiude il negozio (subito dopo la fine dello script). 1 se va bene.
BUILDIN_FUNC(pnt_negozio_chiudi)
{
	map_session_data* sd;
	if (!script_rid2sd(sd)) {
		script_pushint(st, 0);
		return SCRIPT_CMD_SUCCESS;
	}
	script_pushint(st, projectnt::mercato::chiudi_dal_proprietario(*sd, st->oid) ? 1 : 0);
	return SCRIPT_CMD_SUCCESS;
}

// pnt_negozio_stato(): -1 se il clone non e' del giocatore, 0 negozio aperto, 1 in modifica, 2 buying store.
BUILDIN_FUNC(pnt_negozio_stato)
{
	map_session_data* sd;
	if (!script_rid2sd(sd)) {
		script_pushint(st, -1);
		return SCRIPT_CMD_SUCCESS;
	}
	script_pushint(st, projectnt::mercato::stato_negozio(*sd, st->oid));
	return SCRIPT_CMD_SUCCESS;
}

// pnt_negozio_modifica(): il proprietario modifica il negozio (subito dopo la fine dello script). 1 se va bene.
// Project NT: mercato. pnt_catalogo {"<nome o id>"}; apre il catalogo (come @market), con un testo cerca subito.
BUILDIN_FUNC(pnt_catalogo)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_SUCCESS;
	projectnt::mercato::apri_catalogo(*sd, script_hasdata(st, 2) ? script_getstr(st, 2) : nullptr);
	return SCRIPT_CMD_SUCCESS;
}

BUILDIN_FUNC(pnt_negozio_modifica)
{
	map_session_data* sd;
	if (!script_rid2sd(sd)) {
		script_pushint(st, 0);
		return SCRIPT_CMD_SUCCESS;
	}
	script_pushint(st, projectnt::mercato::modifica_dal_proprietario(*sd, st->oid) ? 1 : 0);
	return SCRIPT_CMD_SUCCESS;
}

#include <custom/projectnt_multi_refiner.hpp>

// Project NT: dialogo di raffinazione automatica (npc/custom/projectnt/raffina.txt).
BUILDIN_FUNC(pnt_raffina_apri)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_FAILURE;
	auto risultato = projectnt::raffina::apri(*sd, st->oid);
	script_pushint(st, risultato);
	return SCRIPT_CMD_SUCCESS;
}

BUILDIN_FUNC(pnt_raffina_voce)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_FAILURE;
	auto risultato = projectnt::raffina::voce(*sd, script_getnum(st, 2));
	script_pushstrcopy(st, risultato.c_str());
	return SCRIPT_CMD_SUCCESS;
}

BUILDIN_FUNC(pnt_raffina_livelli)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_FAILURE;
	auto risultato = projectnt::raffina::livelli(*sd, script_getnum(st, 2));
	script_pushstrcopy(st, risultato.c_str());
	return SCRIPT_CMD_SUCCESS;
}

BUILDIN_FUNC(pnt_raffina_preventivo)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_FAILURE;
	auto risultato = projectnt::raffina::preventivo(*sd, script_getnum(st, 2), script_getnum(st, 3), script_getnum(st, 4));
	script_pushint(st, risultato);
	return SCRIPT_CMD_SUCCESS;
}

BUILDIN_FUNC(pnt_raffina_rischio)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_FAILURE;
	script_pushint(st, projectnt::raffina::rischio(*sd, script_getnum(st, 2)));
	return SCRIPT_CMD_SUCCESS;
}

BUILDIN_FUNC(pnt_raffina_conferma)
{
	map_session_data* sd;
	if (!script_rid2sd(sd))
		return SCRIPT_CMD_FAILURE;
	const bool consenso_carte = script_hasdata(st, 3) && script_getnum(st, 3) == 1;
	auto risultato = projectnt::raffina::conferma(*sd, script_getnum(st, 2), consenso_carte);
	script_pushstrcopy(st, risultato.c_str());
	return SCRIPT_CMD_SUCCESS;
}
