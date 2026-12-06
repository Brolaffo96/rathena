// Project NT: voci della scheda Announcements della finestra "Project NT Settings" (gruppo A di
// tools/projectnt/client/impostazioni_piano.md).
//
// Sono tutte voci dell'account (#PNTI_<chiave> sul server): il lavoro lo fa il server, che non manda l'annuncio a chi
// l'ha nascosto (src/custom/projectnt_annunci.hpp). La DLL le mostra soltanto. Predefinito 0 = annuncio visibile;
// le chiavi devono restare uguali a quelle del server.

#include "projectnt.hpp"

void voci_annunci_avvio()
{
	PntVoce v;
	v.scheda = "Announcements";
	v.dove = PntSalva::Account;

	v.gruppo = "Hide these announcements";
	v.chiave = "ann_drop";
	v.titolo = "Rare drops";
	v.aiuto = "\"X won Y's item\" and the rare items found in monsters and boxes.";
	pnt_voce(v);

	v.chiave = "ann_raffina";
	v.titolo = "Refines";
	v.aiuto = "High refine results of other players.";
	pnt_voce(v);

	v.chiave = "ann_eventi";
	v.titolo = "Events";
	v.aiuto = "Messages of the server events.";
	pnt_voce(v);

	v.chiave = "ann_bg";
	v.titolo = "Battlegrounds";
	v.aiuto = "Battleground messages. During your own battleground you still see them.";
	pnt_voce(v);

	v.gruppo = "Missions";
	v.chiave = "ann_missioni";
	v.titolo = "Hide daily and weekly missions from the screen";
	v.aiuto = "Kills still count: you see the progress in the quest list (Alt+U).";
	pnt_voce(v);

	v.gruppo = "Achievements";
	v.chiave = "ann_achievement";
	v.titolo = "Hide the achievement notifications";
	v.aiuto = "No pop-up when you complete an achievement. The achievement window still updates.";
	pnt_voce(v);
}
