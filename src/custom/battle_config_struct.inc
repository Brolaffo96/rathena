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

// Project NT: mercato (custom/projectnt_mercato.cpp)
int32 projectnt_mercato; // 1 = negozi tenuti da un clone, 0 = vending normale di rAthena
int32 projectnt_mercato_durata; // minuti di apertura di un negozio
int32 projectnt_mercato_negozi; // negozi per account (la variabile #PNT_NEGOZI dell'account puo' alzarlo)
int32 projectnt_mercato_tassa; // tassa sulle vendite su 10000 (100 = 1%)
int32 projectnt_mercato_tassa_min; // vendite sotto questo totale senza tassa
int32 projectnt_mercato_fee_mappa; // costo a distanza: zeny per ogni mappa attraversata a piedi
int32 projectnt_mercato_fee_max; // costo a distanza verso una mappa che non si raggiunge (niente percorso)
int32 projectnt_mercato_raggio; // distanza massima della cella del negozio dal giocatore
int32 projectnt_mercato_distanza_negozi; // celle libere fra due negozi dei giocatori (gli NPC: min_npc_vendchat_distance)
int32 projectnt_mercato_cella_si; // effetto a terra delle celle libere (0 = niente)
int32 projectnt_mercato_cella_no; // effetto a terra delle celle occupate (0 = niente)
int32 projectnt_mercato_ricerche; // ricerche per ogni apertura del catalogo (NPC, @market)
