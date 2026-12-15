// Project NT: scheda Casts di Project NT Settings (gruppo P, 15/12/2026).
//
// Mentre qualcuno lancia una skill a terra con un tempo di lancio, a terra si vede l'area che verra' colpita e si
// riempie fino alla fine del lancio. Il server (src/custom/projectnt_lanci.hpp) manda ZC_LANCIO con chi lancia, il tipo
// (0 mostro, 1 io, 2 un altro), la skill, il centro, la durata del lancio e le celle vere della skill; ZC_LANCIO_VIA se
// il lancio si interrompe. Il disegno usa le piastrelle del mercato (celle.cpp chiama lanci_disegna).
//
// Stili: Off (niente), Classic (tutta l'area, sempre piu' intensa), Grow from centre (si riempie dal centro verso i bordi), Clock
// (si riempie girando come una lancetta, da nord in senso orario). Le celle non ancora riempite restano tenui, cosi'
// l'area intera si vede subito. "Line at the fill front": le celle sul bordo che avanza sono piu' chiare. "Flash when
// it hits": a fine lancio l'area lampeggia e sparisce.
#include "projectnt.hpp"

#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace {

const uint16_t ZC_LANCIO = 43, ZC_LANCIO_VIA = 44;
const DWORD LAMPO_MS = 350;
const float PI = 3.14159265f;

struct Cella {
	int8_t dx, dy;
	float pos; // 0..1: quando si riempie (Grow from centre: distanza dal centro, Clock: angolo)
	float ang;
};

struct Lancio {
	uint8_t tipo = 0;
	int x = 0, y = 0;
	DWORD inizio = 0, durata = 1;
	std::vector<Cella> celle;
};
std::unordered_map<uint32_t, Lancio> g_lanci;
int g_errori = 0;

bool mostra(uint8_t tipo)
{
	switch (tipo) {
		case 0: return pnt_impostazione("lanci_mostri") != 0;
		case 1: return pnt_impostazione("lanci_miei") != 0;
		default: return pnt_impostazione("lanci_altri") != 0;
	}
}

uint32_t argb(float alfa, int rgb)
{
	int a = static_cast<int>(alfa * 255.0f + 0.5f);
	a = a < 0 ? 0 : a > 255 ? 255 : a;
	return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(rgb) & 0xFFFFFF);
}

// colore piu' chiaro (verso il bianco) per la linea del fronte e il lampo
int chiaro(int rgb, float t)
{
	int r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
	r += static_cast<int>((255 - r) * t);
	g += static_cast<int>((255 - g) * t);
	b += static_cast<int>((255 - b) * t);
	return (r << 16) | (g << 8) | b;
}

void disegna()
{
	if (g_lanci.empty())
		return;
	DWORD ora = GetTickCount();
	int stile = pnt_impostazione("lanci_modo") - 1; // 0 = Off
	if (stile < 0) {
		g_lanci.clear();
		return;
	}
	float opacita = pnt_impostazione("lanci_opacita") / 100.0f;
	bool linea = pnt_impostazione("lanci_linea") != 0;
	bool lampo = pnt_impostazione("lanci_lampo") != 0;
	for (auto it = g_lanci.begin(); it != g_lanci.end();) {
		const Lancio& l = it->second;
		DWORD passato = ora - l.inizio;
		DWORD fine = l.durata + (lampo ? LAMPO_MS : 0);
		if (passato >= fine) {
			it = g_lanci.erase(it);
			continue;
		}
		if (!mostra(l.tipo)) {
			++it;
			continue;
		}
		int colore = pnt_impostazione(l.tipo == 0 ? "lanci_colore_mostri" : "lanci_colore_giocatori");
		if (passato >= l.durata) { // lampo: chiaro e pieno, poi svanisce
			float t = 1.0f - static_cast<float>(passato - l.durata) / LAMPO_MS;
			uint32_t c = argb(opacita * t, chiaro(colore, 0.6f));
			for (const Cella& k : l.celle)
				celle_disegna_cella(l.x + k.dx, l.y + k.dy, c);
			++it;
			continue;
		}
		float p = static_cast<float>(passato) / l.durata;
		uint32_t tenue = argb(opacita * 0.25f, colore);
		uint32_t pieno = argb(opacita, colore);
		uint32_t fronte = argb(opacita, chiaro(colore, 0.55f));
		float spessore = 0.12f; // larghezza del fronte, in frazione dell'area
		for (const Cella& k : l.celle) {
			uint32_t c;
			if (stile == 0) { // Classic: tutta l'area, dal tenue al pieno
				c = argb(opacita * (0.25f + 0.75f * p), colore);
			} else {
				float v = stile == 1 ? k.pos : k.ang;
				if (v > p)
					c = tenue;
				else
					c = (linea && p - v < spessore && p < 1.0f) ? fronte : pieno;
			}
			celle_disegna_cella(l.x + k.dx, l.y + k.dy, c);
		}
		++it;
	}
}

} // namespace

