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
