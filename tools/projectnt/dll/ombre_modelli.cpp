// Project NT: modelli della mappa per le ombre del sole (motore di luci, fase 4c, 09/12/2026).
//
// All'apertura dell'RSW (motore_luci.cpp) si leggono tutti i modelli della mappa (file .rsm nei GRF, versioni 1.x) e si
// portano nel mondo come fa il client, cosi' ogni edificio fa ombra subito, anche fuori dallo schermo (prima la DLL
// ricordava solo i modelli gia' inquadrati). Trasformazioni verificate con i triangoli disegnati dal client a Prontera
// (diario luci_diario = 4): 95,6% dei vertici identici, le texture coincidono al 98%; il resto sono parti animate
// (insegne che girano: qui si usa la prima posa) e sprite disegnati come triangoli, che ora non fanno piu' ombre doppie.
//
// Modello (come roBrowser): matrice del nodo = padre * T(pos) * R(angolo, asse o primo quaternione) * S(scala);
// vertici = T(-centro.x, -max.y, -centro.z) * nodo * T(offset, se i nodi sono piu' d'uno) * mat3 (per colonne);
// istanza = T(posizione dell'RSW) * Rz * Rx * Ry (gradi) * S(scala dell'RSW).
// Texture: solo la trasparenza (BMP: magenta; TGA: canale alfa), per le foglie e le ringhiere.

#include "projectnt.hpp"
#include "ombre_modelli.hpp"

#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

struct M4 {
	float m[4][4]; // [riga][colonna], vettori colonna
};

M4 identita()
{
	M4 r = {};
	for (int i = 0; i < 4; ++i)
		r.m[i][i] = 1.0f;
	return r;
}

M4 per(const M4& a, const M4& b)
{
	M4 r = {};
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			for (int k = 0; k < 4; ++k)
				r.m[i][j] += a.m[i][k] * b.m[k][j];
	return r;
}

M4 trasla(float x, float y, float z)
{
	M4 r = identita();
	r.m[0][3] = x; r.m[1][3] = y; r.m[2][3] = z;
	return r;
}

M4 scala(float x, float y, float z)
{
	M4 r = identita();
	r.m[0][0] = x; r.m[1][1] = y; r.m[2][2] = z;
	return r;
}

M4 ruota(float a, float x, float y, float z)
{
	float l = std::sqrt(x * x + y * y + z * z);
	if (l < 1e-9f)
		return identita();
	x /= l; y /= l; z /= l;
	float c = std::cos(a), s = std::sin(a), t = 1.0f - c;
	M4 r = identita();
	r.m[0][0] = x * x * t + c;     r.m[0][1] = x * y * t - z * s; r.m[0][2] = x * z * t + y * s;
	r.m[1][0] = y * x * t + z * s; r.m[1][1] = y * y * t + c;     r.m[1][2] = y * z * t - x * s;
	r.m[2][0] = z * x * t - y * s; r.m[2][1] = z * y * t + x * s; r.m[2][2] = z * z * t + c;
	return r;
}

M4 quaternione(const float* q)
{
	float x = q[0], y = q[1], z = q[2], w = q[3];
	M4 r = identita();
	r.m[0][0] = 1 - 2 * (y * y + z * z); r.m[0][1] = 2 * (x * y - z * w);     r.m[0][2] = 2 * (x * z + y * w);
	r.m[1][0] = 2 * (x * y + z * w);     r.m[1][1] = 1 - 2 * (x * x + z * z); r.m[1][2] = 2 * (y * z - x * w);
	r.m[2][0] = 2 * (x * z - y * w);     r.m[2][1] = 2 * (y * z + x * w);     r.m[2][2] = 1 - 2 * (x * x + y * y);
	return r;
}

void applica(const M4& a, const float* v, float* o)
{
	for (int i = 0; i < 3; ++i)
		o[i] = a.m[i][0] * v[0] + a.m[i][1] * v[1] + a.m[i][2] * v[2] + a.m[i][3];
}

// lettore con controllo dei limiti
struct Lettore {
	const uint8_t* d;
	size_t n, p;
	bool ok = true;
	bool serve(size_t k)
	{
		if (p + k > n) ok = false;
		return ok;
	}
	int32_t i32() { if (!serve(4)) return 0; int32_t x; memcpy(&x, d + p, 4); p += 4; return x; }
	float f32() { if (!serve(4)) return 0; float x; memcpy(&x, d + p, 4); p += 4; return x; }
	uint16_t u16() { if (!serve(2)) return 0; uint16_t x; memcpy(&x, d + p, 2); p += 2; return x; }
	std::string nome(size_t k)
	{
		if (!serve(k)) return std::string();
		const char* c = reinterpret_cast<const char*>(d + p);
		p += k;
		return std::string(c, strnlen(c, k));
	}
	void salta(size_t k) { if (serve(k)) p += k; }
};

