// Project NT: barre HP grandi per gli MVP (Interface > HP bars, gruppo N di tools/projectnt/client/impostazioni_piano.md).
//
// Chi e' un MVP: il server lo dice gia' al client in ogni pacchetto di un mostro (campo isBoss: 0 normale, 1 boss,
// 2 MVP; rAthena mob_data::get_bosstype). La DLL lo legge passando (pacchetti.cpp -> barre_mvp_pacchetto):
//   0x09FF ZC_NOTIFY_STANDENTRY (fermo)   id a +5, isBoss a +0x51
//   0x09FE ZC_NOTIFY_NEWENTRY  (appare)   id a +5, isBoss a +0x50
//   0x09FD ZC_NOTIFY_MOVEENTRY (cammina)  id a +5, isBoss a +0x57
// (offset controllati nel client: 0x7f2930, 0x7f1a50, 0x7f0be0 leggono isBoss proprio li').
// L'id e' l'AID a +5 (bl->id, quello che il client tiene in [attore + 0x110]): il GID a +9 e' il char_id, 0 per i
// mostri (clif.cpp, clif_set_unit_idle). Con +9 nessun MVP veniva riconosciuto (Simone, 15/12/2026).
//
// La barra: UIMonsterGage (vtable 0xd19640) in [attore + 0x304], creata da 0x75b9e7 con Resize(60, 5) (0xa8d8c0).
// A ogni fotogramma 0x74ddf0 (thiscall sull'attore) la mostra e la mette a (x - larghezza / 2, y + pixel(12) * scala):
// usa la larghezza vera della barra, quindi basta ridimensionarla prima che parta e resta centrata sotto il mostro.
// Il disegno (0x55a590) usa larghezza e altezza della barra: bordo e riempimento crescono da soli.
#include "projectnt.hpp"

#include <unordered_set>

