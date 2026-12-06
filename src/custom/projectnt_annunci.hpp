// Project NT: annunci che ogni giocatore puo' nascondere (finestra "Project NT Settings", scheda Announcements;
// voci della DLL in tools/projectnt/dll/voci_annunci.cpp, gruppo A di tools/projectnt/client/impostazioni_piano.md).
//
// Le voci sono impostazioni dell'account (#PNTI_<chiave>, src/custom/projectnt_impostazioni.hpp): 0 = annuncio
// visibile (predefinito), 1 = nascosto. Anche gli script possono leggerle: if (#PNTI_ann_eventi) ...
//
// Come funziona: chi manda un annuncio di una categoria apre una `Categoria` (vale fino alla fine del blocco);
// clif_send (ALL_CLIENT, ALL_SAMEMAP, SELF e AREA) chiede salta() per ogni giocatore e non lo manda a chi l'ha nascosto.
// Senza categoria aperta salta() esce subito: gli altri pacchetti non pagano niente.
// Agganci in rAthena (cerca "projectnt::annunci"):
// - drop rari: mob.cpp (drop e MVP, rare_drop_announce), pc.cpp (furto), clif_broadcast_obtain_special_item
//   (oggetti con "broadcast" da mostri, scatole e NPC);
// - raffinamenti: clif_broadcast_refine_result;
// - eventi e battleground: announce / mapannounce / areaannounce degli script, secondo il file dell'NPC (categoria_npc);
// - missioni fuori dalla lista sullo schermo: quest.cpp (quest_add), vedi missione_nascosta;
// - achievement: achievement.cpp (achievement completato), vedi achievement_nascosto.
// Limite: intif_broadcast manda l'annuncio anche agli altri map-server senza categoria (noi ne abbiamo uno solo).
#pragma once

#include <cstring>

#include "map/clif.hpp"
#include "map/npc.hpp"
#include "map/pc.hpp"
#include "map/quest.hpp"

#include "projectnt_impostazioni.hpp"