struct Faccia { uint16_t v[3], t[3], tex; };
struct Nodo {
	std::string nome, padre;
	std::vector<int32_t> tex;
	float m3[9], off[3], pos[3], ang, asse[3], sc[3];
	std::vector<float> v;  // 3 per vertice
	std::vector<float> tv; // 2 per vertice delle texture
	std::vector<Faccia> f;
	bool q_ok = false;
	float q[4];
	bool raggiunto = false;
	M4 mat, piena;
};

struct Rsm {
	std::vector<std::string> tex;
	// triangoli del modello gia' centrato: per ognuno 3 x (x, y, z, u, v) e la texture
	std::vector<float> v;
	std::vector<int> tex_tri;
};

bool leggi_rsm(const std::vector<uint8_t>& dati, Rsm& out)
{
	Lettore l = { dati.data(), dati.size(), 0 };
	if (dati.size() < 32 || memcmp(dati.data(), "GRSM", 4) != 0 || dati[4] != 1)
		return false;
	int ver = dati[4] * 10 + dati[5];
	l.p = 6;
	l.salta(4 + 4 + (ver >= 14 ? 1 : 0) + 16);
	int nt = l.i32();
	if (nt < 0 || nt > 1000)
		return false;
	for (int i = 0; i < nt; ++i)
		out.tex.push_back(l.nome(40));
	std::string principale = l.nome(40);
	int nn = l.i32();
	if (nn <= 0 || nn > 1000 || !l.ok)
		return false;
	std::vector<Nodo> nodi(nn);
	for (auto& nd : nodi) {
		nd.nome = l.nome(40);
		nd.padre = l.nome(40);
		int k = l.i32();
		if (k < 0 || k > 1000) return false;
		for (int i = 0; i < k; ++i) nd.tex.push_back(l.i32());
		for (float& x : nd.m3) x = l.f32();
		for (float& x : nd.off) x = l.f32();
		for (float& x : nd.pos) x = l.f32();
		nd.ang = l.f32();
		for (float& x : nd.asse) x = l.f32();
		for (float& x : nd.sc) x = l.f32();
		int nv = l.i32();
		if (nv < 0 || nv > 200000 || !l.serve(static_cast<size_t>(nv) * 12)) return false;
		nd.v.resize(static_cast<size_t>(nv) * 3);
		memcpy(nd.v.data(), l.d + l.p, static_cast<size_t>(nv) * 12);
		l.p += static_cast<size_t>(nv) * 12;
		int ntv = l.i32();
		size_t passo = ver >= 12 ? 12 : 8;
		if (ntv < 0 || ntv > 200000 || !l.serve(static_cast<size_t>(ntv) * passo)) return false;
		nd.tv.resize(static_cast<size_t>(ntv) * 2);
		for (int i = 0; i < ntv; ++i)
			memcpy(&nd.tv[i * 2], l.d + l.p + i * passo + (ver >= 12 ? 4 : 0), 8);
		l.p += static_cast<size_t>(ntv) * passo;
		int nf = l.i32();
		size_t pf = ver >= 12 ? 24 : 20;
		if (nf < 0 || nf > 200000 || !l.serve(static_cast<size_t>(nf) * pf)) return false;
		nd.f.resize(nf);
		for (int i = 0; i < nf; ++i) {
			const uint8_t* q = l.d + l.p + i * pf;
			memcpy(nd.f[i].v, q, 6);
			memcpy(nd.f[i].t, q + 6, 6);
			memcpy(&nd.f[i].tex, q + 12, 2);
		}
		l.p += static_cast<size_t>(nf) * pf;
		if (ver >= 15) {
			int npk = l.i32();
			if (npk < 0 || npk > 100000) return false;
			l.salta(static_cast<size_t>(npk) * 16);
		}
		int nrk = l.i32();
		if (nrk < 0 || nrk > 100000 || !l.serve(static_cast<size_t>(nrk) * 20)) return false;
		if (nrk > 0) {
			memcpy(nd.q, l.d + l.p + 4, 16); // prima posa
			nd.q_ok = true;
		}
		l.p += static_cast<size_t>(nrk) * 20;
		if (!l.ok) return false;
	}
	// gerarchia dal nodo principale
	Nodo* radice = &nodi[0];
	for (auto& nd : nodi)
		if (nd.nome == principale) { radice = &nd; break; }
	bool solo = nodi.size() == 1;
	std::vector<std::pair<Nodo*, M4>> pila = { { radice, identita() } };
	int giri = 0;
	while (!pila.empty() && ++giri < 5000) {
		auto [nd, pm] = pila.back();
		pila.pop_back();
		if (nd->raggiunto)
			continue;
		nd->raggiunto = true;
		M4 m = per(pm, trasla(nd->pos[0], nd->pos[1], nd->pos[2]));
		m = per(m, nd->q_ok ? quaternione(nd->q) : ruota(nd->ang, nd->asse[0], nd->asse[1], nd->asse[2]));
		m = per(m, scala(nd->sc[0], nd->sc[1], nd->sc[2]));
		nd->mat = m;
		M4 c = identita();
		for (int col = 0; col < 3; ++col)
			for (int riga = 0; riga < 3; ++riga)
				c.m[riga][col] = nd->m3[col * 3 + riga];
		nd->piena = per(solo ? m : per(m, trasla(nd->off[0], nd->off[1], nd->off[2])), c);
		for (auto& figlio : nodi)
			if (&figlio != nd && figlio.padre == nd->nome && nd->nome != nd->padre)
				pila.push_back({ &figlio, m });
	}
	// scatola per centrare
	float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
	for (auto& nd : nodi) {
		if (!nd.raggiunto) continue;
		for (size_t i = 0; i + 3 <= nd.v.size(); i += 3) {
			float w[3];
			applica(nd.piena, &nd.v[i], w);
			for (int k = 0; k < 3; ++k) { mn[k] = (std::min)(mn[k], w[k]); mx[k] = (std::max)(mx[k], w[k]); }
		}
	}
	if (mn[0] > mx[0])
		return false;
	M4 centro = trasla(-(mn[0] + mx[0]) * 0.5f, -mx[1], -(mn[2] + mx[2]) * 0.5f);
	for (auto& nd : nodi) {
		if (!nd.raggiunto) continue;
		M4 m = per(centro, nd.piena);
		size_t nv = nd.v.size() / 3, ntv = nd.tv.size() / 2;
		for (auto& f : nd.f) {
			if (f.v[0] >= nv || f.v[1] >= nv || f.v[2] >= nv)
				continue;
			int t = f.tex < nd.tex.size() ? nd.tex[f.tex] : -1;
			for (int k = 0; k < 3; ++k) {
				float w[3];
				applica(m, &nd.v[f.v[k] * 3], w);
				out.v.insert(out.v.end(), w, w + 3);
				out.v.push_back(f.t[k] < ntv ? nd.tv[f.t[k] * 2] : 0.0f);
				out.v.push_back(f.t[k] < ntv ? nd.tv[f.t[k] * 2 + 1] : 0.0f);
			}
			out.tex_tri.push_back(t >= 0 && t < static_cast<int>(out.tex.size()) ? t : -1);
		}
	}
	return true;
}

