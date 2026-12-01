// Project NT: stato delle skill platinum del Monk (01/12/2026), dentro map_session_data (pc.hpp).
// Solo tipi semplici: questo file e' incluso da pc.hpp. La logica e' in projectnt_monk.hpp.
#pragma once

#include <vector>

#include <common/cbasetypes.hpp>
#include <common/timer.hpp>

namespace projectnt {
	struct MonkState {
		// Combo Save (interruttore): registra la combo fatta dopo l'ultimo Triple Attack
		bool registra = false;
		bool catena_aperta = false;      // c'e' stato un Triple Attack: le skill di combo dopo si registrano
		std::vector<uint16> catena;      // combo in corso (Chain Combo in poi)
		std::vector<uint16> ultima;      // ultima combo registrata (quella che si salva spegnendo Combo Save)

		// Combo Repeat: esegue la combo salvata, una skill alla volta
		std::vector<uint16> coda;
		size_t passo = 0;
		int32 bersaglio = 0;
		int32 timer = INVALID_TIMER;
		t_tick attesa_da = 0;            // da quando aspetta la skill di questo passo

		// Relocation Target Attack (interruttore): Body Relocation su un mostro, poi attacco
		bool relocation_attacco = false;
		int32 relocation_bersaglio = 0;
	};
}
