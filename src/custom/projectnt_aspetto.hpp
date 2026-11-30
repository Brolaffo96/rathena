// Project NT: aspetto della classe (NPC Stylist, npc/custom/projectnt/stylist.txt).
//
// Un personaggio di seconda classe (normale, trascendente o baby) puo' apparire come la terza o la quarta classe
// della sua linea: Knight e Lord Knight come Rune Knight o Dragon Knight, mai come Royal Guard. Cambia solo lo
// sprite del corpo: statistiche, skill ed equipaggiamento restano quelli della classe vera.
// - variabile del personaggio PNT_ASPETTO = id della classe da mostrare (0 = classe vera);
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
		return static_cast<int32>(pc_readglobalreg(sd, add_str("PNT_ASPETTO")));
	}

	// Classe da disegnare: class_ e' quella che status_set_viewdata sta per usare (gia' adattata al Peco)
	inline int32 aspetto_classe(map_session_data* sd, int32 class_) {
		int32 aspetto = aspetto_salvato(sd);
		if (aspetto == 0)
			return class_;
		// vestiti speciali (matrimonio, Natale, estate, hanbok, Oktoberfest): resta il vestito
		if (sd->sc.option & (OPTION_WEDDING | OPTION_XMAS | OPTION_SUMMER | OPTION_SUMMER2 | OPTION_HANBOK | OPTION_OKTOBERFEST))
			return class_;
		bool permesso = false;
		for (int32 a : aspetti_permessi(sd))
			if (a == aspetto)
				permesso = true;
		if (!permesso)
			return class_;
		if (sd->sc.option & OPTION_RIDING) {  // sul Peco: la versione a cavallo della terza o quarta classe
			switch (aspetto) {
				case JOB_RUNE_KNIGHT: return JOB_RUNE_KNIGHT2;
				case JOB_DRAGON_KNIGHT: return JOB_DRAGON_KNIGHT2;
				case JOB_ROYAL_GUARD: return JOB_ROYAL_GUARD2;
				case JOB_IMPERIAL_GUARD: return JOB_IMPERIAL_GUARD2;
			}
		}
		return aspetto;
	}

	// Ricalcola lo sprite e lo manda a chi vede il personaggio
	inline void aggiorna_aspetto(map_session_data* sd) {
		status_set_viewdata(sd, sd->status.class_);
		clif_changelook(sd, LOOK_BASE, sd->vd.look[LOOK_BASE]);
		clif_changelook(sd, LOOK_WEAPON, 0);
		clif_changelook(sd, LOOK_HAIR, sd->vd.look[LOOK_HAIR]);
		clif_changelook(sd, LOOK_HAIR_COLOR, sd->vd.look[LOOK_HAIR_COLOR]);
		clif_changelook(sd, LOOK_CLOTHES_COLOR, sd->vd.look[LOOK_CLOTHES_COLOR]);
	}
}
