#include "projectnt.hpp"
#include <d3d.h>
#include <d3d11.h>
#include <cassert>
#include <cstdio>
#include <utility>
#include <vector>
#include <unordered_map>
#include <random>

#ifdef NDEBUG
#error Queste prove richiedono assert attive
#endif
// Stessa implementazione della DLL. Non installare gli agganci del client.
#include "ombre_attori.cpp"
void pnt_log(const char *, ...) {}

// Riproduce lo stato del dispositivo ai confini del gruppo.
struct Superficie {
	int refs = 1, hits = 0;
	bool srv = true;
	bool usa_gpu() {
		++hits;
		return true;
	}
	void AddRef() {
		assert(refs > 0);
		++refs;
	}
	void Release() {
		assert(refs > 0);
		--refs;
	}
};
struct BloccoGpu {};
bool available = true;
std::pair<bool, int> layout_per(DWORD) { return {available, 40}; }
namespace motore {
class Dispositivo;
namespace {

#include "campo.inc"
struct Contesto {
	BYTE memoria[64] = {};
	D3D11_MAP modo = {};
	bool fallisci = true;
	int chiusure = 0;
	HRESULT Map(ID3D11Buffer *, UINT, D3D11_MAP richiesta, UINT, D3D11_MAPPED_SUBRESOURCE *m) {
		modo = richiesta;
		m->pData = memoria;
		return fallisci ? E_FAIL : S_OK;
	}
	void Unmap(ID3D11Buffer *, UINT) { ++chiusure; }
};
class Dispositivo {
public:
	struct {
		UINT vb_dim = 64, vb_pos = 0;
		bool vb_nuovo = true;
		ID3D11Buffer *vb = nullptr;
	} r;
	struct { Contesto *ctx = nullptr; } g;
	bool carica_vertici(const void *, UINT, UINT &);
	DWORD tss[8][32] = {}, rs[256] = {};
	Superficie *texture[8] = {}, *seconda_campo = nullptr, *bersaglio = nullptr;
	Superficie *prima_attesa = nullptr, *seconda_attesa = nullptr;
	bool submit = true;
	int attempts = 0;
	std::vector<VerticeDoppio> sent;
	void SetTexture(int i, Superficie *p) {
		if (texture[i] == p)
			return;
		if (p)
			p->AddRef();
		if (texture[i])
			texture[i]->Release();
		texture[i] = p;
	}
	bool invia_primitiva(D3DPRIMITIVETYPE tipo, DWORD f, LPVOID v, DWORD n) {
		++attempts;
		assert(tipo == D3DPT_TRIANGLELIST && n % 3 == 0 && seconda_campo);
		assert(f == (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX2));
		assert(texture[0] == prima_attesa && seconda_campo == seconda_attesa);
		if (!submit)
			return false;
		auto b = (VerticeDoppio *)v;
		sent.assign(b, b + n);
		return true;
	}
	const VoceCampo *disegna_campo(const VoceCampo *, const VoceCampo *);
};

#include "disegno.inc"
#include "marcatura.inc"
#include "vertici.inc"

bool prova_ripiego(bool primo) {
	Dispositivo d;
	Contesto ctx;
	d.g.ctx = &ctx;
	d.r.vb_nuovo = primo;
	UINT posizione = primo ? 0 : 48;
	d.r.vb_pos = posizione;
	BYTE dati[32];
	memset(dati, 42, sizeof dati);
	UINT offset = 99;
	if (d.carica_vertici(dati, 32, offset) || ctx.modo != D3D11_MAP_WRITE_DISCARD ||
	    ctx.chiusure || d.r.vb_pos != posizione || d.r.vb_nuovo != primo)
		return false;
	ctx.fallisci = false;
	if (!d.carica_vertici(dati, 32, offset) || offset || ctx.modo != D3D11_MAP_WRITE_DISCARD ||
	    memcmp(ctx.memoria, dati, 32) != 0)
		return false;
	return d.carica_vertici(dati, 16, offset) && offset == 32 && ctx.modo == D3D11_MAP_WRITE_NO_OVERWRITE &&
	       ctx.chiusure == 2 && !memcmp(ctx.memoria + 32, dati, 16);
}

void run() {
	Dispositivo d;
	d.tss[1][D3DTSS_COLOROP] = D3DTOP_DISABLE;
	d.rs[D3DRENDERSTATE_FILLMODE] = D3DFILL_SOLID;
	d.rs[D3DRENDERSTATE_ALPHABLENDENABLE] = TRUE;
	Superficie a, b, c;
	FacciaCampo::Trama ta = {{}, &a}, tb = {{}, &b}, tc = {{}, &c};
	d.SetTexture(0, &c);
	d.prima_attesa = &a;
	d.seconda_attesa = &b;
	dispositivo_campo = &d;
	campo_abilitato = true;
	constexpr int N = 1872;
	std::vector<char> mem(64024 * 468);
	std::vector<FacciaCampo> f(N);
	std::vector<VoceCampo> q(N);
	g_contesto = 2;
	for (int i = 0; i < N; i++) {
		char *p = mem.data() + 64024 * (i / 4);
		*(int *)(p + 0x1d0) = 0x75;
		auto v = (VerticeCampo *)(p + 0x2210 + (i % 4) * 108);
		for (int j = 0; j < 3; j++)
			v[j] = {float(i), float(j), float(N - i), 1, DWORD(i), 3, 0.5f, 0.8f};
		f[i] = {v, 3, (i % 2 ? &tb : &ta), nullptr, 0, {}, D3DPT_TRIANGLELIST};
		q[i] = {float(N - i), &f[i]};
		ombre_attori_add_rp(&f[i]);
	}
	auto mark = [&]() {
		for (int i = 0; i < 468; i++)
			segna_campo(mem.data() + i * 64024);
	};
	auto draw = [&]() { return d.disegna_campo(q.data(), q.data() + N); };
	auto clean = [&]() {
		assert(!campo_attivo && !d.seconda_campo && d.texture[0] == &c && c.refs == 2 && a.refs == 1 &&
		       b.refs == 1);
	};
	available = false;
	mark();
	assert(!draw());
	clean();
	assert(!a.hits && !b.hits);
	available = true;
	mark();
	b.srv = false;
	assert(!draw());
	clean();
	assert(!d.attempts);
	b.srv = true;
	mark();
	d.submit = false;
	assert(!draw());
	clean();
	assert(d.attempts == 1);
	d.submit = true;
	mark();
	d.tss[1][D3DTSS_COLOROP] = D3DTOP_MODULATE;
	assert(!draw());
	d.tss[1][D3DTSS_COLOROP] = D3DTOP_DISABLE;
	f[2].trama = &tc;
	assert(draw() == q.data() + 1 && d.texture[0] == &b);
	f[2].trama = &ta;
	f[1].trama = &ta;
	f[2].n = 4;
	d.seconda_attesa = &a;
	assert(draw() == q.data() + 1 && d.texture[0] == &a);
	f[2].n = 3;
	f[1].trama = &tb;
	f[1].n = 4;
	assert(!draw());
	f[1].n = 3;
	int sent = 0, native = 0;
	for (const auto *i = q.data(); i != q.data() + N;) {
		d.prima_attesa = i->faccia->trama->superficie;
		d.seconda_attesa = d.prima_attesa == &a ? &b : &a;
		const VoceCampo *last = d.disegna_campo(i, q.data() + N);
		if (!last) {
			native++;
			++i;
			continue;
		}
		assert(d.sent.size() == 3 * (last - i + 1));
		for (int j = 0; j < int(d.sent.size()); j++) {
			auto face = i[j / 3].faccia;
			assert(!memcmp(&d.sent[j].vertice, &face->vertici[j % 3], 32));
			assert(d.sent[j].seconda == float(face->trama != i->faccia->trama));
		}
		assert(d.texture[0] == last->faccia->trama->superficie && !d.seconda_campo);
		sent += last - i + 1;
		i = last + 1;
	}
	assert(sent + native == 1872 && sent > 1800);
	printf("Depth, vertex bytes, UV, color, final texture: %d batched + %d native. Missing layout, SRV, upload "
	       "failure, stage use, third texture and interruption passed.\n",
	       sent, native);
	fine_campo();
	assert(!draw());
	d.SetTexture(0, nullptr);
	assert(a.refs == 1 && b.refs == 1 && c.refs == 1);
	ombre_attori_svuota();
}
}
int main() {
	if (!motore::prova_ripiego(false) || !motore::prova_ripiego(true)) {
		puts("Map fallita: posizione o modalita' errata al nuovo invio");
		return 1;
	}
	motore::run();
	std::mt19937 rng(42);
	for (int frame = 0; frame < 10; frame++) {
		std::unordered_map<int, uintptr_t> ref;
		for (int i = 0; i < 14000; i++) {
			float v[2] = {float(rng() % 11000), 0};
			struct RP {
				float *v;
				int n;
			} rp = {v, 3};
			g_contesto = i % 2 + 1;
			g_attore_ora = (void *)(10000 + i);
			ombre_attori_add_rp(&rp);
			if (ref.size() < 8000)
				ref[int(*v)] = g_contesto == 2 ? PNT_PEZZO_EFFETTO : uintptr_t(g_attore_ora);
		}
		bool known = false;
		for (int i = 0; i < 11000; i++) {
			uintptr_t expected = ref[i];
			assert(ombre_attore_di(float(i), 0, &known) == expected && known);
		}
		ombre_attori_svuota();
		assert(!ombre_attore_di(0, 0, &known) && !known);
	}
	puts("Ownership: 140000 inserts, 110000 lookups vs unordered_map and 10 frame resets passed.");
}
