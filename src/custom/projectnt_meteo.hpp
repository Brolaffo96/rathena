// Project NT: scheda "Display", gruppo "Weather & music" della finestra Project NT Settings (gruppo H di
// tools/projectnt/client/impostazioni_piano.md). Le voci le registra la DLL (tools/projectnt/dll/voci_meteo.cpp); qui
// il server le usa. Tutte voci dell'account (#PNTI_<chiave>, projectnt_impostazioni.hpp).
//
// - meteo: 0 il meteo della mappa (mapflag snow, sakura, ...), 1 nessuno, 2 neve, 3 sakura, 4 foglie, 5 nebbia,
//   6 nuvole su ogni mappa (i fuochi d'artificio, 7, tolti da Simone il 06/12/2026: valgono come la mappa). Il meteo e' un effetto (ZC_NOTIFY_EFFECT2) attaccato al proprio
//   personaggio: clif_weather_check (al caricamento della mappa e quando un GM cambia il meteo) chiede prima a
//   meteo_mio(). Per cambiarlo senza ricaricare la mappa si tolgono gli effetti del meteo con ZC_REMOVE_EFFECT (0x0b0d,
//   client dal 2018) e si manda quello nuovo. I comandi @snow, @sakura, @clouds, @clouds2, @fog, @fireworks, @leaves e
//   @clearweather sono tolti (atcommand.cpp): il meteo della mappa lo decidono solo i mapflag.
//   (Prima prova: clif_refresh, come @refresh, faceva perdere l'aspetto dello Stylist al personaggio.)
// - musica_npc: la musica mandata dagli script (playBGM, playBGMall: NPC, eventi, istanze) non arriva al giocatore.
//   In script.cpp le chiamate passano da bgm_script(). Se quando si accende la voce stava suonando una musica di uno
//   script, si rimanda la musica della mappa: la tabella mappa -> musica e' db/import/projectnt_bgm.txt, fatta da
//   tools/projectnt/bgm_mappe.py con data\mp3nametable.txt del client (il server da solo non la conosce).
//
// Jukebox futuro (non ancora fatto, vedi note_dll.md): la musica scelta dal giocatore NON passa da bgm_script() (la
// manda il server per conto del giocatore, con clif_playBGM), quindi musica_npc non la blocca; musica_mappa() serve
// anche a lui (la canzone di una mappa da sbloccare).
#pragma once

#include <fstream>
#include <string>
#include <unordered_map>

#include <common/cbasetypes.hpp>
#include <common/core.hpp>
#include <common/showmsg.hpp>
#include <common/strlib.hpp>

#include "map/clif.hpp"
#include "map/map.hpp"
#include "map/pc.hpp"

#include "projectnt_impostazioni.hpp"

