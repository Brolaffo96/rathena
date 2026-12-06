// Project NT: voci della scheda "Players" di Project NT Settings (gruppo C, tools/projectnt/client/impostazioni_piano.md).
//
// Tutto il lavoro lo fa il server (src/custom/projectnt_giocatori.hpp): e' lui che manda a ogni giocatore l'aspetto degli
// altri, e per chi ha queste voci accese manda gli altri senza costumi, con la classe vera, senza cavalcature, ecc.
// Qui ci sono solo le voci: tutte sull'account (#PNTI_<chiave>), cosi' il server le conosce. Le chiavi e i predefiniti
// devono essere UGUALI a VOCI in projectnt_giocatori.hpp. Il server rimanda da solo i giocatori intorno a ogni cambio.
#include "projectnt.hpp"

void voci_giocatori_avvio()
{
	PntVoce v;
	v.scheda = "Players";
	v.gruppo = "Other players' costumes";
	v.dove = PntSalva::Account;
	v.chiave = "gioc_costumi";
	v.titolo = "Hide other players' costumes";
	v.aiuto = "Choose below what to hide. Your own character never changes.";
	pnt_voce(v);

	// Sotto-voci a due per riga (senza aiuto). Copricapi per posto (Simone, 06/12/2026): un costume su piu' posti
	// sparisce se almeno uno dei suoi posti e' spuntato.
	v.aiuto = nullptr;
	v.genitore = "gioc_costumi";
	v.predefinito = 1;
	v.chiave = "gioc_alto";
	v.titolo = "Upper headgears";
	pnt_voce(v);
	v.chiave = "gioc_medio";
	v.titolo = "Middle headgears";
	v.accanto = true;
	pnt_voce(v);

	v.accanto = false;
	v.chiave = "gioc_basso";
	v.titolo = "Lower headgears";
	pnt_voce(v);

	v.chiave = "gioc_ali";
	v.titolo = "Wings and capes";
	pnt_voce(v);
	v.chiave = "gioc_aure";
	v.titolo = "Auras and effects";
	v.accanto = true;
	pnt_voce(v);

	v.accanto = false;
	v.predefinito = 0;
	v.chiave = "gioc_armi";
	v.titolo = "Weapons";
	pnt_voce(v);
	v.chiave = "gioc_scudi";
	v.titolo = "Shields";
	v.accanto = true;
	pnt_voce(v);

	v.accanto = false;
	v.chiave = "gioc_party";
	v.titolo = "Show them on my party members";
	v.aiuto = "Your party keeps its costumes, weapons and shields.";
	v.predefinito = 1;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Players";
	v.gruppo = "Other players' looks";
	v.dove = PntSalva::Account;
	v.chiave = "gioc_classe";
	v.titolo = "Show the real class sprites";
	v.aiuto = "Players who chose a 3rd or 4th class look at the Stylist appear with their real class.";
	pnt_voce(v);

	v.chiave = "gioc_cavalcature";
	v.titolo = "Hide other players' mounts";
	v.aiuto = "Peco Peco, Grand Peco, dragons, wolves and rental mounts.";
	pnt_voce(v);

	v.chiave = "gioc_nomi";
	v.titolo = "Hide special name fonts";
	v.aiuto = "Other players' names use the normal font.";
	pnt_voce(v);
}
