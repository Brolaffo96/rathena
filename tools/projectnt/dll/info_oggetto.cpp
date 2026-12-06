// Project NT: finestra delle informazioni di un oggetto di Gravity (quella del tasto destro nell'inventario, con
// l'immagine dell'oggetto e il confronto con l'equipaggiamento indossato), aperta dalla DLL per un oggetto qualsiasi.
// Usata dal catalogo del mercato: tasto destro su una riga (chiesto da Simone il 05/12/2026).
//
// Come fa il gioco (eseguibile 2022-04-06, appunti in tools/projectnt/client/note_dll.md):
// - 0x7e0970 (lista del negozio, pacchetto 0x0800) riempie un ITEM_INFO sullo stack:
//   0x92c970 costruttore (thiscall), 0x9305f0 SetItemId(id) (thiscall, ret 4: scrive l'id come testo in +0x2c);
//   +0x00 tipo, +0x04 indice, +0x08 posizione dell'equipaggiamento, +0x10 quantita', +0x14/+0x18 prezzo,
//   +0x1c carte (4 x 4 byte), +0x2c e +0x44 due std::string (distruttore 0x4771c0), +0x5c identificato,
//   +0x5d rotto, +0x60 raffinamento, +0x70 aspetto, +0x8c numero di opzioni, +0x90 opzioni (5 x 5 byte).
// - 0x6108e0 (tasto destro in una lista di oggetti): MakeWindow(0x0c) (UIItemCollectionWnd) e
//   SendMsg(0, 0x18, &info, 1, 0, 0) (vtable + 0x88). La finestra si copia l'oggetto.
// - 0x534973: se [0xee89c4] != 0 e il byte [0x113947e] != 0, CSession 0x852150(&info) (thiscall, ret 4) da'
//   l'oggetto indossato nella stessa posizione: MakeWindow(0xea) (UIItemCollection_ComparisonWnd) e la stessa
//   SendMsg; senza oggetto indossato DeleteWindow(0xea).
#include "projectnt.hpp"

#include <cstring>

namespace {

const uintptr_t GESTORE_FINESTRE = 0xee87c8;
const uintptr_t SESSIONE = 0x1133c50;
const uintptr_t MAKE_WINDOW = 0x6349a0;
const uintptr_t DELETE_WINDOW = 0x62b6c0;
const uintptr_t ITEM_INFO_COSTRUTTORE = 0x92c970;
const uintptr_t ITEM_INFO_SET_ID = 0x9305f0;
const uintptr_t STRINGA_DISTRUTTORE = 0x4771c0;
const uintptr_t INDOSSATO = 0x852150;
const uintptr_t CONFRONTO_OPZIONE = 0xee89c4;
const uintptr_t CONFRONTO_OPZIONE2 = 0x113947e;
const int FINESTRA_INFO = 0x0c;
const int FINESTRA_CONFRONTO = 0xea;
const size_t ITEM_INFO_DIMENSIONE = 0xe8; // spazio che il gioco riserva sullo stack (0x6108e0)

using tWindowId = void*(__thiscall*)(void* gestore, int id);
using tCostruttore = void*(__thiscall*)(void* info);
using tSetId = void(__thiscall*)(void* info, int id);
using tDistruttore = void(__thiscall*)(void* stringa);
using tIndossato = void*(__thiscall*)(void* sessione, void* info);
using tSendMsg = int(__thiscall*)(void* finestra, int a, int msg, int val1, int val2, int val3, int val4);
using tMove = void(__thiscall*)(void* finestra, int x, int y);

void* finestra_crea(int id)
{
	return reinterpret_cast<tWindowId>(MAKE_WINDOW)(reinterpret_cast<void*>(GESTORE_FINESTRE), id);
}

void finestra_chiudi(int id)
{
	reinterpret_cast<tWindowId>(DELETE_WINDOW)(reinterpret_cast<void*>(GESTORE_FINESTRE), id);
}

void manda(void* finestra, void* info)
{
	void** vt = *reinterpret_cast<void***>(finestra);
	reinterpret_cast<tSendMsg>(vt[0x88 / 4])(finestra, 0, 0x18, static_cast<int>(reinterpret_cast<intptr_t>(info)), 1, 0, 0);
}

int larghezza(void* f) { return *reinterpret_cast<int*>(static_cast<char*>(f) + 0x14); }
int altezza(void* f) { return *reinterpret_cast<int*>(static_cast<char*>(f) + 0x18); }

void sposta(void* f, int x, int y)
{
	void** vt = *reinterpret_cast<void***>(f);
	reinterpret_cast<tMove>(vt[0x10 / 4])(f, x, y);
}

} // namespace