// celle.cpp, durante il disegno del mondo
void lanci_disegna()
{
	__try {
		disegna();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (++g_errori <= 5)
			pnt_log("lanci: errore nel disegno (0x%08lX), fotogramma saltato", GetExceptionCode());
	}
}

// pacchetti.cpp: ZC_LANCIO / ZC_LANCIO_VIA dal server
void lanci_pacchetto(uint16_t tipo, const char* dati, int n)
{
	if (tipo == ZC_LANCIO_VIA) {
		if (n >= 4) {
			uint32_t chi;
			memcpy(&chi, dati, 4);
			g_lanci.erase(chi);
		}
		return;
	}
	if (tipo != ZC_LANCIO || n < 17)
		return;
	uint32_t chi, durata;
	int16_t x, y;
	uint16_t quante;
	memcpy(&chi, dati, 4);
	memcpy(&x, dati + 7, 2);
	memcpy(&y, dati + 9, 2);
	memcpy(&durata, dati + 11, 4);
	memcpy(&quante, dati + 15, 2);
	if (n < 17 + quante * 2 || durata == 0)
		return;
	Lancio l;
	l.tipo = static_cast<uint8_t>(dati[4]);
	l.x = x;
	l.y = y;
	l.inizio = GetTickCount();
	l.durata = durata;
	int lontana = 0;
	for (int i = 0; i < quante; ++i) {
		Cella k = { static_cast<int8_t>(dati[17 + i * 2]), static_cast<int8_t>(dati[18 + i * 2]), 0.0f, 0.0f };
		int d = std::max(std::abs(k.dx), std::abs(k.dy));
		lontana = std::max(lontana, d);
		// angolo da nord (y in su) in senso orario, 0..1
		float a = (k.dx == 0 && k.dy == 0) ? 0.0f : std::atan2(static_cast<float>(k.dx), static_cast<float>(k.dy));
		if (a < 0.0f)
			a += 2.0f * PI;
		k.ang = a / (2.0f * PI);
		l.celle.push_back(k);
	}
	for (Cella& k : l.celle) // distanza "quadrata" dal centro: le aree quadrate crescono come quadrati
		k.pos = lontana == 0 ? 0.0f : static_cast<float>(std::max(std::abs(k.dx), std::abs(k.dy))) / (lontana + 1);
	if (g_lanci.size() > 500)
		g_lanci.clear();
	g_lanci[chi] = std::move(l);
}

void lanci_mappa_cambiata()
{
	g_lanci.clear();
}

void lanci_avvio()
{
	const char* S = "Casts";
	const char* G = "Cast indicator";
	auto voce = [&](const char* chiave, const char* titolo, PntVoceTipo tipo, int predefinito) {
		PntVoce v;
		v.scheda = S;
		v.gruppo = G;
		v.chiave = chiave;
		v.titolo = titolo;
		v.tipo = tipo;
		v.predefinito = predefinito;
		v.dove = PntSalva::Personaggio;
		return v;
	};

	PntVoce v = voce("lanci_modo", "Style", PntVoceTipo::Scelta, 2);
	v.aiuto = "While a ground skill is being cast, the cells it will hit fill up until it lands.";
	v.scelte = { "Off", "Classic", "Grow from centre", "Clock" };
	pnt_voce(v);

	v = voce("lanci_mostri", "Monsters", PntVoceTipo::Spunta, 1);
	pnt_voce(v);
	v = voce("lanci_miei", "My skills", PntVoceTipo::Spunta, 1);
	v.accanto = true;
	pnt_voce(v);
	v = voce("lanci_altri", "Other players", PntVoceTipo::Spunta, 1);
	pnt_voce(v);

	v = voce("lanci_colore_mostri", "Monster color", PntVoceTipo::Colore, 0xFF0000);
	pnt_voce(v);
	v = voce("lanci_colore_giocatori", "Player color", PntVoceTipo::Colore, 0x0090FF);
	pnt_voce(v);

	v = voce("lanci_opacita", "Opacity", PntVoceTipo::Cursore, 75);
	v.minimo = 10;
	v.massimo = 100;
	v.passo = 5;
	v.unita = "%";
	pnt_voce(v);

	v = voce("lanci_lampo", "Flash when it hits", PntVoceTipo::Spunta, 0);
	pnt_voce(v);
	v = voce("lanci_linea", "Line at the fill front", PntVoceTipo::Spunta, 1);
	v.accanto = true;
	pnt_voce(v);
}
