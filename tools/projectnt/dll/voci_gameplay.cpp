// Project NT: voci della scheda "Gameplay" della finestra Project NT Settings (gruppo B di
// tools/projectnt/client/impostazioni_piano.md). Le usa solo il server (src/custom/projectnt_gameplay.hpp): qui si
// registrano e basta, la DLL non fa altro.
// - Voci dell'account: arrivano al server con CZ_IMP_SALVA e valgono su ogni PC.
// - pg_blocco_exp: la chiave comincia con "pg_", quindi il server la salva sul PERSONAGGIO (variabile PNTI_..., vedi
//   src/custom/projectnt_impostazioni.hpp). Per la DLL e' una voce Account come le altre: la chiede a ogni ingresso in
//   gioco, cioe' anche quando si cambia personaggio.
#include "projectnt.hpp"

void voci_gameplay_avvio()
{
	PntVoce v;
	v.scheda = "Gameplay";
	v.gruppo = "Chat messages";
	v.dove = PntSalva::Account;

	v.chiave = "mostra_exp";
	v.titolo = "Show EXP gained";
	v.aiuto = "A chat line with the base and job EXP of every kill and quest.";
	pnt_voce(v);

	v.chiave = "mostra_zeny";
	v.titolo = "Show zeny gained and spent";
	v.aiuto = "A chat line every time your zeny goes up or down.";
	pnt_voce(v);

	v.chiave = "mostra_ritardo";
	v.titolo = "Show \"skill not ready\" failures";
	v.aiuto = "A message when you use a skill before its delay is over.";
	pnt_voce(v);

	v.chiave = "mostra_drain";
	v.titolo = "Show life steal as healing";
	v.aiuto = "Green numbers when HP or SP drain (cards, weapons) heals you.";
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Gameplay";
	v.gruppo = "Monsters";
	v.dove = PntSalva::Account;
	v.chiave = "ks";
	v.titolo = "Kill steal protection";
	v.aiuto = "Who else can damage the monster you are fighting. Not on MVPs, slaves, PvP and GvG.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Off", "Only me", "My party", "My guild" };
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Gameplay";
	v.gruppo = "Party";
	v.dove = PntSalva::Account;
	v.chiave = "fuori_bottino";
	v.titolo = "Don't receive party loot";
	v.aiuto = "With shared item distribution, items picked up by others never go to you.";
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Gameplay";
	v.gruppo = "Experience (this character only)";
	v.dove = PntSalva::Account; // il server la salva sul personaggio (chiave "pg_")
	v.chiave = "pg_blocco_exp";
	v.titolo = "Block EXP from monsters";
	v.aiuto = "This character gains no EXP from monsters. Quests still give EXP.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Off", "Base EXP", "Job EXP", "Both" };
	pnt_voce(v);
}