// RSM 2.2 / 2.3 (mappe piu' nuove, es. alberi e piante di prt_fild07): stringhe con la lunghezza davanti, niente
// rotazione/scala nei nodi (solo chiavi di animazione: qui la prima), niente centratura. Verificato col client il
// 09/12/2026 (prt_fild07, luci_diario = 4): vertici = S(1, -1, 1) * catena dei nodi (T(pos) * mat3) * v, 100% uguali.
std::string stringa_dyn(Lettore& l)
{
	int k = l.i32();
	if (k < 0 || k > 1024)
		{ l.ok = false; return std::string(); }
	return l.nome(static_cast<size_t>(k));
}

bool leggi_rsm2(const std::vector<uint8_t>& dati, Rsm& out)
{
	Lettore l = { dati.data(), dati.size(), 0 };
	if (dati.size() < 32 || memcmp(dati.data(), "GRSM", 4) != 0 || dati[4] != 2 || dati[5] < 2 || dati[5] > 3)
		return false;
	int ver = dati[4] * 10 + dati[5];
	l.p = 6;
	l.salta(4 + 4 + 1 + 4); // durata, ombreggiatura, alfa, fps
	std::vector<std::string> radici;
	if (ver >= 23) {
		int nr = l.i32();
		if (nr < 0 || nr > 100) return false;
		for (int i = 0; i < nr; ++i) radici.push_back(stringa_dyn(l));
	} else {
		int nt = l.i32();
		if (nt < 0 || nt > 1000) return false;
		for (int i = 0; i < nt; ++i) out.tex.push_back(stringa_dyn(l));
		radici.push_back(stringa_dyn(l));
	}
	int nn = l.i32();
	if (nn <= 0 || nn > 1000 || !l.ok)
		return false;
	struct Nodo2 {
		std::string nome, padre;
		std::vector<int> tex;
		float m3[9], pos[3];
		std::vector<float> v, tv;
		std::vector<Faccia> f;
		bool q_ok = false, s_ok = false;
		float q[4], sc[3];
	};
	std::vector<Nodo2> nodi(nn);
	for (auto& nd : nodi) {
		nd.nome = stringa_dyn(l);
		nd.padre = stringa_dyn(l);
		int k = l.i32();
		if (k < 0 || k > 1000) return false;
		for (int i = 0; i < k; ++i) {
			if (ver >= 23) {
				std::string t = stringa_dyn(l);
				int j = 0;
				while (j < static_cast<int>(out.tex.size()) && out.tex[j] != t) ++j;
				if (j == static_cast<int>(out.tex.size())) out.tex.push_back(t);
				nd.tex.push_back(j);
			} else
				nd.tex.push_back(l.i32());
		}
		for (float& x : nd.m3) x = l.f32();
		for (float& x : nd.pos) x = l.f32();
		int nv = l.i32();
		if (nv < 0 || nv > 200000 || !l.serve(static_cast<size_t>(nv) * 12)) return false;
		nd.v.resize(static_cast<size_t>(nv) * 3);
		memcpy(nd.v.data(), l.d + l.p, static_cast<size_t>(nv) * 12);
		l.p += static_cast<size_t>(nv) * 12;
		int ntv = l.i32();
		if (ntv < 0 || ntv > 200000 || !l.serve(static_cast<size_t>(ntv) * 12)) return false;
		nd.tv.resize(static_cast<size_t>(ntv) * 2);
		for (int i = 0; i < ntv; ++i)
			memcpy(&nd.tv[i * 2], l.d + l.p + i * 12 + 4, 8);
		l.p += static_cast<size_t>(ntv) * 12;
		int nf = l.i32();
		if (nf < 0 || nf > 200000) return false;
		nd.f.resize(nf);
		for (int i = 0; i < nf; ++i) {
			int lf = l.i32();
			if (lf < 14 || lf > 1024 || !l.serve(static_cast<size_t>(lf))) return false;
			memcpy(nd.f[i].v, l.d + l.p, 6);
			memcpy(nd.f[i].t, l.d + l.p + 6, 6);
			memcpy(&nd.f[i].tex, l.d + l.p + 12, 2);
			l.p += lf;
		}
		int nsk = l.i32();
		if (nsk < 0 || nsk > 100000 || !l.serve(static_cast<size_t>(nsk) * 20)) return false;
		if (nsk > 0) { memcpy(nd.sc, l.d + l.p + 4, 12); nd.s_ok = true; }
		l.p += static_cast<size_t>(nsk) * 20;
		int nrk = l.i32();
		if (nrk < 0 || nrk > 100000 || !l.serve(static_cast<size_t>(nrk) * 20)) return false;
		if (nrk > 0) { memcpy(nd.q, l.d + l.p + 4, 16); nd.q_ok = true; }
		l.p += static_cast<size_t>(nrk) * 20;
		int npk = l.i32();
		if (npk < 0 || npk > 100000) return false;
		l.salta(static_cast<size_t>(npk) * 20);
		if (ver >= 23) {
			int nta = l.i32();
			if (nta < 0 || nta > 1000) return false;
			for (int i = 0; i < nta && l.ok; ++i) {
				l.salta(4);
				int na = l.i32();
				if (na < 0 || na > 1000) return false;
				for (int j = 0; j < na && l.ok; ++j) {
					l.salta(4);
					int nfr = l.i32();
					if (nfr < 0 || nfr > 100000) return false;
					l.salta(static_cast<size_t>(nfr) * 8);
				}
			}
		}
		if (!l.ok) return false;
	}
	// matrice di ogni nodo: catena dei padri (al massimo 64 livelli)
	auto locale = [](const Nodo2& nd) {
		M4 m = trasla(nd.pos[0], nd.pos[1], nd.pos[2]);
		if (nd.q_ok) m = per(m, quaternione(nd.q));
		if (nd.s_ok) m = per(m, scala(nd.sc[0], nd.sc[1], nd.sc[2]));
		M4 c = identita();
		for (int col = 0; col < 3; ++col)
			for (int riga = 0; riga < 3; ++riga)
				c.m[riga][col] = nd.m3[col * 3 + riga];
		return per(m, c);
	};
	for (auto& nd : nodi) {
		M4 m = locale(nd);
		const Nodo2* cur = &nd;
		for (int giro = 0; giro < 64 && !cur->padre.empty() && cur->padre != cur->nome; ++giro) {
			const Nodo2* padre = nullptr;
			for (auto& x : nodi)
				if (x.nome == cur->padre) { padre = &x; break; }
			if (!padre) break;
			m = per(locale(*padre), m);
			cur = padre;
		}
		m = per(scala(1, -1, 1), m);
		size_t nv = nd.v.size() / 3, ntv = nd.tv.size() / 2;
		for (auto& f : nd.f) {
			if (f.v[0] >= nv || f.v[1] >= nv || f.v[2] >= nv)
				continue;
			int t = f.tex < nd.tex.size() ? nd.tex[f.tex] : -1;
			for (int k = 0; k < 3; ++k) {
				float w[3];
				applica(m, &nd.v[f.v[k] * 3], w);
				out.v.insert(out.v.end(), w, w + 3);
				out.v.push_back(f.t[k] < ntv ? nd.tv[f.t[k] * 2] : 0.0f);
				out.v.push_back(f.t[k] < ntv ? nd.tv[f.t[k] * 2 + 1] : 0.0f);
			}
			out.tex_tri.push_back(t >= 0 && t < static_cast<int>(out.tex.size()) ? t : -1);
		}
	}
	return true;
}

