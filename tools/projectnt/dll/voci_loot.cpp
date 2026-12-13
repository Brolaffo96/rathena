// Project NT: voci della scheda "Loot" di Project NT Settings (gruppo E, tools/projectnt/client/impostazioni_piano.md).
//
// Prendono il posto di @autoloot, @alootid e @autoloottype di rAthena (che restano, ma cambiano queste stesse voci).
// Tutto il lavoro lo fa il server (src/custom/projectnt_loot.hpp, chiamato da mob_item_drop in mob.cpp): qui ci sono solo
// le voci. Tutte le chiavi cominciano con "pg_": per la DLL sono voci Account (sul server), ma il server le salva sul
// PERSONAGGIO (variabili PNTI_<chiave> e liste di pnt_impostazioni_liste del personaggio). Le chiavi e i predefiniti
// devono essere UGUALI a quelli di projectnt_loot.hpp. Quando un comando cambia qualcosa, il server rimanda i valori.
//
// Ordine delle regole (server): Never loot, Always loot, tipi, soglia della probabilita'.
#include "projectnt.hpp"

void voci_loot_mostri_avvio(); // loot_mostri.cpp: gruppo Monster drops (fra i tipi e le liste)

void voci_loot_avvio()
{
	PntVoce v;
	v.scheda = "Auto Loot";
	v.dove = PntSalva::Account; // sul server, del personaggio (chiavi "pg_")

	v.gruppo = "Auto loot";
	v.chiave = "pg_loot";
	v.titolo = "Auto loot";
	v.aiuto = "Monster drops go straight into your inventory. Same as @autoloot.";
	pnt_voce(v);

	v.genitore = "pg_loot";
	v.chiave = "pg_loot_soglia";
	v.titolo = "Drop chance up to";
	v.aiuto = "Only items with this drop chance or lower. 100% = everything.";
	v.tipo = PntVoceTipo::Cursore;
	v.minimo = 1;      // 0.01%
	v.massimo = 10000; // 100%
	v.predefinito = 10000;
	v.decimali = 2;    // il valore e' in centesimi di punto percentuale, come @autoloot
	v.unita = "%";
	v.tacche = { 1, 2, 3, 5, 10, 15, 20, 30, 50, 75, 100, 150, 200, 300, 500, 750, 1000, 1500, 2000, 3000, 5000, 7500, 10000 };
	pnt_voce(v);

	// Tipi: sempre raccolti, anche con Auto loot spento e qualunque sia la soglia (come @autoloottype). Due per riga.
	v = PntVoce();
	v.scheda = "Auto Loot";
	v.dove = PntSalva::Account;
	v.gruppo = "Always loot these types";
	const struct { const char* chiave; const char* titolo; } TIPI[] = {
		{ "pg_loot_cura", "Healing" }, { "pg_loot_usabili", "Usable" },
		{ "pg_loot_etc", "Etc" },      { "pg_loot_armature", "Armor" },
		{ "pg_loot_armi", "Weapon" },  { "pg_loot_carte", "Card" },
		{ "pg_loot_munizioni", "Ammo" },
	};
	for (size_t i = 0; i < sizeof(TIPI) / sizeof(TIPI[0]); ++i) {
		v.chiave = TIPI[i].chiave;
		v.titolo = TIPI[i].titolo;
		v.accanto = (i % 2) == 1;
		pnt_voce(v);
	}

	voci_loot_mostri_avvio(); // Monster drops sopra Always loot (scelta di Simone)

	v = PntVoce();
	v.scheda = "Auto Loot";
	v.dove = PntSalva::Account;
	v.tipo = PntVoceTipo::Lista;
	v.lista = PntLista::Oggetti;

	v.gruppo = "Always loot";
	v.chiave = "pg_loot_sempre";
	v.titolo = "Always loot";
	v.aiuto = "Picked up even with auto loot off. Same as @alootid.";
	v.massimo = 50;
	pnt_voce(v);

	v.gruppo = "Never loot";
	v.chiave = "pg_loot_mai";
	v.titolo = "Never loot";
	v.aiuto = "These items always stay on the ground.";
	v.massimo = 40;
	pnt_voce(v);
}
