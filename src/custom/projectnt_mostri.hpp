// Project NT: scheda "Monsters" (sezione Display) della finestra Project NT Settings, gruppo J di
// tools/projectnt/client/impostazioni_piano.md: nomi delle skill dei mostri sopra la testa.
// Le voci le registra la DLL (tools/projectnt/dll/voci_mostri.cpp); qui il server le usa.
//
// Voci dell'account (#PNTI_<chiave>, projectnt_impostazioni.hpp). Chiavi e predefiniti UGUALI a voci_mostri.cpp:
// - skill_mostri: 0 tutti i mostri, 1 MVP e mini boss (predefinito), 2 solo MVP, 3 nessuno.
// Gli homunculus no: il client scrive gia' da solo il nome delle loro skill (provato da Simone il 06/12/2026).
//
// Quando un mostro comincia una skill, unit_skilluse_id2 / unit_skilluse_pos2 (unit.cpp) chiamano
// `annuncia` subito dopo clif_skillcasting: e' l'inizio del lancio per le skill con tempo di lancio (si fa in tempo a
// scappare) e il momento dell'uso per quelle istantanee. Il nome ("Earth Spike!", in inglese come il client, dalla
// Description di skill_db) si manda in giallo con ZC_NPC_CHAT 0x02C1 (come le frasi dei mostri di mob_chat_db) a ogni
// giocatore vicino che lo vuole. E' un pacchetto normale del client: va bene anche per chi non ha la DLL (niente 0x0CFE).
// Il client lo scrive sopra la testa del mostro e anche nella chat.
#pragma once

#include <cstring>
#include <string>
#include <unordered_set>

#include <common/showmsg.hpp>
#include <common/socket.hpp>
#include <common/strlib.hpp>

#include "map/battle.hpp"
#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/mob.hpp"
#include "map/pc.hpp"
#include "map/skill.hpp"

#include "projectnt_impostazioni.hpp"

namespace projectnt::mostri {

// ============================================================================================================
// SKILL CHE NON SI ANNUNCIANO MAI ("invisibili" o che farebbero ridere). Per cambiarla basta togliere o
// aggiungere un nome (quello di skill_db, colonna Name) e ricompilare il map-server.
// ============================================================================================================
inline const char* const SKILL_NASCOSTE[] = {
	"NPC_EMOTION",        // faccina
	"NPC_EMOTION_ON",     // faccina
	"NPC_TALK",           // frase del mostro (la manda gia' mob_chat_db)
	"NPC_RANDOMMOVE",     // si sposta a caso
	"NPC_PROVOCATION",    // cambia bersaglio (provoca)
	"NPC_RUN",            // scappa
	"NPC_CALLSLAVE",      // richiama gli schiavi
	"NPC_SUMMONSLAVE",    // evoca gli schiavi (si vedono arrivare)
	"NPC_SUMMONMONSTER",  // evoca mostri
	"NPC_METAMORPHOSIS",  // si trasforma in un altro mostro
	"NPC_TRANSFORMATION", // si trasforma
	"NPC_REBIRTH",        // rinasce alla morte
	"NPC_SUICIDE",        // sparisce
	"AL_TELEPORT",        // il mostro scappa con il teletrasporto (tantissimi mostri, solo rumore)
};

inline constexpr uint32 GIALLO = 0x00FFFF; // ZC_NPC_CHAT vuole il colore in BGR: questo e' RGB FFFF00

inline const std::unordered_set<uint16>& nascoste() {
	static std::unordered_set<uint16> s;
	static bool fatto = false;
	if (!fatto) {
		fatto = true;
		for (const char* n : SKILL_NASCOSTE) {
			uint16 id = skill_name2id(n);
			if (id != 0)
				s.insert(id);
			else
				ShowWarning("projectnt_mostri: skill '%s' di SKILL_NASCOSTE non esiste in skill_db.\n", n);
		}
	}
	return s;
}

// Vuole vedere le skill di questo mostro?
inline bool vuole_mostro(map_session_data& sd, const mob_data& md) {
	int32 scelta = sd.vars_ok ? impostazioni::leggi(sd, "skill_mostri", 1) : 1;
	switch (scelta) {
		case 0: return true;
		case 1: return md.get_bosstype() != BOSSTYPE_NONE;
		case 2: return md.get_bosstype() == BOSSTYPE_MVP;
		default: return false;
	}
}

inline int32 manda_sub(block_list* bl, va_list ap) {
	map_session_data* sd = static_cast<map_session_data*>(bl);
	const uint8* buf = va_arg(ap, const uint8*);
	int32 len = va_arg(ap, int32);
	const mob_data* md = va_arg(ap, const mob_data*);
	if (sd == nullptr || sd->fd <= 0 || !session_isActive(sd->fd))
		return 0;
	if (!vuole_mostro(*sd, *md))
		return 0;
	clif_send(buf, len, bl, SELF);
	return 1;
}

// unit.cpp, dopo clif_skillcasting: src comincia a usare skill_id
inline void annuncia(block_list& src, uint16 skill_id) {
	if (src.type != BL_MOB)
		return;
	if (src.prev == nullptr || nascoste().count(skill_id) != 0)
		return;
	const char* nome = skill_get_desc(skill_id);
	if (nome == nullptr || nome[0] == '\0')
		return;

	std::string testo = std::string(nome) + "!";
	uint8 buf[128];
	size_t n = testo.size() + 1;
	if (n > sizeof(buf) - 12)
		n = sizeof(buf) - 12;
	WBUFW(buf, 0) = 0x2C1; // ZC_NPC_CHAT <len>.W <id>.L <colore>.L <testo>
	WBUFW(buf, 2) = static_cast<uint16>(n + 12);
	WBUFL(buf, 4) = src.id;
	WBUFL(buf, 8) = GIALLO;
	safestrncpy(WBUFCP(buf, 12), testo.c_str(), n);
	int32 len = WBUFW(buf, 2);

	const mob_data* md = static_cast<const mob_data*>(&src);
	map_foreachinallarea(manda_sub, src.m, src.x - AREA_SIZE, src.y - AREA_SIZE, src.x + AREA_SIZE, src.y + AREA_SIZE,
		BL_PC, buf, len, md);
}

} // namespace projectnt::mostri
