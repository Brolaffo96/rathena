// Copyright (c) rAthena Dev Teams - Licensed under GNU GPL
// For more information, see LICENCE in the main folder

/**
 * Custom battle config structure
 * Place the definition of custom battle configuration structure members in this file.
 *
 * Make sure that the name you want is not already taken by looking into battle.hpp
 * Do not forget to add initilization logic to battle_config_init.inc
 *
 * Format:
 *	 <datatype> name;
 **/

// Project NT: mostri Angry (custom/projectnt_angry.hpp)
int32 projectnt_angry_chance; // probabilita' su 10000 (1000 = 10%)
int32 projectnt_angry_hp_rate; // HP in %
int32 projectnt_angry_atk_rate; // ATK in %
int32 projectnt_angry_def_rate; // DEF e MDEF in %
int32 projectnt_angry_exp_rate; // EXP in %
int32 projectnt_angry_drop_rate; // probabilita' dei drop in %