// trasparenza di una texture: alfa vuota se e' tutta opaca
bool maschera_bmp(const std::vector<uint8_t>& d, OmbreModelliTex& t)
{
	if (d.size() < 54 || d[0] != 'B' || d[1] != 'M')
		return false;
	uint32_t inizio;
	memcpy(&inizio, &d[10], 4);
	BITMAPINFOHEADER bi;
	memcpy(&bi, &d[14], sizeof(bi));
	int w = bi.biWidth, h = bi.biHeight, bit = bi.biBitCount;
	bool dal_basso = h > 0;
	if (h < 0) h = -h;
	if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || bi.biCompression != BI_RGB || (bit != 8 && bit != 24 && bit != 32))
		return false;
	size_t riga = ((static_cast<size_t>(w) * bit + 31) / 32) * 4;
	if (inizio + riga * h > d.size())
		return false;
	size_t tav = 14 + bi.biSize;
	uint32_t colori = bi.biClrUsed ? bi.biClrUsed : 256;
	if (bit == 8 && tav + colori * 4 > d.size())
		return false;
	t.w = w; t.h = h;
	t.alfa.assign(static_cast<size_t>(w) * h, 255);
	bool buchi = false;
	for (int y = 0; y < h; ++y) {
		const uint8_t* src = &d[inizio + riga * (dal_basso ? h - 1 - y : y)];
		for (int x = 0; x < w; ++x) {
			uint8_t b, g, r;
			if (bit == 8) {
				uint32_t i = src[x];
				if (i >= colori) i = 0;
				b = d[tav + i * 4]; g = d[tav + i * 4 + 1]; r = d[tav + i * 4 + 2];
			} else {
				const uint8_t* p = src + x * (bit / 8);
				b = p[0]; g = p[1]; r = p[2];
			}
			if (r >= 0xf0 && g <= 0x10 && b >= 0xf0) {
				t.alfa[static_cast<size_t>(y) * w + x] = 0;
				buchi = true;
			}
		}
	}
	if (!buchi)
		t.alfa.clear();
	return true;
}

