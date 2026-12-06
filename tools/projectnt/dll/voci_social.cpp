// Project NT: voci della scheda "Ignore list" (sezione Social) della finestra Project NT Settings (gruppo G di
// tools/projectnt/client/impostazioni_piano.md). Le usa solo il server (src/custom/projectnt_social.hpp): qui si
// registrano e basta, la DLL non fa altro. Tutte salvate sull'account.
#include "projectnt.hpp"

void voci_social_avvio()
{
	PntVoce v;
	v.scheda = "Ignore list";
	v.gruppo = "Ignored players";
	v.dove = PntSalva::Account;

	v.chiave = "ign_lista";
	v.titolo = "Character names";
	v.aiuto = "Exact character names, max 50. You don't see their whispers and public chat.";
	v.tipo = PntVoceTipo::Lista;
	v.massimo = 50;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Ignore list";
	v.gruppo = "Ignored players";
	v.dove = PntSalva::Account;

	v.chiave = "ign_party_gilda";
	v.titolo = "Also hide their party and guild chat";
	pnt_voce(v);

	v.chiave = "ign_richieste";
	v.titolo = "Block their requests";
	v.aiuto = "No trade requests, party or guild invites or friend requests from them.";
	pnt_voce(v);

	v.chiave = "ign_tutti";
	v.titolo = "Ignore all their characters";
	v.aiuto = "Also their other characters on the same account.";
	pnt_voce(v);
}