namespace projectnt::meteo {

enum e_meteo : int32 {
	METEO_MAPPA = 0,
	METEO_NESSUNO = 1,
	METEO_NEVE = 2,
	METEO_SAKURA = 3,
	METEO_FOGLIE = 4,
	METEO_NEBBIA = 5,
	METEO_NUVOLE = 6,
	METEO_FUOCHI = 7, // non piu' fra le scelte
};

// Tutti gli effetti che possono far parte di un meteo (per toglierli)
inline constexpr int32 EFFETTI_METEO[] = { EF_SNOW, EF_SAKURA, EF_MAPLE, EF_CLOUD3, EF_CLOUD4, EF_CLOUD5,
                                           EF_POKJUK, EF_THROWITEM2, EF_POKJUK_SOUND };

// Cosa sta vedendo il giocatore (per account, solo giocatori online)
struct s_stato {
	int32 meteo = -1;        // meteo mandato da quando ha caricato la mappa: -1 niente, altrimenti e_meteo
	bool bgm_script = false; // sta suonando una musica mandata da uno script (dall'ultimo caricamento della mappa)
};

inline std::unordered_map<uint32, s_stato>& stati() {
	static std::unordered_map<uint32, s_stato> s;
	return s;
}

inline int32 scelta(map_session_data& sd) {
	if (!sd.vars_ok)
		return METEO_MAPPA;
	int32 m = impostazioni::leggi(sd, "meteo", METEO_MAPPA);
	return (m >= METEO_MAPPA && m <= METEO_NUVOLE) ? m : METEO_MAPPA;
}

inline void effetto(map_session_data& sd, int32 ef) {
	clif_specialeffect_single(&sd, ef, sd.fd);
}

// La mappa ha un meteo suo?
inline bool mappa_ha_meteo(int16 m) {
	return map_getmapflag(m, MF_SNOW) || map_getmapflag(m, MF_CLOUDS) || map_getmapflag(m, MF_FOG)
		|| map_getmapflag(m, MF_FIREWORKS) || map_getmapflag(m, MF_SAKURA) || map_getmapflag(m, MF_LEAVES)
		|| map_getmapflag(m, MF_CLOUDS2);
}

// Il meteo della mappa, come clif_weather_check
inline void manda_mappa(map_session_data& sd) {
	int16 m = sd.m;
	if (map_getmapflag(m, MF_SNOW))
		effetto(sd, EF_SNOW);
	if (map_getmapflag(m, MF_CLOUDS))
		effetto(sd, EF_CLOUD3);
	if (map_getmapflag(m, MF_CLOUDS2))
		effetto(sd, EF_CLOUD5);
	if (map_getmapflag(m, MF_FOG))
		effetto(sd, EF_CLOUD4);
	if (map_getmapflag(m, MF_FIREWORKS)) {
		effetto(sd, EF_POKJUK);
		effetto(sd, EF_THROWITEM2);
		effetto(sd, EF_POKJUK_SOUND);
	}
	if (map_getmapflag(m, MF_SAKURA))
		effetto(sd, EF_SAKURA);
	if (map_getmapflag(m, MF_LEAVES))
		effetto(sd, EF_MAPLE);
}

// Manda al solo giocatore un meteo (METEO_MAPPA = quello della mappa)
inline void manda(map_session_data& sd, int32 meteo) {
	switch (meteo) {
		case METEO_MAPPA:  manda_mappa(sd); break;
		case METEO_NEVE:   effetto(sd, EF_SNOW); break;
		case METEO_SAKURA: effetto(sd, EF_SAKURA); break;
		case METEO_FOGLIE: effetto(sd, EF_MAPLE); break;
		case METEO_NEBBIA: effetto(sd, EF_CLOUD4); break;
		case METEO_NUVOLE: effetto(sd, EF_CLOUD3); break;
		case METEO_FUOCHI:
			effetto(sd, EF_POKJUK);
			effetto(sd, EF_THROWITEM2);
			effetto(sd, EF_POKJUK_SOUND);
			break;
		default: break;
	}
	stati()[sd.status.account_id].meteo = meteo;
}

// Toglie al solo giocatore tutti gli effetti del meteo (ZC_REMOVE_EFFECT)
inline void togli(map_session_data& sd) {
	for (int32 ef : EFFETTI_METEO)
		clif_specialeffect_remove(&sd, ef, SELF, &sd);
	stati()[sd.status.account_id].meteo = -1;
}

// clif_weather_check: sempre true, il meteo lo manda questo modulo (quello della mappa o quello scelto).
// Chiamata al caricamento della mappa (niente da togliere), a ogni cambio della voce e se cambia il meteo della mappa
// (setmapflag degli script + clif_weather).
inline bool meteo_mio(map_session_data& sd) {
	int32 m = scelta(sd);
	s_stato& s = stati()[sd.status.account_id];
	if (m != METEO_MAPPA && s.meteo == m)
		return true; // il GM ha cambiato il meteo della mappa, ma questo giocatore ne ha scelto un altro
	if (s.meteo != -1)
		togli(sd);
	if (m != METEO_NESSUNO)
		manda(sd, m);
	return true;
}

// --- Musica ----------------------------------------------------------------------------------------------------------

// Musica di una mappa (nome in BGM\ senza .mp3), "" se non e' nella tabella
inline const std::string& musica_mappa(const char* mappa) {
	static std::unordered_map<std::string, std::string> tabella;
	static bool letta = false;
	static const std::string vuota;
	if (!letta) {
		letta = true;
		std::string file = std::string(db_path) + "/import/projectnt_bgm.txt";
		std::ifstream in(file);
		std::string riga;
		while (std::getline(in, riga)) {
			if (!riga.empty() && riga.back() == '\r')
				riga.pop_back();
			size_t tab = riga.find('\t');
			if (riga.rfind("//", 0) == 0 || tab == std::string::npos)
				continue;
			tabella[riga.substr(0, tab)] = riga.substr(tab + 1);
		}
		if (tabella.empty())
			ShowWarning("Project NT: %s mancante o vuoto (tools/projectnt/bgm_mappe.py): niente musica della mappa per 'Ignore music from NPCs'.\n", file.c_str());
	}
	auto it = tabella.find(mappa);
	return it != tabella.end() ? it->second : vuota;
}

// Una musica mandata da uno script (playBGM, playBGMall): solo a chi non la ignora
inline void bgm_script(map_session_data& sd, const char* nome) {
	if (sd.vars_ok && impostazioni::leggi(sd, "musica_npc", 0) != 0)
		return;
	stati()[sd.status.account_id].bgm_script = true;
	clif_playBGM(sd, nome);
}

// --- Cambi delle voci ------------------------------------------------------------------------------------------------

inline bool in_mappa(map_session_data& sd) {
	return sd.state.active != 0 && sd.prev != nullptr;
}

inline void al_cambio_meteo(map_session_data& sd, const char*) {
	if (in_mappa(sd)) // altrimenti ci pensera' il caricamento della mappa
		meteo_mio(sd);
}

inline void al_cambio_musica(map_session_data& sd, const char*) {
	if (!in_mappa(sd) || impostazioni::leggi(sd, "musica_npc", 0) == 0)
		return;
	s_stato& s = stati()[sd.status.account_id];
	if (!s.bgm_script)
		return;
	const std::string& m = musica_mappa(map_getmapdata(sd.m)->name);
	if (!m.empty()) {
		clif_playBGM(sd, m.c_str());
		s.bgm_script = false;
	}
}

// Registrazione una volta sola all'avvio del map-server (variabile inline: una sola in tutto il programma)
inline const bool registrato = [] {
	impostazioni::al_cambio("meteo", al_cambio_meteo);
	impostazioni::al_cambio("musica_npc", al_cambio_musica);
	return true;
}();

// clif_parse_LoadEndAck: la mappa e' stata (ri)caricata, il client ha tolto meteo e musica degli script
inline void mappa_caricata(map_session_data& sd) {
	(void)registrato; // usata qui: il compilatore non puo' saltarne l'inizializzazione
	stati()[sd.status.account_id] = s_stato();
}

} // namespace projectnt::meteo