bool maschera_tga(const std::vector<uint8_t>& d, OmbreModelliTex& t)
{
	if (d.size() < 18)
		return false;
	int id = d[0], tipo = d[2], w = d[12] | (d[13] << 8), h = d[14] | (d[15] << 8), bit = d[16];
	bool dall_alto = (d[17] & 0x20) != 0;
	if ((tipo != 2 && tipo != 10) || w <= 0 || h <= 0 || w > 2048 || h > 2048)
		return false;
	if (bit != 32) { // senza canale alfa: opaca
		t.w = w; t.h = h; t.alfa.clear();
		return true;
	}
	t.w = w; t.h = h;
	std::vector<uint8_t> a(static_cast<size_t>(w) * h, 255);
	size_t p = 18 + id, n = static_cast<size_t>(w) * h, i = 0;
	while (i < n) {
		if (tipo == 2) {
			if (p + 4 > d.size()) return false;
			a[i++] = d[p + 3];
			p += 4;
		} else {
			if (p >= d.size()) return false;
			uint8_t c = d[p++];
			size_t k = (c & 0x7f) + 1;
			if (c & 0x80) {
				if (p + 4 > d.size()) return false;
				for (size_t j = 0; j < k && i < n; ++j) a[i++] = d[p + 3];
				p += 4;
			} else {
				for (size_t j = 0; j < k && i < n; ++j) {
					if (p + 4 > d.size()) return false;
					a[i++] = d[p + 3];
					p += 4;
				}
			}
		}
	}
	bool buchi = false;
	t.alfa.assign(n, 255);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			uint8_t v = a[static_cast<size_t>(dall_alto ? y : h - 1 - y) * w + x];
			t.alfa[static_cast<size_t>(y) * w + x] = v;
			if (v < 128) buchi = true;
		}
	if (!buchi)
		t.alfa.clear();
	return true;
}

template <typename T>
T leggi_a(const uint8_t* d, size_t p)
{
	T x;
	memcpy(&x, d + p, sizeof(T));
	return x;
}

} // namespace

bool rsw_struttura(const uint8_t* d, size_t n, RswStruttura& s)
{
	s = RswStruttura();
	// 1.9 (moc_pryd03, alb_ship, 12/12/2026): come la 2.1, ma i suoni hanno 4 byte in meno
	bool vecchia = d[4] == 1 && d[5] == 9;
	if (n < 260 || memcmp(d, "GRSW", 4) != 0 || (!vecchia && (d[4] != 2 || d[5] > 6)))
		return false;
	s.versione = d[4] * 10 + d[5];
	size_t p = 6;
	uint32_t build = 0;
	if (s.versione >= 25) {
		build = leggi_a<uint32_t>(d, p);
		p += 5; // build + un byte
	} else if (s.versione >= 22) {
		build = d[p];
		p += 1;
	}
	p += 40 * 4; // nomi dei file
	if (s.versione < 26)
		p += 24; // acqua (dalla 2.6 sta nel GND)
	s.luce = p;
	p += 36 + 16; // luce globale, terreno
	s.oggetti = p;
	s.extra_modello = (s.versione >= 26 && build >= 186) ? 1 : 0;
	s.suono = s.versione >= 20 ? 192 : 188;
	return p + 4 <= n;
}

