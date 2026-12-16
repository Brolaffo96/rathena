// Project NT - di quale personaggio e' ogni pezzo di sprite (09/12/2026)
//
// Le ombre dei personaggi (motore_dispositivo.cpp) prendono i pezzi di sprite che il client disegna (corpo, testa,
// elmi, ali, armi, cavalcature) e li rimettono insieme personaggio per personaggio. Prima si indovinava dalla
// posizione (il personaggio piu' vicino): due personaggi sulla stessa cella si scambiavano i pezzi (Simone: le
// Flapping Angel Wings saltavano per qualche fotogramma passando sopra un altro personaggio). Ora lo dice il client:
//
// - ogni attore si disegna con il metodo virtuale Render (vtable[3], thiscall(arg), ret 4: CPc/CPlayer 0x832df0, CNpc
//   0x82b4e0, CGameActor 0x74f920, CSkill 0x8a0490, CItem 0x8179d0). La DLL sostituisce quella voce nella vtable di
//   ogni classe di attore che compare nella lista del mondo e, durante la chiamata, si ricorda l'attore;
// - ogni gruppo di triangoli passa da CRenderer::AddRP (0x4e60c0, gia' agganciato in effetti_opacita.cpp): se in quel
//   momento si sta disegnando un attore, si segna "primo vertice (x, y sullo schermo) -> attore";
// - quando poi il client disegna davvero (DrawScene), il motore riconosce il pezzo dal suo primo vertice.
// AddRP mette in coda il puntatore ai vertici, e DrawScene li manda cosi' come sono: x e y sono gli stessi float.
#include "projectnt.hpp"

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace {

using tRender = int(__thiscall*)(void* self, void* arg);

struct ClasseAgganciata {
	uintptr_t vtable;
	tRender vera;
};
const int CLASSI_MAX = 32;
ClasseAgganciata g_classi[CLASSI_MAX];
int g_n_classi = 0;
uintptr_t g_scartate[CLASSI_MAX]; // vtable che non si e' potuto agganciare (una volta sola nel log)
int g_n_scartate = 0;

void* g_attore_ora = nullptr; // l'attore il cui Render e' in corso
// effetti (fiamme dei bracieri, magie): disegnati dentro CRagEffect / CEffectPrim / CEffect / CSkill::Render
// (effetti_opacita.cpp, struttura Dentro). Hanno la luce gia' nel disegno: il motore non li illumina ne' li scurisce
// (Simone, 09/12/2026: la fiamma dei bracieri delle fogne usciva verdastra, arancione per la luce blu della fogna).
// Il piu' interno vince: un effetto disegnato dentro un attore e' un effetto, e viceversa.
int g_contesto = 0; // 0 = niente, 1 = attore, 2 = effetto
// AddRP puo' arrivare 1.872 volte per campo e per fotogramma. Mantieni lo stesso
// limite di chiavi distinte e l'ultimo valore per chiave, senza allocare un nodo
// per ogni pezzo. Con meno di meta' tabella occupata c'e' sempre un posto libero.
constexpr unsigned PEZZI_MAX = 8000;
struct Pezzo { uint64_t xy; uintptr_t attore; };
constexpr unsigned POSTI = 1u << 14;
static_assert(PEZZI_MAX * 2 < POSTI);
Pezzo g_pezzi[POSTI]; // attore 0 = posto libero
uint16_t g_usati[PEZZI_MAX];
unsigned g_n_pezzi = 0;

uint64_t chiave(float x, float y)
{
	uint32_t a, b;
	memcpy(&a, &x, 4);
	memcpy(&b, &y, 4);
	return (static_cast<uint64_t>(a) << 32) | b;
}

Pezzo& pezzo(uint64_t xy)
{
	uint32_t h = static_cast<uint32_t>(xy >> 32) * 0x9e3779b1u + static_cast<uint32_t>(xy);
	unsigned i = (h * 0x85ebca6bu) >> 18;
	while (g_pezzi[i].attore && g_pezzi[i].xy != xy)
		i = (i + 1) & (POSTI - 1);
	return g_pezzi[i];
}

tRender vera_di(void* self)
{
	uintptr_t vt = *static_cast<uintptr_t*>(self);
	for (int i = 0; i < g_n_classi; ++i)
		if (g_classi[i].vtable == vt)
			return g_classi[i].vera;
	return nullptr;
}

int __fastcall render_attore(void* self, void*, void* arg)
{
	tRender vera = vera_di(self);
	if (vera == nullptr) // non dovrebbe succedere: la voce e' nostra solo nelle vtable della tabella
		return 0;
	void* prima = g_attore_ora;
	int ctx = g_contesto;
	g_attore_ora = self;
	g_contesto = 1;
	int r = vera(self, arg);
	g_attore_ora = prima;
	g_contesto = ctx;
	return r;
}

bool vtable_ok(uintptr_t vt)
{
	// solo vtable dentro .rdata dell'eseguibile (0xcdb000 - 0xe7d000) e con il Render dentro .text
	if (vt < 0xcdb000 || vt + 16 > 0xe7d000)
		return false;
	uintptr_t f = reinterpret_cast<const uintptr_t*>(vt)[3];
	return f >= 0x401000 && f < 0xcdb000;
}

void aggancia_classe(uintptr_t vt)
{
	for (int i = 0; i < g_n_classi; ++i)
		if (g_classi[i].vtable == vt)
			return;
	for (int i = 0; i < g_n_scartate; ++i)
		if (g_scartate[i] == vt)
			return;
	if (g_n_classi >= CLASSI_MAX || !vtable_ok(vt)) {
		if (g_n_scartate < CLASSI_MAX) {
			g_scartate[g_n_scartate++] = vt;
			pnt_log("ombre: classe di attore %08x non agganciata", static_cast<unsigned>(vt));
		}
		return;
	}
	uintptr_t* voce = reinterpret_cast<uintptr_t*>(vt) + 3;
	DWORD vecchia;
	if (!VirtualProtect(voce, 4, PAGE_READWRITE, &vecchia))
		return;
	g_classi[g_n_classi].vtable = vt;
	g_classi[g_n_classi].vera = reinterpret_cast<tRender>(*voce);
	++g_n_classi;
	*voce = reinterpret_cast<uintptr_t>(&render_attore);
	VirtualProtect(voce, 4, vecchia, &vecchia);
	pnt_log("ombre: Render della classe di attore %08x (%08x) agganciato", static_cast<unsigned>(vt),
		static_cast<unsigned>(g_classi[g_n_classi - 1].vtable ? reinterpret_cast<uintptr_t>(g_classi[g_n_classi - 1].vera) : 0));
}

} // namespace

