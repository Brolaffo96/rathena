// Project NT: voci "Pets" e "Monster size" della scheda "Monsters" (sezione Display) di Project NT Settings (gruppo D,
// tools/projectnt/client/impostazioni_piano.md).
//
// Tutto il lavoro lo fa il server (src/custom/projectnt_pet.hpp): decide quali pet mandare a ogni giocatore, toglie le
// frasi e le faccine dei pet e manda a chi guarda l'effetto della dimensione (piccolo / grande) di pet, schiavi e MVP.
// Qui ci sono solo le voci: tutte sull'account (#PNTI_<chiave>), cosi' il server le conosce. Le chiavi e i predefiniti
// devono essere UGUALI a quelli di projectnt_pet.hpp. Il server rimanda da solo pet e mostri vicini a ogni cambio.
#include "projectnt.hpp"

void voci_pet_avvio()
{
	PntVoce v;
	v.scheda = "Monsters & Pets";
	v.gruppo = "Pets";
	v.dove = PntSalva::Account;
	v.chiave = "pet_vista";
	v.titolo = "Show pets";
	v.aiuto = "Hidden pets are hidden only for you: their owners still see them.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "All", "Only mine", "None" };
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Monsters & Pets";
	v.gruppo = "Pets";
	v.dove = PntSalva::Account;
	v.chiave = "pet_frasi";
	v.titolo = "Hide pet talk and emotions";
	v.aiuto = "Pets no longer show their speech bubbles and emotion icons.";
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Monsters & Pets";
	v.gruppo = "Pets";
	v.dove = PntSalva::Account;
	v.chiave = "pet_dim";
	v.titolo = "Pet size";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Normal", "Small", "Big" };
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Monsters & Pets";
	v.gruppo = "Monster size";
	v.dove = PntSalva::Account;
	v.chiave = "mostri_dim";
	v.titolo = "Monster size";
	v.aiuto = "Small slaves: monsters summoned by other monsters. Only you see the change.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Normal", "Small slaves", "Big MVPs", "Both" };
	pnt_voce(v);
}
