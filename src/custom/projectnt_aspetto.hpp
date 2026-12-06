// Project NT: aspetto della classe (NPC Stylist, npc/custom/projectnt/stylist.txt).
//
// Un personaggio di seconda classe (normale, trascendente o baby) puo' apparire come la terza o la quarta classe
// della sua linea: Knight e Lord Knight come Rune Knight o Dragon Knight, mai come Royal Guard. Cambia solo lo
// sprite del corpo: statistiche, skill ed equipaggiamento restano quelli della classe vera.
// - variabile del personaggio PNT_LOOK = id della classe da mostrare (0 = classe vera);
// - status_set_viewdata (status.cpp) usa aspetto_classe() al posto della classe vera;
// - comandi di script: pnt_aspetti(<array>) elenca gli aspetti permessi, pnt_aspetto(<id>) lo imposta
//   (0 = togli) e aggiorna lo sprite; l'NPC lo richiama anche al login (OnPCLoginEvent), perche' le variabili
//   arrivano dal char-server dopo il primo calcolo dello sprite.
// Il codice nei file originali e' segnato con "Project NT: aspetto".
#pragma once

#include <vector>

#include "common/mmo.hpp"
#include "map/clif.hpp"
#include "map/pc.hpp"
#include "map/status.hpp"

namespace projectnt {
	struct s_linea_aspetto {
		std::vector<int32> classi;   // classi vere della linea
		std::vector<int32> aspetti;  // aspetti permessi (terza e quarta classe)
	};

	inline const std::vector<s_linea_aspetto>& linee_aspetto() {
		static const std::vector<s_linea_aspetto> linee = {
			{ { JOB_KNIGHT, JOB_KNIGHT2, JOB_LORD_KNIGHT, JOB_LORD_KNIGHT2, JOB_BABY_KNIGHT, JOB_BABY_KNIGHT2 }, { JOB_RUNE_KNIGHT, JOB_DRAGON_KNIGHT } },
			{ { JOB_CRUSADER, JOB_CRUSADER2, JOB_PALADIN, JOB_PALADIN2, JOB_BABY_CRUSADER, JOB_BABY_CRUSADER2 }, { JOB_ROYAL_GUARD, JOB_IMPERIAL_GUARD } },
			{ { JOB_WIZARD, JOB_HIGH_WIZARD, JOB_BABY_WIZARD }, { JOB_WARLOCK, JOB_ARCH_MAGE } },
			{ { JOB_SAGE, JOB_PROFESSOR, JOB_BABY_SAGE }, { JOB_SORCERER, JOB_ELEMENTAL_MASTER } },
			{ { JOB_PRIEST, JOB_HIGH_PRIEST, JOB_BABY_PRIEST }, { JOB_ARCH_BISHOP, JOB_CARDINAL } },
			{ { JOB_MONK, JOB_CHAMPION, JOB_BABY_MONK }, { JOB_SURA, JOB_INQUISITOR } },
			{ { JOB_HUNTER, JOB_SNIPER, JOB_BABY_HUNTER }, { JOB_RANGER, JOB_WINDHAWK } },
			{ { JOB_BARD, JOB_CLOWN, JOB_BABY_BARD }, { JOB_MINSTREL, JOB_TROUBADOUR } },
			{ { JOB_DANCER, JOB_GYPSY, JOB_BABY_DANCER }, { JOB_WANDERER, JOB_TROUVERE } },
			{ { JOB_BLACKSMITH, JOB_WHITESMITH, JOB_BABY_BLACKSMITH }, { JOB_MECHANIC, JOB_MEISTER } },
			{ { JOB_ALCHEMIST, JOB_CREATOR, JOB_BABY_ALCHEMIST }, { JOB_GENETIC, JOB_BIOLO } },
			{ { JOB_ASSASSIN, JOB_ASSASSIN_CROSS, JOB_BABY_ASSASSIN }, { JOB_GUILLOTINE_CROSS, JOB_SHADOW_CROSS } },
			{ { JOB_ROGUE, JOB_STALKER, JOB_BABY_ROGUE }, { JOB_SHADOW_CHASER, JOB_ABYSS_CHASER } },
			{ { JOB_STAR_GLADIATOR, JOB_STAR_GLADIATOR2, JOB_BABY_STAR_GLADIATOR, JOB_BABY_STAR_GLADIATOR2 }, { JOB_STAR_EMPEROR, JOB_SKY_EMPEROR } },
			{ { JOB_SOUL_LINKER, JOB_BABY_SOUL_LINKER }, { JOB_SOUL_REAPER, JOB_SOUL_ASCETIC } },
			{ { JOB_NINJA, JOB_BABY_NINJA }, { JOB_KAGEROU, JOB_OBORO, JOB_SHINKIRO, JOB_SHIRANUI } },
			{ { JOB_GUNSLINGER, JOB_BABY_GUNSLINGER }, { JOB_REBELLION, JOB_NIGHT_WATCH } },
			{ { JOB_SUPER_NOVICE, JOB_SUPER_BABY }, { JOB_SUPER_NOVICE_E, JOB_HYPER_NOVICE } },
		};
		return linee;
	}