bool ombre_modelli_da_rsw(const uint8_t* d, size_t n, OmbreModelli& out)
{
	out = OmbreModelli();
	RswStruttura rs;
	if (!rsw_struttura(d, n, rs))
		return false;
	size_t p = rs.oggetti;
	int quanti = leggi_a<int>(d, p);
	p += 4;
	if (quanti < 0 || quanti > 200000)
		return false;
	std::map<std::string, Rsm> modelli;
	std::map<std::string, bool> letti; // nome -> letto bene
	std::map<std::string, int> tex_indice;
	for (int i = 0; i < quanti; ++i) {
		if (p + 4 > n)
			return false;
		int tipo = leggi_a<int>(d, p);
		p += 4;
		size_t dim = tipo == 1 ? 248 + rs.extra_modello : tipo == 2 ? 108 : tipo == 3 ? rs.suono : tipo == 4 ? 116 : 0;
		if (dim == 0 || p + dim > n)
			return false;
		if (tipo == 1) {
			const size_t e = rs.extra_modello;
			const char* c = reinterpret_cast<const char*>(d + p + 52 + e);
			std::string nome(c, strnlen(c, 80));
			auto it = letti.find(nome);
			if (it == letti.end()) {
				std::vector<uint8_t> dati;
				Rsm m;
				bool ok = pnt_leggi_file(("data\\model\\" + nome).c_str(), dati) &&
					(dati.size() > 5 && dati[4] == 2 ? leggi_rsm2(dati, m) : leggi_rsm(dati, m));
				it = letti.emplace(nome, ok).first;
				if (ok)
					modelli.emplace(nome, std::move(m));
				else
					++out.modelli_falliti;
			}
			if (it->second) {
				const Rsm& m = modelli[nome];
				float pos[3], rot[3], sc[3];
				memcpy(pos, d + p + 212 + e, 12);
				memcpy(rot, d + p + 224 + e, 12);
				memcpy(sc, d + p + 236 + e, 12);
				const float G = 3.14159265f / 180.0f;
				M4 ist = trasla(pos[0], pos[1], pos[2]);
				ist = per(ist, ruota(rot[2] * G, 0, 0, 1));
				ist = per(ist, ruota(rot[0] * G, 1, 0, 0));
				ist = per(ist, ruota(rot[1] * G, 0, 1, 0));
				ist = per(ist, scala(sc[0], sc[1], sc[2]));
				bool finito = true;
				for (float x : pos) finito = finito && std::isfinite(x);
				for (size_t t = 0; finito && t < m.tex_tri.size(); ++t) {
					int ti = -1;
					if (m.tex_tri[t] >= 0) {
						const std::string& tn = m.tex[m.tex_tri[t]];
						auto ix = tex_indice.find(tn);
						if (ix == tex_indice.end()) {
							ix = tex_indice.emplace(tn, static_cast<int>(out.tex.size())).first;
							OmbreModelliTex tx;
							tx.nome = tn;
							std::vector<uint8_t> dati;
							size_t l = tn.size();
							bool letto = pnt_leggi_file(("data\\texture\\" + tn).c_str(), dati);
							if (letto && l > 4 && _stricmp(tn.c_str() + l - 4, ".tga") == 0)
								maschera_tga(dati, tx);
							else if (letto)
								maschera_bmp(dati, tx);
							out.tex.push_back(std::move(tx));
							out.v.emplace_back();
						}
						ti = ix->second;
					}
					// texture opache (o mancanti) tutte insieme nell'ultimo gruppo
					std::vector<float>* dst;
					if (ti >= 0 && !out.tex[ti].alfa.empty())
						dst = &out.v[ti];
					else
						dst = &out.opachi;
					for (int k = 0; k < 3; ++k) {
						const float* s = &m.v[(t * 3 + k) * 5];
						float w[3];
						applica(ist, s, w);
						dst->insert(dst->end(), w, w + 3);
						dst->push_back(s[3]);
						dst->push_back(s[4]);
						dst->push_back(static_cast<float>(i));
					}
				}
				++out.istanze;
			}
		}
		p += dim;
	}
	out.modelli = static_cast<int>(modelli.size());
	return true;
}

