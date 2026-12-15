// Project NT: scheda Buffs, cose comuni a icone_buff.cpp (icone sullo schermo) e voci_icone_buff.cpp (voci e ricerca).
#pragma once

#include "projectnt.hpp"

struct BuffInfo { // buff_elenco.inc, generato da tools/projectnt/buff_elenco.py
	int efst;
	const char* nome;
	int tipo;  // 0 buff, 1 debuff, 2 interruttore (Riding, Falcon...), 3 sistema
	int usato; // il nostro server lo usa: si trova nella ricerca
};
const BuffInfo* buff_info(int efst);   // nullptr se non e' in elenco
bool buff_nascosto(int efst);          // e' nella lista Hidden buffs
const PntIcona* buff_icona(int efst);  // icona dello stato dal client (nullptr se non c'e')
void icone_buff_posto_iniziale();      // le barre tornano sotto la minimappa
void voci_icone_buff_avvio();
