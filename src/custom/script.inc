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
		pc_setglobalreg(sd, add_str("PNT_ASPETTO"), id);
		projectnt::aggiorna_aspetto(sd);
	}
	script_pushint(st, ok ? 1 : 0);
	return SCRIPT_CMD_SUCCESS;
}
