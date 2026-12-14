// Project NT: numeri di danno (gruppo L di tools/projectnt/client/impostazioni_piano.md), voce Skill Effects >
// Damage numbers: tutti / solo i miei / nessuno.
//
// Come li crea il client (appunti in tools/projectnt/client/note_numeri_danno.md e note_dll.md):
// - il colpo arriva al personaggio colpito come messaggio di CGameActor::SendMsg (0x751c70, 11 argomenti) con
//   messaggio 0x1A, 0x27, 0x5D, 0x5E, 0x6F, 0x81, 0x84 o 0x94 (tutti al caso 0x752f91) o, per le skill, 0x60 e 0x61
//   (caso 0x752f56: sceglie il colore, poi continua nello stesso codice; trovati il 14/12/2026 col log di Simone);
//   il 4o argomento punta ai dati del colpo: [+0x10] = GID di chi colpisce;
// - mentre lo elabora, il personaggio colpito manda a se stesso i messaggi che disegnano: 0x58 (numero: normale,
//   del critico, colpi e totale della combo), 0x5C (stella del critico), 0x59 e 0x5F (Miss e simili).
// Per nascondere un numero basta non far arrivare quei messaggi mentre si elabora il colpo: il colpo, l'animazione,
// la barra degli HP e il resto restano. Le cure (numeri verdi e blu, tipo 0x72) passano da altri punti e restano.
//
// "Solo i miei": colpi fatti o ricevuti dal mio personaggio, dal mio homunculus o dal mio mercenario (i loro id li
// manda il server con ZC_MIEI, src/custom/projectnt_dll.hpp: manda_miei).
//
// L'aggancio di 0x751c70 e' quello di effetti_opacita.cpp (mio_msg_attore), che chiama numeri_danno_entra/esci.
#include "projectnt.hpp"

#include <cstring>

namespace {

const uintptr_t MIO_AID = 0x113520c; // AID del mio personaggio (CSession)
const int ATTORE_GID = 0x110;        // CGameActor: GID
const int COLPO_CHI = 0x10;          // dati del colpo: GID di chi colpisce

enum Modo { TUTTI = 0, MIEI = 1, NESSUNO = 2 };
enum Stato : uint32_t { FUORI = 0, MOSTRA = 1, NASCONDI = 2 };

uint32_t g_stato = FUORI;           // colpo in elaborazione: si mostrano i suoi numeri?
uint32_t g_miei[2] = { 0, 0 };      // homunculus, mercenario (ZC_MIEI)

bool messaggio_colpo(uint32_t msg)
{
	switch (msg) {
	case 0x1A: case 0x27: case 0x5D: case 0x5E: case 0x60: case 0x61: case 0x6F: case 0x81: case 0x84: case 0x94:
		return true;
	}
	return false;
}

bool messaggio_numero(uint32_t msg)
{
	return msg == 0x58 || msg == 0x59 || msg == 0x5C || msg == 0x5F;
}

bool mio(uint32_t gid)
{
	if (gid == 0)
		return false;
	return gid == *reinterpret_cast<const uint32_t*>(MIO_AID) || gid == g_miei[0] || gid == g_miei[1];
}

// Il colpo che l'attore sta per elaborare si vede? (dati letti con __try: puntatori del client)
bool colpo_mio(void* attore, uint32_t dati)
{
	__try {
		uint32_t chi = *reinterpret_cast<const uint32_t*>(dati + COLPO_CHI);
		uint32_t colpito = *reinterpret_cast<const uint32_t*>(reinterpret_cast<uintptr_t>(attore) + ATTORE_GID);
		return mio(chi) || mio(colpito);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return true; // dati illeggibili: meglio mostrare
	}
}

// Prima dell'originale di CGameActor::SendMsg. true = il messaggio va saltato (numero da nascondere); altrimenti
// *prima riceve lo stato da rimettere con numeri_danno_esci dopo l'originale.
} // namespace

bool numeri_danno_entra(void* attore, uint32_t msg, uint32_t alto, uint32_t dati, uint32_t* prima)
{
	*prima = g_stato;
	if (alto != 0)
		return false;
	if (g_stato == NASCONDI && messaggio_numero(msg))
		return true;
	if (!messaggio_colpo(msg))
		return false;
	int modo = pnt_impostazione("danni_numeri");
	if (modo == NESSUNO)
		g_stato = NASCONDI;
	else if (modo == MIEI)
		g_stato = colpo_mio(attore, dati) ? MOSTRA : NASCONDI;
	else
		g_stato = MOSTRA;
	return false;
}

void numeri_danno_esci(uint32_t prima)
{
	g_stato = prima;
}

// pacchetti.cpp: ZC_MIEI <homunculus>.L <mercenario>.L
void numeri_danno_miei(const char* dati, int n)
{
	if (n < 8)
		return;
	memcpy(g_miei, dati, 8);
}

void numeri_danno_avvio()
{
	PntVoce v;
	v.scheda = "Skill Effects";
	v.gruppo = "Damage numbers";
	v.dove = PntSalva::PC;
	v.tipo = PntVoceTipo::Scelta;
	v.chiave = "danni_numeri";
	v.titolo = "Show damage numbers";
	v.aiuto = "Mine only: damage done or taken by me, my homunculus and my mercenary. Heals always show.";
	v.scelte = { "All", "Mine only", "None" };
	pnt_voce(v);
}
