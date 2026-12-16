// Project NT: voci della scheda "Monsters" (sezione Display) di Project NT Settings (gruppo J,
// tools/projectnt/client/impostazioni_piano.md).
//
// 1) Show monster skill names (skill_mostri): il lavoro lo fa il server (src/custom/projectnt_mostri.hpp): quando un
//    mostro comincia una skill manda il nome in giallo solo ai giocatori vicini che lo vogliono (anche a chi non ha la
//    DLL: il predefinito e' acceso). Chiave e predefinito UGUALI a projectnt_mostri.hpp.
// 2) Hide homunculus skill names (homun_nascondi): solo la DLL. Il client scrive da solo "Nome skill !!" sopra chi usa
//    una skill: i pacchetti delle skill (ZC_USE_SKILL, ZC_NOTIFY_SKILL, ...) mandano a CGameMode::SendMsg (0x789f10,
//    vtable 0xd3246c + 0x18, thiscall, ret 0x14) il messaggio 0x56 (skill, attore, livello, 0). Il caso 0x56 (0x78a203)
//    salta la scritta per alcune skill (0x28, 0x29, 0x33, 0x87, ...); per i mostri ([attore + 0xa0]) la scrive solo se il
//    mostro lo chiede. Se l'attore e' un homunculus e la voce e' accesa passiamo la skill 0x28 al posto della vera: il
//    client fa tutto il resto del messaggio ma non scrive il nome. Classe dell'attore: 0x74aea0 (thiscall; provato da
//    Simone: Filir = 6003). Il campo [attore + 0x2c4] (vtable + 0x34) vale 0 nel gioco: non usarlo.
#include "projectnt.hpp"
#include <cstring>

namespace {

const uintptr_t GIOCO_VTABLE = 0xd3246c;
const int SENDMSG_IDX = 6;                 // vtable + 0x18
const uintptr_t SENDMSG = 0x789f10;
const uintptr_t ATTORE_CLASSE = 0x74aea0;  // int __thiscall classe(attore): homunculus 6001-6052
const int MSG_NOME_SKILL = 0x56;
const int SKILL_SENZA_NOME = 0x28;         // una skill che il client gia' non annuncia (caso 0x56)

using tSendMsg = int(__thiscall*)(void* gioco, int msg, int val1, int val2, int val3, int val4);
using tClasse = int(__thiscall*)(void* attore);
tSendMsg g_sendmsg = nullptr;
bool g_rilascio_nativo = false;

// Verifica una sola volta lo smistamento di SendMsg e i due messaggi del client 2022.
// Il filtro homunculus non dipende dai campi del trascinamento.
bool rilascio_compatibile()
{
	const auto corrisponde = [](uintptr_t indirizzo, const auto& attesi) {
		const auto* p = reinterpret_cast<const void*>(indirizzo);
		return pnt_leggibile(p, sizeof(attesi)) && std::memcmp(p, attesi, sizeof(attesi)) == 0;
	};
	const uint8_t salto[] = { 0x8d, 0x56, 0xff, 0xff, 0x24, 0x95, 0x2c, 0x4b, 0x79, 0x00 };
	const uint32_t casi[] = { 0x78c9c4, 0x78cf3a }; // voci 0x11 e 0x12 della tabella
	const uint8_t tipo[] = { 0x8b, 0x87, 0x00, 0x03, 0x00, 0x00 }; // [gioco + 0x300]
	const uint8_t oggetto[] = { 0x83, 0xf8, 0x01, 0x75, 0x37, 0xff, 0xb7, 0x04, 0x03, 0x00, 0x00 };
	const uint8_t azzera[] = { 0xc7, 0x87, 0x00, 0x03, 0x00, 0x00, 0, 0, 0, 0 };
	const uint8_t indice[] = { 0xc7, 0x87, 0x04, 0x03, 0x00, 0x00, 0, 0, 0, 0 };
	return corrisponde(0x789f98, salto) && corrisponde(0x794b6c, casi) &&
	       corrisponde(casi[0], tipo) && corrisponde(0x78c9de, oggetto) &&
	       corrisponde(0x78cf50, azzera) && corrisponde(0x78cf61, indice);
}

bool e_homunculus(int classe)
{
	return (classe >= 6001 && classe <= 6016) || (classe >= 6048 && classe <= 6052); // non i mercenari (6017-6046)
}

int classe_attore(int attore)
{
	__try {
		return reinterpret_cast<tClasse>(ATTORE_CLASSE)(reinterpret_cast<void*>(static_cast<uintptr_t>(attore)));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

int __fastcall mio_sendmsg(void* gioco, void*, int msg, int val1, int val2, int val3, int val4)
{
	// CGameMode 2022: 0x11 rilascia l'oggetto, 0x12 termina il trascinamento
	// senza avviare uno scarto a terra (che attenderebbe la risposta del server).
	if (msg == 0x11 && g_rilascio_nativo && raffina_rilascio_nativo(gioco))
		return g_sendmsg(gioco, 0x12, 0, 0, 0, 0);
	if (msg == MSG_NOME_SKILL && val2 != 0 && pnt_impostazione("homun_nascondi") != 0 && e_homunculus(classe_attore(val2)))
		val1 = SKILL_SENZA_NOME;
	return g_sendmsg(gioco, msg, val1, val2, val3, val4);
}

void aggancia_sendmsg()
{
	void** vt = reinterpret_cast<void**>(GIOCO_VTABLE);
	if (!pnt_leggibile(&vt[SENDMSG_IDX], sizeof(void*))) {
		pnt_log("voci_mostri: tabella di CGameMode::SendMsg non leggibile");
		return;
	}
	if (reinterpret_cast<uintptr_t>(vt[SENDMSG_IDX]) != SENDMSG) {
		pnt_log("voci_mostri: CGameMode::SendMsg inatteso (0x%08X), filtro skill homunculus e rilascio sulla fornace inattivi",
		        static_cast<unsigned>(reinterpret_cast<uintptr_t>(vt[SENDMSG_IDX])));
		return;
	}
	g_rilascio_nativo = rilascio_compatibile();
	DWORD vecchia;
	if (!VirtualProtect(&vt[SENDMSG_IDX], sizeof(void*), PAGE_READWRITE, &vecchia))
		return;
	g_sendmsg = reinterpret_cast<tSendMsg>(vt[SENDMSG_IDX]);
	vt[SENDMSG_IDX] = reinterpret_cast<void*>(&mio_sendmsg);
	VirtualProtect(&vt[SENDMSG_IDX], sizeof(void*), vecchia, &vecchia);
	pnt_log("voci_mostri: CGameMode::SendMsg agganciata (filtro skill homunculus, rilascio sulla fornace %s)",
	        g_rilascio_nativo ? "nativo" : "solo tramite pacchetto, byte inattesi");
}

} // namespace

void voci_mostri_avvio()
{
	PntVoce v;
	v.scheda = "Monsters & Pets";
	v.gruppo = "Monster skill names";
	v.dove = PntSalva::Account;
	v.chiave = "skill_mostri";
	v.titolo = "Show monster skill names";
	v.aiuto = "The skill name appears in yellow above the monster's head when it starts the skill.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "All monsters", "MVPs and mini bosses", "MVPs only", "None" };
	v.predefinito = 1;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Monsters & Pets";
	v.gruppo = "Monster skill names";
	v.dove = PntSalva::Account;
	v.chiave = "homun_nascondi";
	v.titolo = "Hide homunculus skill names";
	v.aiuto = "Homunculus still use their skills, without the name above their head.";
	pnt_voce(v);

	aggancia_sendmsg();
}