bool pnt_info_oggetto(uint32_t nameid, uint8_t tipo, uint32_t posizione, uint8_t refine, const uint32_t carte[4], const RECT& evita)
{
	alignas(16) unsigned char info[ITEM_INFO_DIMENSIONE + 0x18] = {};
	bool costruito = false;
	__try {
		reinterpret_cast<tCostruttore>(ITEM_INFO_COSTRUTTORE)(info);
		costruito = true;
		reinterpret_cast<tSetId>(ITEM_INFO_SET_ID)(info, static_cast<int>(nameid));
		*reinterpret_cast<int*>(info + 0x00) = tipo;
		*reinterpret_cast<int*>(info + 0x08) = static_cast<int>(posizione);
		*reinterpret_cast<int*>(info + 0x10) = 1;
		memcpy(info + 0x1c, carte, 16);
		info[0x5c] = 1; // identificato
		*reinterpret_cast<int*>(info + 0x60) = refine;

		void* f = finestra_crea(FINESTRA_INFO);
		if (f == nullptr) {
			pnt_log("info_oggetto: MakeWindow(0x0c) non ha dato la finestra");
		} else {
			manda(f, info);
			// accanto al catalogo, a sinistra se c'e' posto (06/12/2026, Simone: a destra il confronto con l'oggetto
			// indossato finiva a sinistra, sotto il catalogo), se no a destra: sotto le nostre finestre non si vedrebbe
			int sw = pnt_schermo_larghezza(), sh = pnt_schermo_altezza();
			int w = larghezza(f), h = altezza(f);
			int x = evita.left - 4 - w >= 0 ? static_cast<int>(evita.left) - 4 - w : std::min(static_cast<int>(evita.right) + 4, std::max(0, sw - w));
			int y = std::min(std::max(0, static_cast<int>(evita.top)), std::max(0, sh - h));
			sposta(f, x, y);

			// confronto con l'equipaggiamento indossato, come fa il gioco
			void* indossato = nullptr;
			if (posizione != 0 && *reinterpret_cast<int*>(CONFRONTO_OPZIONE) != 0 && *reinterpret_cast<unsigned char*>(CONFRONTO_OPZIONE2) != 0)
				indossato = reinterpret_cast<tIndossato>(INDOSSATO)(reinterpret_cast<void*>(SESSIONE), info);
			if (indossato != nullptr) {
				void* c = finestra_crea(FINESTRA_CONFRONTO);
				if (c != nullptr) {
					manda(c, indossato);
					int cw = larghezza(c);
					int cx = x >= evita.right ? x + w + 4 : x - 4 - cw;
					if (cx < 0 || cx + cw > sw) // non ci sta dall'altra parte: sotto
						sposta(c, x, std::min(y + h + 4, std::max(0, sh - altezza(c))));
					else
						sposta(c, cx, y);
				}
			} else {
				finestra_chiudi(FINESTRA_CONFRONTO);
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("info_oggetto: eccezione aprendo la finestra di %u", static_cast<unsigned>(nameid));
		return false;
	}
	if (costruito) {
		__try {
			reinterpret_cast<tDistruttore>(STRINGA_DISTRUTTORE)(info + 0x2c);
			reinterpret_cast<tDistruttore>(STRINGA_DISTRUTTORE)(info + 0x44);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
	}
	return true;
}