namespace projectnt::annunci {

enum class Tipo { Nessuno, Drop, Raffinamenti, Eventi, Battleground };

// Chiavi delle voci (uguali a quelle di voci_annunci.cpp nella DLL)
inline constexpr const char* CHIAVE_DROP = "ann_drop";
inline constexpr const char* CHIAVE_RAFFINAMENTI = "ann_raffina";
inline constexpr const char* CHIAVE_EVENTI = "ann_eventi";
inline constexpr const char* CHIAVE_BATTLEGROUND = "ann_bg";
inline constexpr const char* CHIAVE_MISSIONI = "ann_missioni";
inline constexpr const char* CHIAVE_ACHIEVEMENT = "ann_achievement";

// Quest delle missioni giornaliere e settimanali (tools/projectnt/missioni.py: prova 95000, giornaliere 95001 + n,
// settimanali 96001 + n). Se il generatore cambia gli id, cambiali anche qui.
inline constexpr int32 MISSIONI_DA = 95000;
inline constexpr int32 MISSIONI_A = 96999;

inline const char* chiave(Tipo t) {
	switch (t) {
		case Tipo::Drop: return CHIAVE_DROP;
		case Tipo::Raffinamenti: return CHIAVE_RAFFINAMENTI;
		case Tipo::Eventi: return CHIAVE_EVENTI;
		case Tipo::Battleground: return CHIAVE_BATTLEGROUND;
		default: return nullptr;
	}
}

inline Tipo& corrente() {
	static Tipo t = Tipo::Nessuno;
	return t;
}

// Categoria dell'annuncio che sta per partire, fino alla fine del blocco
struct Categoria {
	Tipo prima;
	explicit Categoria(Tipo t) : prima(corrente()) { corrente() = t; }
	~Categoria() { corrente() = prima; }
	Categoria(const Categoria&) = delete;
	Categoria& operator=(const Categoria&) = delete;
};

// Un giocatore ha nascosto questa voce? (false finche' le variabili dell'account non sono caricate)
inline bool nascosto(const map_session_data& sd, const char* k) {
	map_session_data& s = const_cast<map_session_data&>(sd);
	return s.vars_ok && impostazioni::leggi(s, k, 0) != 0;
}

// clif_send: true = non mandare l'annuncio in corso a questo giocatore
inline bool salta(const map_session_data* sd) {
	Tipo t = corrente();
	if (t == Tipo::Nessuno || sd == nullptr)
		return false;
	// Chi sta giocando un battleground vede sempre gli annunci della sua partita
	if (t == Tipo::Battleground && sd->bg_id != 0)
		return false;
	return nascosto(*sd, chiave(t));
}

// announce degli script: categoria secondo il file dell'NPC che lo manda (aggiungi qui le cartelle nuove)
inline Tipo categoria_npc(int32 npc_id) {
	npc_data* nd = map_id2nd(npc_id);
	if (nd == nullptr || nd->path == nullptr)
		return Tipo::Nessuno;
	static const struct { const char* cartella; Tipo tipo; } CARTELLE[] = {
		{ "npc/battleground/", Tipo::Battleground },
		{ "npc/custom/battleground/", Tipo::Battleground },
		{ "npc/events/", Tipo::Eventi },
		{ "npc/custom/events/", Tipo::Eventi },
		{ "npc/custom/projectnt/eventi/", Tipo::Eventi },
	};
	for (const auto& c : CARTELLE)
		if (strstr(nd->path, c.cartella) != nullptr)
			return c.tipo;
	return Tipo::Nessuno;
}

// Missioni (quest.cpp, quest_add): con la voce accesa le missioni nuove nascono "inattive". Il client mostra sullo
// schermo solo le quest attive, il server conta le uccisioni anche di quelle inattive e il registro (Alt+U) si aggiorna.
inline bool missione_nascosta(const map_session_data& sd, int32 quest_id) {
	return quest_id >= MISSIONI_DA && quest_id <= MISSIONI_A && nascosto(sd, CHIAVE_MISSIONI);
}

// Quando la voce cambia, le missioni gia' prese passano da attive a inattive (o il contrario)
inline void aggiorna_missioni(map_session_data& sd, const char*) {
	e_quest_state stato = nascosto(sd, CHIAVE_MISSIONI) ? Q_INACTIVE : Q_ACTIVE;
	for (int32 i = 0; i < sd.avail_quests; i++) {
		int32 id = sd.quest_log[i].quest_id;
		if (id >= MISSIONI_DA && id <= MISSIONI_A && sd.quest_log[i].state != stato)
			quest_update_status(&sd, id, stato);
	}
}

// Al login (quest.cpp, quest_pc_login, prima della lista mandata al client; le variabili dell'account sono gia'
// caricate: il registro delle quest si chiede in pc_reg_received): le missioni prese prima di cambiare la voce, o con
// un server senza questa opzione, prendono lo stato giusto
inline void missioni_al_login(map_session_data& sd) {
	e_quest_state stato = nascosto(sd, CHIAVE_MISSIONI) ? Q_INACTIVE : Q_ACTIVE;
	for (int32 i = 0; i < sd.avail_quests; i++) {
		quest& q = sd.quest_log[i];
		if (q.quest_id >= MISSIONI_DA && q.quest_id <= MISSIONI_A && q.state != stato) {
			q.state = stato;
			sd.save_quest = true;
		}
	}
}

inline const bool registrato = (impostazioni::al_cambio(CHIAVE_MISSIONI, aggiorna_missioni), true);

// achievement.cpp: achievement appena completato da chi ha nascosto la voce -> si rimanda la lista intera
// (aggiorna la finestra degli achievement senza la finestrella e il suono dell'achievement completato)
inline bool achievement_nascosto(const map_session_data& sd) {
	return nascosto(sd, CHIAVE_ACHIEVEMENT);
}

} // namespace projectnt::annunci