	// Aspetti permessi alla classe vera del personaggio (Kagerou/Shinkiro solo maschi, Oboro/Shiranui solo femmine)
	inline std::vector<int32> aspetti_permessi(const map_session_data* sd) {
		std::vector<int32> out;
		for (const s_linea_aspetto& l : linee_aspetto()) {
			for (int32 c : l.classi) {
				if (c != sd->status.class_)
					continue;
				for (int32 a : l.aspetti) {
					if ((a == JOB_KAGEROU || a == JOB_SHINKIRO) && sd->status.sex != SEX_MALE)
						continue;
					if ((a == JOB_OBORO || a == JOB_SHIRANUI) && sd->status.sex != SEX_FEMALE)
						continue;
					out.push_back(a);
				}
				return out;
			}
		}
		return out;
	}

	inline int32 aspetto_salvato(map_session_data* sd) {
		return static_cast<int32>(pc_readglobalreg(sd, add_str("PNT_LOOK")));
	}

	// Peco nascosto (foglio delle skill, 30/11/2026): variabile PNT_NOPECO = 1. Si vede la classe a piedi,
	// ma il personaggio resta sul Peco (velocita', peso, skill e malus della cavalcatura).
	inline bool peco_nascosto(map_session_data* sd) {
		return (sd->sc.option & OPTION_RIDING) && pc_readglobalreg(sd, add_str("PNT_NOPECO")) != 0;
	}

	inline int32 classe_a_piedi(int32 c) {
		switch (c) {
			case JOB_KNIGHT2: return JOB_KNIGHT;
			case JOB_CRUSADER2: return JOB_CRUSADER;
			case JOB_LORD_KNIGHT2: return JOB_LORD_KNIGHT;
			case JOB_PALADIN2: return JOB_PALADIN;
			case JOB_BABY_KNIGHT2: return JOB_BABY_KNIGHT;
			case JOB_BABY_CRUSADER2: return JOB_BABY_CRUSADER;
		}
		return c;
	}

	// Classe da disegnare: class_ e' quella che status_set_viewdata sta per usare (gia' adattata al Peco)
	inline int32 aspetto_classe(map_session_data* sd, int32 class_) {
		int32 aspetto = aspetto_salvato(sd);
		bool nascosto = peco_nascosto(sd);
		if (aspetto == 0)
			return nascosto ? classe_a_piedi(class_) : class_;
		// vestiti speciali (matrimonio, Natale, estate, hanbok, Oktoberfest): resta il vestito
		if (sd->sc.option & (OPTION_WEDDING | OPTION_XMAS | OPTION_SUMMER | OPTION_SUMMER2 | OPTION_HANBOK | OPTION_OKTOBERFEST))
			return class_;  // (i vestiti speciali non hanno il Peco)
		bool permesso = false;
		for (int32 a : aspetti_permessi(sd))
			if (a == aspetto)
				permesso = true;
		if (!permesso)
			return nascosto ? classe_a_piedi(class_) : class_;
		if ((sd->sc.option & OPTION_RIDING) && !nascosto) {  // sul Peco: la versione a cavallo della terza o quarta classe
			switch (aspetto) {
				case JOB_RUNE_KNIGHT: return JOB_RUNE_KNIGHT2;
				case JOB_DRAGON_KNIGHT: return JOB_DRAGON_KNIGHT2;
				case JOB_ROYAL_GUARD: return JOB_ROYAL_GUARD2;
				case JOB_IMPERIAL_GUARD: return JOB_IMPERIAL_GUARD2;
			}
		}
		return aspetto;
	}

	// Classe vera come la disegnerebbe rAthena (sul Peco la versione a cavallo), senza l'aspetto
	// Con il Peco nascosto la classe vera e' quella a piedi: il proprio client deve ricevere una coppia coerente
	// (classe a piedi + opzioni senza OPTION_RIDING), altrimenti la finestra delle skill non trova l'albero.
	inline int32 classe_vera_vista(const map_session_data* sd) {
		int32 c = sd->status.class_;
		if ((sd->sc.option & OPTION_RIDING) && !peco_nascosto(const_cast<map_session_data*>(sd))) {
			switch (c) {
				case JOB_KNIGHT: return JOB_KNIGHT2;
				case JOB_CRUSADER: return JOB_CRUSADER2;
				case JOB_LORD_KNIGHT: return JOB_LORD_KNIGHT2;
				case JOB_PALADIN: return JOB_PALADIN2;
				case JOB_BABY_KNIGHT: return JOB_BABY_KNIGHT2;
				case JOB_BABY_CRUSADER: return JOB_BABY_CRUSADER2;
			}
		}
		return c;
	}