// a ogni fotogramma, con la lista degli attori del mondo: classi nuove -> si aggancia il loro Render
void ombre_attori_classi(const uintptr_t* attori, int n)
{
	__try {
		for (int i = 0; i < n; ++i)
			if (attori[i] >= 0x10000)
				aggancia_classe(*reinterpret_cast<const uintptr_t*>(attori[i]));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

// da CRenderer::AddRP (effetti_opacita.cpp): rp+0 vertici (0x20 byte: x, y, z, 1/w, ...), rp+4 quanti
void ombre_attori_add_rp(void* rp)
{
	if (g_contesto == 0 || rp == nullptr || (g_contesto == 1 && g_attore_ora == nullptr))
		return;
	__try {
		const float* v = *static_cast<const float* const*>(rp);
		int n = static_cast<const int*>(rp)[1];
		if (v != nullptr && n >= 3 && g_n_pezzi < PEZZI_MAX) {
			auto xy = chiave(v[0], v[1]);
			auto& p = pezzo(xy);
			if (!p.attore)
				g_usati[g_n_pezzi++] = static_cast<uint16_t>(&p - g_pezzi);
			p.xy = xy;
			p.attore = g_contesto == 2 ? PNT_PEZZO_EFFETTO : reinterpret_cast<uintptr_t>(g_attore_ora);
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

// attore del pezzo che comincia con il vertice (x, y) sullo schermo; 0 = non e' di un attore. noto = la tabella di
// questo fotogramma ha qualcosa (se e' vuota gli agganci non funzionano e si torna al metodo della posizione)
uintptr_t ombre_attore_di(float x, float y, bool* noto)
{
	*noto = g_n_pezzi != 0;
	return pezzo(chiave(x, y)).attore;
}

// dentro / fuori dal disegno di un effetto (effetti_opacita.cpp); restituisce il contesto di prima
int ombre_effetto_entra()
{
	int prima = g_contesto;
	g_contesto = 2;
	return prima;
}
void ombre_effetto_esce(int prima)
{
	g_contesto = prima;
}

// fine del fotogramma
void ombre_attori_svuota()
{
	while (g_n_pezzi)
		g_pezzi[g_usati[--g_n_pezzi]].attore = 0;
}