// Terreno della mappa (GND, versioni 1.x) per le ombre dei fuochi (09/12/2026). Il terreno non e' fra i modelli: senza,
// la luce di un fuoco passava attraverso pavimenti e muri (Simone: nelle fogne di Prontera l'acqua del piano di sotto
// prendeva la luce del braciere di sopra, con l'ombra della gabbia). Come roBrowser: celle di "zoom" unita' (10),
// altezze dei 4 angoli (x, z), (x+1, z), (x, z+1), (x+1, z+1); muro davanti (tile_front) fra il lato z+1 della cella e il
// lato z della cella dopo, muro a destra (tile_right) fra il lato x+1 e il lato x della cella dopo; si disegna solo cio'
// che ha una tile (il resto il client non lo disegna e non copre). Nel mondo dei modelli: x - larghezza * zoom / 2,
// z - altezza * zoom / 2 (verificato il 09/12/2026: i modelli di prontera e pay_dun00 poggiano sul terreno, 1295/1304 e
// 38/38). I pavimenti piani uguali vicini si uniscono in un solo rettangolo per riga.
namespace {
bool terreno_da_gnd(const std::vector<uint8_t>& dati, std::vector<float>& out, int& celle)
{
	Lettore l{ dati.data(), dati.size(), 0 };
	if (dati.size() < 26 || memcmp(dati.data(), "GRGN", 4) != 0 || dati[4] != 1)
		return false;
	l.p = 6;
	int w = l.i32(), h = l.i32();
	float zoom = l.f32();
	int nt = l.i32(), tl = l.i32();
	if (!l.ok || w <= 0 || h <= 0 || w > 2000 || h > 2000 || !(zoom > 0.0f && zoom < 1000.0f) || nt < 0 || tl < 0 ||
		tl > 1024)
		return false;
	l.salta(static_cast<size_t>(nt) * tl);
	int nl = l.i32(), cx = l.i32(), cy = l.i32();
	l.salta(4);
	if (!l.ok || nl < 0 || cx < 0 || cy < 0 || cx > 64 || cy > 64)
		return false;
	l.salta(static_cast<size_t>(nl) * cx * cy * 4);
	int ntile = l.i32();
	if (!l.ok || ntile < 0)
		return false;
	l.salta(static_cast<size_t>(ntile) * 40);
	struct Cella { float a[4]; int32_t su, davanti, destra; };
	const size_t nc = static_cast<size_t>(w) * h;
	if (!l.serve(nc * 28))
		return false;
	std::vector<Cella> c(nc);
	for (size_t i = 0; i < nc; ++i)
		memcpy(&c[i], dati.data() + l.p + i * 28, 28);
	for (const Cella& k : c)
		for (float a : k.a)
			if (!std::isfinite(a))
				return false;
	const float mx = w * zoom * 0.5f, mz = h * zoom * 0.5f;
	auto vertice = [&](float gx, float y, float gz) {
		float v[OMBRE_FLOAT] = { gx * zoom - mx, y, gz * zoom - mz, 0.0f, 0.0f, -1.0f };
		out.insert(out.end(), v, v + OMBRE_FLOAT);
	};
	// rettangolo a, b, c, d (in giro): triangoli a b c, a c d
	auto quad = [&](const float* a, const float* b, const float* cc, const float* d) {
		vertice(a[0], a[1], a[2]); vertice(b[0], b[1], b[2]); vertice(cc[0], cc[1], cc[2]);
		vertice(a[0], a[1], a[2]); vertice(cc[0], cc[1], cc[2]); vertice(d[0], d[1], d[2]);
	};
	auto piana = [](const Cella& k) { return k.a[0] == k.a[1] && k.a[0] == k.a[2] && k.a[0] == k.a[3]; };
	for (int z = 0; z < h; ++z) {
		for (int x = 0; x < w;) {
			const Cella& k = c[static_cast<size_t>(z) * w + x];
			if (k.su < 0) {
				++x;
				continue;
			}
			int x2 = x + 1;
			if (piana(k))
				while (x2 < w) {
					const Cella& n = c[static_cast<size_t>(z) * w + x2];
					if (n.su < 0 || !piana(n) || n.a[0] != k.a[0])
						break;
					++x2;
				}
			const Cella& u = c[static_cast<size_t>(z) * w + x2 - 1];
			float a[3] = { float(x), k.a[0], float(z) }, b[3] = { float(x2), u.a[1], float(z) };
			float d3[3] = { float(x2), u.a[3], float(z + 1) }, e[3] = { float(x), k.a[2], float(z + 1) };
			// stessa diagonale del client (strisce di 4 vertici: angoli 1 e 2, non 0 e 3). Con l'altra, nei quadrati
			// storti il nostro terreno stava fino a 1,3 unita' sopra quello disegnato e gli faceva ombra: quadrati scuri a
			// Comodo (Simone, 10/12/2026)
			quad(b, d3, e, a);
			x = x2;
		}
	}
	for (int z = 0; z < h; ++z)
		for (int x = 0; x < w; ++x) {
			const Cella& k = c[static_cast<size_t>(z) * w + x];
			if (k.davanti >= 0 && z + 1 < h) {
				const Cella& n = c[static_cast<size_t>(z + 1) * w + x];
				float a[3] = { float(x), k.a[2], float(z + 1) }, b[3] = { float(x + 1), k.a[3], float(z + 1) };
				float d3[3] = { float(x + 1), n.a[1], float(z + 1) }, e[3] = { float(x), n.a[0], float(z + 1) };
				quad(a, b, d3, e);
			}
			if (k.destra >= 0 && x + 1 < w) {
				const Cella& n = c[static_cast<size_t>(z) * w + x + 1];
				float a[3] = { float(x + 1), k.a[1], float(z) }, b[3] = { float(x + 1), k.a[3], float(z + 1) };
				float d3[3] = { float(x + 1), n.a[2], float(z + 1) }, e[3] = { float(x + 1), n.a[0], float(z) };
				quad(a, b, d3, e);
			}
		}
	celle = static_cast<int>(nc);
	return true;
}

bool terreno_sicuro(const std::vector<uint8_t>& dati, std::vector<float>& out, int& celle)
{
	__try {
		return terreno_da_gnd(dati, out, celle);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		out.clear();
		celle = 0;
		return false;
	}
}

bool modelli_sicuro(const uint8_t* d, size_t n, OmbreModelli& out)
{
	__try {
		return ombre_modelli_da_rsw(d, n, out);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}
} // namespace

// Altezza del terreno (il piu' alto dei 4 angoli, y in giu') per cella del GND; NAN = cella che il client non disegna
namespace {
bool altezze_da_gnd(const std::vector<uint8_t>& dati, TerrenoAltezze& t)
{
	if (dati.size() < 26 || memcmp(dati.data(), "GRGN", 4) != 0 || dati[4] != 1)
		return false;
	Lettore l{ dati.data(), dati.size(), 0 };
	l.p = 6;
	t.w = l.i32();
	t.h = l.i32();
	t.zoom = l.f32();
	int nt = l.i32(), tl = l.i32();
	if (!l.ok || t.w <= 0 || t.h <= 0 || t.w > 2000 || t.h > 2000 || !(t.zoom > 0.0f && t.zoom < 1000.0f) || nt < 0 ||
		tl < 0 || tl > 1024)
		return false;
	l.salta(static_cast<size_t>(nt) * tl);
	int nl = l.i32(), cx = l.i32(), cy = l.i32();
	l.salta(4);
	if (!l.ok || nl < 0 || cx < 0 || cy < 0 || cx > 64 || cy > 64)
		return false;
	const size_t lm0 = l.p, lm_dim = static_cast<size_t>(cx) * cy * 4; // lightmap: cx * cy di ombra, poi i colori
	l.salta(static_cast<size_t>(nl) * lm_dim);
	int ntile = l.i32();
	if (!l.ok || ntile < 0)
		return false;
	const size_t sup0 = l.p; // superfici: 40 byte, lightmap (int16) a +34
	l.salta(static_cast<size_t>(ntile) * 40);
	const size_t nc = static_cast<size_t>(t.w) * t.h;
	if (!l.ok || !l.serve(nc * 28))
		return false;
	t.alto.resize(nc);
	size_t texel = 0, in_ombra = 0;
	for (size_t i = 0; i < nc; ++i) {
		float a[4];
		int32_t su;
		memcpy(a, dati.data() + l.p + i * 28, 16);
		memcpy(&su, dati.data() + l.p + i * 28 + 16, 4);
		t.alto[i] = su < 0 ? NAN : (std::min)((std::min)(a[0], a[1]), (std::min)(a[2], a[3]));
		if (su < 0 || su >= ntile || cx != 8 || cy != 8)
			continue;
		int16_t lid;
		memcpy(&lid, dati.data() + sup0 + static_cast<size_t>(su) * 40 + 34, 2);
		if (lid < 0 || lid >= nl)
			continue;
		const uint8_t* om = dati.data() + lm0 + static_cast<size_t>(lid) * lm_dim;
		for (int y = 1; y < 7; ++y) // il bordo di 1 texel e' quello delle celle vicine
			for (int x = 1; x < 7; ++x) {
				++texel;
				in_ombra += om[y * 8 + x] < 200;
			}
	}
	t.ombra = texel ? static_cast<float>(in_ombra) / static_cast<float>(texel) : 0.0f;
	return true;
}
bool altezze_sicuro(const std::vector<uint8_t>& dati, TerrenoAltezze& t)
{
	__try {
		return altezze_da_gnd(dati, t);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}
} // namespace

bool terreno_altezze_da_rsw(const uint8_t* d, size_t n, TerrenoAltezze& t)
{
	RswStruttura rs;
	if (!rsw_struttura(d, n, rs))
		return false;
	size_t p = 6 + (rs.versione >= 25 ? 5 : rs.versione >= 22 ? 1 : 0) + 40;
	const char* c = reinterpret_cast<const char*>(d + p);
	std::string gnd(c, strnlen(c, 40));
	std::vector<uint8_t> dati;
	if (gnd.empty() || !pnt_leggi_file(("data\\" + gnd).c_str(), dati) || !altezze_sicuro(dati, t)) {
		t = TerrenoAltezze();
		return false;
	}
	return true;
}

bool ombre_modelli_da_rsw_sicuro(const uint8_t* d, size_t n, OmbreModelli& out)
{
	bool ok = modelli_sicuro(d, n, out);
	if (!ok)
		out = OmbreModelli();
	out.modelli_ok = ok;
	// terreno: dal nome del GND nell'intestazione dell'RSW (ini, gnd, gat, src: 40 byte ciascuno)
	RswStruttura rs;
	if (rsw_struttura(d, n, rs)) {
		size_t p = 6 + (rs.versione >= 25 ? 5 : rs.versione >= 22 ? 1 : 0) + 40;
		const char* c = reinterpret_cast<const char*>(d + p);
		std::string gnd(c, strnlen(c, 40));
		std::vector<uint8_t> dati;
		if (!gnd.empty() && pnt_leggi_file(("data\\" + gnd).c_str(), dati))
			terreno_sicuro(dati, out.terreno, out.celle);
	}
	return ok || !out.terreno.empty();
}
