// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

/**
 * Custom battle config initializations
 * Place the definition of custom battle configuration initializations in this file.
 *
 * Do not forget to add a comma at the end of the line, if you want to add another config
 *
 * Format:
 *	 { "name", &battle_config.<variable name>, <default value>, <minimum value>, <maximum value> },
 **/

	// Project NT: mostri Angry (custom/projectnt_angry.hpp)
	{ "projectnt_angry_chance", &battle_config.projectnt_angry_chance, 1000, 0, 10000, },
	{ "projectnt_angry_hp_rate", &battle_config.projectnt_angry_hp_rate, 300, 1, 100000, },
	{ "projectnt_angry_atk_rate", &battle_config.projectnt_angry_atk_rate, 150, 1, 10000, },
	{ "projectnt_angry_def_rate", &battle_config.projectnt_angry_def_rate, 130, 0, 10000, },
	{ "projectnt_angry_exp_rate", &battle_config.projectnt_angry_exp_rate, 200, 0, 10000, },
	{ "projectnt_angry_drop_rate", &battle_config.projectnt_angry_drop_rate, 200, 0, 10000, },

	// Project NT: mercato (custom/projectnt_mercato.cpp)
	{ "projectnt_mercato", &battle_config.projectnt_mercato, 1, 0, 1, },
	{ "projectnt_mercato_durata", &battle_config.projectnt_mercato_durata, 1440, 1, 525600, },
	{ "projectnt_mercato_negozi", &battle_config.projectnt_mercato_negozi, 1, 1, 100, },
	{ "projectnt_mercato_tassa", &battle_config.projectnt_mercato_tassa, 0, 0, 10000, },
	{ "projectnt_mercato_tassa_min", &battle_config.projectnt_mercato_tassa_min, 0, 0, INT_MAX, },
	{ "projectnt_mercato_fee_mappa", &battle_config.projectnt_mercato_fee_mappa, 400, 0, 1000000, },
	{ "projectnt_mercato_fee_max", &battle_config.projectnt_mercato_fee_max, 20000, 0, 10000000, },
	{ "projectnt_mercato_raggio", &battle_config.projectnt_mercato_raggio, 7, 1, 14, },
	{ "projectnt_mercato_distanza_negozi", &battle_config.projectnt_mercato_distanza_negozi, 1, 0, 10, },
	{ "projectnt_mercato_cella_si", &battle_config.projectnt_mercato_cella_si, 0, 0, INT_MAX, },
	{ "projectnt_mercato_cella_no", &battle_config.projectnt_mercato_cella_no, 0, 0, INT_MAX, },
	{ "projectnt_mercato_ricerche", &battle_config.projectnt_mercato_ricerche, 10, 1, 255, },