	// Opzioni mandate ai client (clif.cpp, "Peco nascosto"):
	// - Peco nascosto: si toglie OPTION_RIDING (il client disegna il Peco anche da li');
	// - aspetto Rune Knight / Dragon Knight sul Peco: il client disegna il drago solo con un bit OPTION_DRAGON
	//   (il grifone della Royal Guard invece usa OPTION_RIDING, per questo funzionava gia'): si AGGIUNGE il drago
	//   verde. OPTION_RIDING resta: senza, il proprio client (classe vera = Knight a cavallo) perde le skill.
	inline int32 opzione_vista(const block_list* bl, int32 option) {
		if (bl == nullptr || bl->type != BL_PC || !(option & OPTION_RIDING))
			return option;
		map_session_data* sd = const_cast<map_session_data*>(reinterpret_cast<const map_session_data*>(bl));
		if (peco_nascosto(sd))
			return option & ~OPTION_RIDING;
		int32 vista = aspetto_classe(sd, classe_vera_vista(sd));
		if (vista == JOB_RUNE_KNIGHT2 || vista == JOB_DRAGON_KNIGHT2)
			return option | OPTION_DRAGON1;
		return option;
	}

	// Il proprio client usa la classe ricevuta con LOOK_BASE anche per le schede delle skill. Con val2 = MARCA_ASPETTO
	// il client patchato (tools/projectnt/client/patch_aspetto.py) cambia solo lo sprite: al proprio client si manda
	// prima la classe vera (senza segno), poi l'aspetto con il segno; agli altri solo l'aspetto.
	inline constexpr int32 MARCA_ASPETTO = 0x00504E54;  // "TNP"

	// true se val (LOOK_BASE che si sta per mandare) e' un aspetto diverso dalla classe vera
	inline bool e_aspetto(map_session_data* sd, int32 val) {
		int32 vera = classe_vera_vista(sd);
		return val != vera && aspetto_classe(sd, vera) == val;
	}

	// clif_changelook, LOOK_BASE con l'aspetto attivo
	// Al proprio client la classe vera va sempre mandata a piedi (sd->status.class_): rAthena normale non gli
	// manda mai la classe a cavallo (JOB_KNIGHT2 ecc.: il Peco lo disegna dalle opzioni), e con quella il client
	// cerca l'albero delle skill di una "classe" che non ne ha (livelli "10/0", poi schede vuote).
	inline void manda_aspetto(map_session_data* sd, int32 val, send_target target) {
		clif_sprite_change(sd, sd->id, LOOK_BASE, sd->status.class_, 0, SELF);
		clif_sprite_change(sd, sd->id, LOOK_BASE, val, MARCA_ASPETTO, SELF);
		if (target != SELF)
			clif_sprite_change(sd, sd->id, LOOK_BASE, val, MARCA_ASPETTO, AREA_WOS);
	}

	// clif_changelook, LOOK_BASE senza aspetto ma con la classe a cavallo (cambio di aspetto o di Peco nascosto
	// mentre si cavalca): gli altri ricevono la classe a cavallo, il proprio client quella a piedi.
	inline bool manda_classe_a_cavallo(map_session_data* sd, int32 val, send_target target) {
		if (val == sd->status.class_ || classe_a_piedi(val) != sd->status.class_)
			return false;
		clif_sprite_change(sd, sd->id, LOOK_BASE, sd->status.class_, 0, SELF);
		if (target != SELF)
			clif_sprite_change(sd, sd->id, LOOK_BASE, val, 0, AREA_WOS);
		return true;
	}

	// Dopo un cambio mappa il client ridisegna il personaggio con la classe vera: si rimanda l'aspetto
	inline void aspetto_dopo_mappa(map_session_data* sd) {
		if (e_aspetto(sd, sd->vd.look[LOOK_BASE]))
			clif_sprite_change(sd, sd->id, LOOK_BASE, sd->vd.look[LOOK_BASE], MARCA_ASPETTO, SELF);
	}

	// clif_refresh (@refresh): il client ricarica la mappa ma il personaggio resta in mappa, quindi clif_parse_LoadEndAck
	// non rimanda l'aspetto. Sul Peco il client ridisegna il personaggio dalla classe vera e dalle opzioni (cavalcatura):
	// prima le opzioni (Peco, drago), poi classe vera e aspetto con il segno, come manda_aspetto (Simone, 06/12/2026).
	inline void aspetto_dopo_refresh(map_session_data* sd) {
		int32 val = sd->vd.look[LOOK_BASE];
		if (!e_aspetto(sd, val))
			return;
		if (sd->sc.option & OPTION_RIDING)
			clif_changeoption(sd);
		manda_aspetto(sd, val, SELF);
	}

	// Ricalcola lo sprite e lo manda a chi vede il personaggio
	inline void aggiorna_aspetto(map_session_data* sd) {
		status_set_viewdata(sd, sd->status.class_);
		clif_changelook(sd, LOOK_BASE, sd->vd.look[LOOK_BASE]);
		clif_changelook(sd, LOOK_WEAPON, 0);
		clif_changelook(sd, LOOK_HAIR, sd->vd.look[LOOK_HAIR]);
		clif_changelook(sd, LOOK_HAIR_COLOR, sd->vd.look[LOOK_HAIR_COLOR]);
		clif_changelook(sd, LOOK_CLOTHES_COLOR, sd->vd.look[LOOK_CLOTHES_COLOR]);
		clif_changeoption(sd);  // Peco nascosto o visibile (opzione_vista)
	}
}
