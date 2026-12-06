// Project NT: voci della scheda "Effects" (sezione Display) di Project NT Settings (gruppo I,
// tools/projectnt/client/impostazioni_piano.md): animazioni dei buff e notte.
//
// Tutto il lavoro lo fa il server (src/custom/projectnt_buff.hpp): non manda a chi guarda il pacchetto "skill usata"
// dei buff scelti (l'animazione) e, con la notte spenta, lo stato della notte. Qui ci sono solo le voci, tutte
// sull'account (#PNTI_<chiave>). Chiavi e predefiniti UGUALI a BUFF, SU_ME, SU_ALTRI, NOTTE di projectnt_buff.hpp.
#include "projectnt.hpp"

void voci_buff_avvio()
{
	PntVoce v;
	v.scheda = "Effects";
	v.gruppo = "Buff animations";
	v.dove = PntSalva::Account;
	v.predefinito = 1;
	v.chiave = "buff_su_me";
	v.titolo = "On my character";
	v.aiuto = "Hide the animations of the buffs ticked below. The buff still works and its icon stays.";
	pnt_voce(v);
	v.aiuto = nullptr;
	v.chiave = "buff_su_altri";
	v.titolo = "On others";
	pnt_voce(v);

	// Una casella per buff, a due per riga (scelta del gruppo I: le liste con "Add" servono per centinaia di voci,
	// qui sono una ventina e si vedono tutte insieme).
	struct Buff {
		const char* chiave;
		const char* titolo;
	};
	auto caselle = [](const char* gruppo, const Buff* b, int n) {
		PntVoce c;
		c.scheda = "Effects";
		c.gruppo = gruppo;
		c.dove = PntSalva::Account;
		for (int i = 0; i < n; i++) {
			c.chiave = b[i].chiave;
			c.titolo = b[i].titolo;
			c.accanto = (i % 2) == 1;
			pnt_voce(c);
		}
	};
	const Buff ACOLYTE[] = {
		{ "buff_agi", "Increase AGI" },
		{ "buff_bless", "Blessing" },
		{ "buff_angelus", "Angelus" },
		{ "buff_kyrie", "Kyrie Eleison" },
		{ "buff_magnif", "Magnificat" },
		{ "buff_gloria", "Gloria" },
		{ "buff_impositio", "Impositio Manus" },
		{ "buff_suffragium", "Suffragium" },
		{ "buff_aspersio", "Aspersio" },
		{ "buff_assumptio", "Assumptio" },
	};
	caselle("Acolyte buffs", ACOLYTE, static_cast<int>(sizeof(ACOLYTE) / sizeof(ACOLYTE[0])));
	const Buff ALTRI[] = {
		{ "buff_windwalk", "Wind Walk" },
		{ "buff_sight", "True Sight" },
		{ "buff_conc", "Improve Concentration" },
		{ "buff_quicken", "Quickens" },
		{ "buff_lord", "Lord Knight buffs" },
		{ "buff_fabbro", "Blacksmith buffs" },
		{ "buff_endow", "Sage endows" },
		{ "buff_spiriti", "Soul Linker spirits" },
		{ "buff_energycoat", "Energy Coat" },
		{ "buff_fury", "Fury" },
	};
	// Cosa nasconde ogni voce (titoli corti per stare a due per riga). Quickens: Two-Hand, Spear, One-Hand. Lord Knight: Aura Blade, Concentration, Parrying. Blacksmith: Adrenaline Rush
	// (anche Full), Weapon Perfection, Power-Thrust (anche Maximum), Maximize Power. Soul Linker: spiriti + Kaizel,
	// Kaahi, Kaupe, Kaite.
	caselle("Other buffs", ALTRI, static_cast<int>(sizeof(ALTRI) / sizeof(ALTRI[0])));

	v = PntVoce();
	v.scheda = "Effects";
	v.gruppo = "Day and night";
	v.dove = PntSalva::Account;
	v.chiave = "notte_spenta";
	v.titolo = "Hide the night";
	v.aiuto = "The screen never gets dark at night. Only for you.";
	pnt_voce(v);
}
