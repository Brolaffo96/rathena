// Project NT: bersaglio (gruppo M di tools/projectnt/client/impostazioni_piano.md), scheda Targeting.
//
// Come il client sceglie cosa c'e' sotto il mouse (eseguibile 2022-04-06, appunti in note_dll.md):
// - mentre disegna, ogni personaggio, oggetto a terra e trappola registra un riquadro cliccabile nel gestore 0xe8e5a0
//   con 0x666250 (thiscall(riquadro*), ret 4). Riquadro (0x28 byte): +0 x0, +4 y0, +8 z, +0xc x1, +0x10 y1, +0x14 z,
//   +0x18 GID, +0x1c classe (personaggi) / 0x7d01 (oggetti), +0x20 tipo: 0 personaggio/mostro/NPC, 1 oggetto a terra,
//   2 skill a terra (trappole), 3 e 4 casi speciali (4 = homunculus e simili).
//   Prima di registrarlo il client lo allarga a una misura minima (scala dello schermo): personaggi [0x111f374]
//   (0x75f770), oggetti [0x1131a58] (0x817fe0), trappole [0x113b800] (0x8a3780).
// - 0x666360 (ret 8) cerca il riquadro sotto il mouse: fra quelli che lo contengono vince il piu' alto z(+8) + z(+0x14).
// - CGameMode 0x77ac70, a ogni fotogramma: riquadro sotto il mouse -> 0x773f70 (nome e informazioni al passaggio) e
//   0x779f90 (thiscall(?, riquadro), ret 8: forma del cursore e clic: attacco, parlare, raccogliere, camminare).
//   [CGameMode + 0x400] = 0 nel modo normale, diverso da 0 mentre si sceglie il bersaglio di una skill.
//
// Voci:
// - area di clic di mostri, oggetti a terra e trappole: misura minima del riquadro = minimo del client x fattore;
// - oggetti a terra davanti ai mostri: z degli oggetti alzato, cosi' dove si sovrappongono vince l'oggetto;
// - attaccare solo con Ctrl: senza Ctrl il clic su un mostro e' un clic sul terreno (si cammina li'); il nome del
//   mostro si vede lo stesso al passaggio. Non vale mentre si sceglie il bersaglio di una skill.
#include "projectnt.hpp"

namespace {

const uintptr_t REGISTRA = 0x666250;
const uint8_t REGISTRA_BYTE[] = { 0x55, 0x8b, 0xec, 0x53, 0x56 }; // push ebp; mov ebp,esp; push ebx; push esi
const uintptr_t CLIC = 0x779f90;
const uint8_t CLIC_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0x3d, 0x8c, 0xab, 0xe9, 0x00, 0x01 }; // ...; cmp [0xe9ab8c],1
const uintptr_t MINIMO_PERSONAGGI = 0x111f374;
const uintptr_t MINIMO_OGGETTI = 0x1131a58;
const uintptr_t MINIMO_TRAPPOLE = 0x113b800;
const int MODO_SKILL = 0x400; // CGameMode: 0 = modo normale

struct Riquadro {
	float x0, y0, z0, x1, y1, z1;
	uint32_t gid, classe, tipo, extra;
};

using tRegistra = void(__thiscall*)(void* gestore, Riquadro* r);
using tClic = int(__thiscall*)(void* modo, int a, Riquadro* r);
tRegistra g_registra = nullptr;
tClic g_clic = nullptr;

const float FATTORI[] = { 1.0f, 1.5f, 2.0f, 3.0f }; // scelte delle voci dell'area di clic

bool e_mostro(const Riquadro* r)
{
	if (r->tipo != 0)
		return false;
	uint32_t c = r->classe;
	return (c >= 1001 && c < 4000) || c >= 20000; // classi dei mostri (giocatori < 1000 e 4001-4999, NPC 45-999 e 10000+)
}

int minimo(uintptr_t indirizzo)
{
	int m = *reinterpret_cast<const int*>(indirizzo);
	return m > 0 && m < 2000 ? m : 0; // 0 = non ancora calcolato dal client
}