namespace {

const uintptr_t AGGIORNA_BARRA = 0x74ddf0;
const uint8_t AGGIORNA_BARRA_BYTE[] = { 0x53, 0x8b, 0xd9, 0x8b, 0x83, 0x04, 0x03, 0x00, 0x00 }; // push ebx; mov ebx,ecx; mov eax,[ebx+0x304]
const uintptr_t RESIZE = 0xa8d8c0;            // UIWindow::Resize(larghezza, altezza), thiscall
const uint32_t VTABLE_BARRA_MOSTRO = 0xd19640; // UIMonsterGage
const int ATTORE_GID = 0x110;
const int ATTORE_BARRA = 0x304;
const int FINESTRA_LARGHEZZA = 0x14, FINESTRA_ALTEZZA = 0x18;
const int LARGHEZZA_NORMALE = 60, ALTEZZA_NORMALE = 5; // quelle del client (0x75ba19)
const uint8_t BOSSTYPE_MVP = 2;

using tAggiorna = void(__thiscall*)(void* attore);
using tResize = void(__thiscall*)(void* finestra, int larghezza, int altezza);
tAggiorna g_aggiorna = nullptr;

std::unordered_set<uint32_t> g_mvp; // GID dei mostri MVP visti sulla mappa (solo il thread del gioco)
// Diagnosi (15/12/2026, Simone: la barra di Baphomet non cresceva): nel log una riga per MVP visto nei pacchetti e
// una per barra di MVP ridimensionata, piu' la prima barra di mostro vista dall'aggancio.
std::unordered_set<uint32_t> g_mvp_scritti;
bool g_prima_barra = true;

void sistema(uintptr_t attore)
{
	uintptr_t barra = *reinterpret_cast<uintptr_t*>(attore + ATTORE_BARRA);
	if (barra == 0)
		return;
	uint32_t gid = *reinterpret_cast<uint32_t*>(attore + ATTORE_GID);
	if (g_prima_barra) {
		g_prima_barra = false;
		pnt_log("barre_mvp: prima barra vista (gid %u, vtable 0x%08X, %dx%d, mvp noti %u)", gid,
		        *reinterpret_cast<uint32_t*>(barra), *reinterpret_cast<int*>(barra + FINESTRA_LARGHEZZA),
		        *reinterpret_cast<int*>(barra + FINESTRA_ALTEZZA), static_cast<unsigned>(g_mvp.size()));
	}
	if (*reinterpret_cast<uint32_t*>(barra) != VTABLE_BARRA_MOSTRO)
		return;
	int larghezza = LARGHEZZA_NORMALE, altezza = ALTEZZA_NORMALE;
	if (pnt_impostazione("barre_mvp") != 0 && g_mvp.count(gid) != 0) {
		int pct = pnt_impostazione("barre_mvp_pct");
		larghezza = LARGHEZZA_NORMALE * pct / 100;
		altezza = ALTEZZA_NORMALE * pct / 100;
	}
	if (*reinterpret_cast<int*>(barra + FINESTRA_LARGHEZZA) != larghezza ||
	    *reinterpret_cast<int*>(barra + FINESTRA_ALTEZZA) != altezza) {
		reinterpret_cast<tResize>(RESIZE)(reinterpret_cast<void*>(barra), larghezza, altezza);
		if (larghezza != LARGHEZZA_NORMALE && g_mvp_scritti.insert(gid).second)
			pnt_log("barre_mvp: barra dell'MVP %u a %dx%d (ora %dx%d)", gid, larghezza, altezza,
			        *reinterpret_cast<int*>(barra + FINESTRA_LARGHEZZA), *reinterpret_cast<int*>(barra + FINESTRA_ALTEZZA));
	}
}

// thiscall imitata con fastcall: "this" arriva in ecx, edx non si usa
void __fastcall mio_aggiorna(void* attore, void* /*edx*/)
{
	__try {
		sistema(reinterpret_cast<uintptr_t>(attore));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	g_aggiorna(attore);
}

template <typename T>
T leggi(const char* p, int offset)
{
	T v;
	memcpy(&v, p + offset, sizeof(T));
	return v;
}

} // namespace

void barre_mvp_pacchetto(const char* buf, int n)
{
	uint16_t id = leggi<uint16_t>(buf, 0);
	int boss;
	switch (id) {
		case 0x09FF: boss = 0x51; break;
		case 0x09FE: boss = 0x50; break;
		case 0x09FD: boss = 0x57; break;
		default: return;
	}
	if (n <= boss)
		return;
	uint32_t gid = leggi<uint32_t>(buf, 5); // AID (bl->id)
	if (static_cast<uint8_t>(buf[boss]) == BOSSTYPE_MVP) {
		if (g_mvp.insert(gid).second)
			pnt_log("barre_mvp: MVP nel pacchetto 0x%04X (gid %u)", id, gid);
	} else
		g_mvp.erase(gid); // GID riusato da un mostro normale
}

void barre_mvp_cambio_mappa()
{
	g_mvp.clear();
	g_mvp_scritti.clear();
}

void barre_mvp_avvio()
{
	g_aggiorna = reinterpret_cast<tAggiorna>(pnt_aggancia(AGGIORNA_BARRA, AGGIORNA_BARRA_BYTE, sizeof(AGGIORNA_BARRA_BYTE),
	                                                      reinterpret_cast<void*>(&mio_aggiorna), "barre_mvp (barra HP dei mostri)"));

	PntVoce v;
	v.scheda = "Interface";
	v.gruppo = "HP bars";
	v.chiave = "barre_mvp";
	v.titolo = "Big HP bars for MVPs";
	v.aiuto = "The HP bar under an MVP is bigger than the bar of normal monsters.";
	v.predefinito = 1;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "HP bars";
	v.chiave = "barre_mvp_pct";
	v.titolo = "MVP HP bar size";
	v.tipo = PntVoceTipo::Cursore;
	v.genitore = "barre_mvp";
	v.predefinito = 200;
	v.minimo = 150;
	v.massimo = 400;
	v.passo = 25;
	v.unita = "%";
	pnt_voce(v);
}