void allarga(Riquadro* r, float misura)
{
	float w = r->x1 - r->x0;
	if (w < misura) {
		float d = (misura - w) / 2;
		r->x0 -= d;
		r->x1 += d;
	}
	float h = r->y1 - r->y0;
	if (h < misura) {
		float d = (misura - h) / 2;
		r->y0 -= d;
		r->y1 += d;
	}
}

float fattore(const char* chiave)
{
	int i = pnt_impostazione(chiave);
	return i >= 0 && i < static_cast<int>(sizeof(FATTORI) / sizeof(FATTORI[0])) ? FATTORI[i] : 1.0f;
}

void __fastcall mio_registra(void* gestore, void*, Riquadro* r)
{
	__try {
		if (r != nullptr) {
			if (e_mostro(r)) {
				float f = fattore("bers_mostri");
				int m = minimo(MINIMO_PERSONAGGI);
				if (f > 1.0f && m > 0)
					allarga(r, m * f);
			} else if (r->tipo == 1) {
				float f = fattore("bers_oggetti");
				int m = minimo(MINIMO_OGGETTI);
				if (f > 1.0f && m > 0)
					allarga(r, m * f);
				if (pnt_impostazione("bers_oggetti_prima") != 0) {
					r->z0 += 100000.0f; // davanti a tutto nella scelta (conta la somma z0 + z1)
					r->z1 += 100000.0f;
				}
			} else if (r->tipo == 2) {
				float f = fattore("bers_trappole");
				int m = minimo(MINIMO_TRAPPOLE);
				if (f > 1.0f && m > 0)
					allarga(r, m * f);
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	g_registra(gestore, r);
}

int __fastcall mio_clic(void* modo, void*, int a, Riquadro* r)
{
	__try {
		if (r != nullptr && pnt_impostazione("bers_ctrl") != 0 && e_mostro(r)
				&& *reinterpret_cast<const int*>(reinterpret_cast<uintptr_t>(modo) + MODO_SKILL) == 0
				&& (GetAsyncKeyState(VK_CONTROL) & 0x8000) == 0)
			r = nullptr; // il clic va al terreno: si cammina
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
	return g_clic(modo, a, r);
}

} // namespace

void bersaglio_avvio()
{
	g_registra = reinterpret_cast<tRegistra>(pnt_aggancia(REGISTRA, REGISTRA_BYTE, sizeof(REGISTRA_BYTE),
	                                                      reinterpret_cast<void*>(&mio_registra), "bersaglio (riquadri)"));
	g_clic = reinterpret_cast<tClic>(pnt_aggancia(CLIC, CLIC_BYTE, sizeof(CLIC_BYTE),
	                                              reinterpret_cast<void*>(&mio_clic), "bersaglio (clic)"));

	PntVoce v;
	v.scheda = "Targeting";
	v.gruppo = "Click area";
	v.dove = PntSalva::PC;
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Normal", "Large", "Larger", "Largest" };
	v.chiave = "bers_mostri";
	v.titolo = "Small monsters";
	v.aiuto = "Easier to click small monsters (Poring, Fabre...). Big monsters don't change.";
	pnt_voce(v);
	v.chiave = "bers_oggetti";
	v.titolo = "Items on the ground";
	v.aiuto = "Easier to click dropped items.";
	pnt_voce(v);
	v.chiave = "bers_trappole";
	v.titolo = "Traps";
	v.aiuto = "Easier to click traps and other clickable skills on the ground.";
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Targeting";
	v.gruppo = "Clicks";
	v.dove = PntSalva::PC;
	v.chiave = "bers_oggetti_prima";
	v.titolo = "Items before monsters";
	v.aiuto = "When an item and a monster are under the mouse, the click picks up the item.";
	pnt_voce(v);
	v.chiave = "bers_ctrl";
	v.titolo = "Attack only with Ctrl";
	v.aiuto = "A click on a monster just walks there. Hold Ctrl to attack. Skills work as usual.";
	pnt_voce(v);
}
