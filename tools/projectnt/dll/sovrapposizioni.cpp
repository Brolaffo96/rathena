// Project NT: scheda Overlays di Project NT Settings (gruppo O, 15/12/2026).
//
// Tre disegni sul terreno, con le stesse piastrelle delle celle del mercato (celle.cpp, scelta di Simone: piu' belle
// dei trattini di MyRO):
// - Square: il bordo di un quadrato di N x N celle intorno al proprio personaggio (es. 15 x 15 per sapere fin dove
//   arriva Venom Splasher). Lato scelto dal giocatore (0 = spento), colore suo.
// - Circle: il bordo di un cerchio di raggio R celle intorno al personaggio (es. la portata dell'arco dell'Hunter).
// - AoE cells: ogni cella coperta da una skill a terra (Storm Gust, Fire Wall, trappole visibili, ...) piena e
//   semitrasparente. Le celle arrivano dal server con ZC_SKILL_ENTRY5 (0x09ca: x, y, raggio, visibile) e spariscono
//   con ZC_SKILL_DISAPPEAR (0x0120) o al cambio di mappa; le trappole nascoste (visibile = 0) non si disegnano.
//
// La cella del personaggio viene dai piedi del personaggio nel mondo ([attore + 0x10] x, [+ 0x18] z) e dal terreno
// (C3dGround15: [+8] larghezza e [+0xc] altezza in quadrati del GND, [+0x10] lato del quadrato = 10 unita', 2 celle
// per lato): e' il contrario di 0x656630, la funzione del client che da' gli angoli di una cella.
#include "projectnt.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

struct Area {
	int16_t x = 0, y = 0;
	uint8_t raggio = 0;
};
std::unordered_map<uint32_t, Area> g_aree; // id dell'unita' -> cella

// Unita' che non sono un pericolo: portali di Warp Portal e unita' finte degli effetti
bool da_saltare(uint32_t tipo)
{
	return tipo == 0x7e || tipo == 0x80 || tipo == 0x81;
}

int g_ultimo_pg_x = -1, g_ultimo_pg_y = -1;
int g_errori = 0;

// cella del proprio personaggio (false se non c'e')
bool cella_personaggio(uintptr_t mondo, uintptr_t terreno, int& cx, int& cy)
{
	auto pg = *reinterpret_cast<uintptr_t*>(mondo + 0x2c);
	if (pg < 0x10000)
		return false;
	float x = *reinterpret_cast<float*>(pg + 0x10);
	float z = *reinterpret_cast<float*>(pg + 0x18);
	int larghezza = *reinterpret_cast<int*>(terreno + 8);
	int altezza = *reinterpret_cast<int*>(terreno + 0xc);
	float lato = *reinterpret_cast<float*>(terreno + 0x10);
	if (!std::isfinite(x) || !std::isfinite(z) || !(lato > 0.0f) || larghezza <= 0 || altezza <= 0)
		return false;
	float mezza = lato / 2.0f;
	cx = static_cast<int>(std::floor(x / mezza)) + (larghezza / 2) * 2;
	cy = static_cast<int>(std::floor(z / mezza)) + (altezza / 2) * 2;
	if (cx < 0 || cy < 0 || cx >= larghezza * 2 || cy >= altezza * 2)
		return false;
	if (cx != g_ultimo_pg_x || cy != g_ultimo_pg_y) {
		g_ultimo_pg_x = cx;
		g_ultimo_pg_y = cy;
		static int n = 0;
		if (++n <= 3)
			pnt_log("sovrapposizioni: personaggio sulla cella %d, %d (mondo %.1f, %.1f)", cx, cy, x, z);
	}
	return true;
}

// opacita' in % (voce) -> alfa 0-255
int alfa(const char* chiave)
{
	int p = pnt_impostazione(chiave);
	p = p < 10 ? 10 : p > 100 ? 100 : p;
	return p * 255 / 100;
}

uint32_t argb(int alfa, int colore)
{
	return (static_cast<uint32_t>(alfa) << 24) | (static_cast<uint32_t>(colore) & 0xFFFFFF);
}

// Bordo del quadrato di lato `lato` (dispari) intorno a (cx, cy)
void quadrato(int cx, int cy, int lato, uint32_t colore)
{
	int r = lato / 2;
	for (int d = -r; d <= r; ++d) {
		celle_disegna_cella(cx + d, cy - r, colore);
		celle_disegna_cella(cx + d, cy + r, colore);
		if (d != -r && d != r) {
			celle_disegna_cella(cx - r, cy + d, colore);
			celle_disegna_cella(cx + r, cy + d, colore);
		}
	}
}

bool nel_cerchio(int dx, int dy, int r)
{
	return dx * dx + dy * dy <= r * r + r; // + r: bordo piu' tondo (niente punte di una cella sugli assi)
}

// Bordo del cerchio di raggio r: celle dentro con almeno una vicina (sopra, sotto, destra, sinistra) fuori
void cerchio(int cx, int cy, int r, uint32_t colore)
{
	for (int dy = -r; dy <= r; ++dy)
		for (int dx = -r; dx <= r; ++dx) {
			if (!nel_cerchio(dx, dy, r))
				continue;
			if (nel_cerchio(dx + 1, dy, r) && nel_cerchio(dx - 1, dy, r) && nel_cerchio(dx, dy + 1, r) &&
			    nel_cerchio(dx, dy - 1, r))
				continue;
			celle_disegna_cella(cx + dx, cy + dy, colore);
		}
}

void disegna(uintptr_t mondo, uintptr_t terreno)
{
	if (pnt_impostazione("sovr_aoe") != 0 && !g_aree.empty()) {
		uint32_t colore = argb(alfa("sovr_aoe_opacita"), pnt_impostazione("sovr_aoe_colore"));
		// ogni cella una volta sola: le unita' di alcune skill (Lord of Vermilion, ...) hanno un raggio e si
		// sovrappongono, e disegnando due volte la stessa cella la trasparenza si sommava (centro piu' scuro)
		static std::vector<uint32_t> celle;
		celle.clear();
		for (const auto& u : g_aree) {
			int r = u.second.raggio;
			for (int dy = -r; dy <= r; ++dy)
				for (int dx = -r; dx <= r; ++dx) {
					int x = u.second.x + dx, y = u.second.y + dy;
					if (x >= 0 && y >= 0 && x < 0x10000 && y < 0x10000)
						celle.push_back(static_cast<uint32_t>(x) << 16 | static_cast<uint32_t>(y));
				}
		}
		std::sort(celle.begin(), celle.end());
		celle.erase(std::unique(celle.begin(), celle.end()), celle.end());
		int disegnate = 0;
		for (uint32_t c : celle)
			if (++disegnate <= 3000)
				celle_disegna_cella(static_cast<int>(c >> 16), static_cast<int>(c & 0xFFFF), colore);
	}
	int lato = pnt_impostazione("sovr_quadrato");
	int raggio = pnt_impostazione("sovr_cerchio");
	if (lato <= 0 && raggio <= 0)
		return;
	int cx, cy;
	if (!cella_personaggio(mondo, terreno, cx, cy))
		return;
	if (lato > 0)
		quadrato(cx, cy, lato | 1, argb(alfa("sovr_quadrato_opacita"), pnt_impostazione("sovr_quadrato_colore")));
	if (raggio > 0)
		cerchio(cx, cy, raggio, argb(alfa("sovr_cerchio_opacita"), pnt_impostazione("sovr_cerchio_colore")));
}

// Testo dei cursori: cosa rappresenta il numero (Simone, 15/12/2026)
std::string testo_quadrato(int lato)
{
	return std::to_string(lato) + " (" + std::to_string(lato) + " x " + std::to_string(lato) + " cells)";
}

std::string testo_cerchio(int raggio)
{
	return std::to_string(raggio) + " (radius " + std::to_string(raggio) + (raggio == 1 ? " cell)" : " cells)");
}

} // namespace

// celle.cpp, durante il disegno del mondo (dopo i controlli su vista, mondo e terreno)
void sovrapposizioni_disegna(uintptr_t mondo, uintptr_t terreno)
{
	__try {
		disegna(mondo, terreno);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (++g_errori <= 5)
			pnt_log("sovrapposizioni: errore nel disegno (0x%08lX), fotogramma saltato", GetExceptionCode());
	}
}

// pacchetti.cpp: ogni pacchetto del server prima che lo veda il gioco
void sovrapposizioni_pacchetto(const char* buf, int n)
{
	if (n < 2)
		return;
	uint16_t id;
	memcpy(&id, buf, 2);
	switch (id) {
	case 0x09ca: { // ZC_SKILL_ENTRY5: id.W len.W unita'.L creatore.L x.W y.W tipo.L raggio.B visibile.B livello.B
		if (n < 22)
			return;
		uint32_t uid, tipo;
		Area a;
		memcpy(&uid, buf + 4, 4);
		memcpy(&a.x, buf + 12, 2);
		memcpy(&a.y, buf + 14, 2);
		memcpy(&tipo, buf + 16, 4);
		int raggio = static_cast<int8_t>(buf[20]);
		bool visibile = buf[21] != 0;
		if (!visibile || da_saltare(tipo)) {
			g_aree.erase(uid);
			return;
		}
		a.raggio = static_cast<uint8_t>(raggio < 0 ? 0 : raggio > 7 ? 7 : raggio);
		if (g_aree.size() > 5000)
			g_aree.clear();
		g_aree[uid] = a;
		return;
	}
	case 0x0120: { // ZC_SKILL_DISAPPEAR: id.W unita'.L
		if (n < 6)
			return;
		uint32_t uid;
		memcpy(&uid, buf + 2, 4);
		g_aree.erase(uid);
		return;
	}
	case 0x0091: // cambio di mappa: le unita' della mappa vecchia spariscono
	case 0x0092:
	case 0x0ac7:
		g_aree.clear();
		return;
	default:
		return;
	}
}

void sovrapposizioni_avvio()
{
	PntVoce v;
	v.scheda = "Overlays";
	v.gruppo = "Ground skills";
	v.chiave = "sovr_aoe";
	v.titolo = "AoE cells";
	v.aiuto = "Light up every cell covered by a ground skill or a visible trap.";
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ground skills";
	v.chiave = "sovr_aoe_colore";
	v.titolo = "Color";
	v.tipo = PntVoceTipo::Colore;
	v.genitore = "sovr_aoe";
	v.predefinito = 0xFF00FF;
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ground skills";
	v.chiave = "sovr_aoe_opacita";
	v.titolo = "Opacity";
	v.tipo = PntVoceTipo::Cursore;
	v.genitore = "sovr_aoe";
	v.predefinito = 45;
	v.minimo = 10;
	v.massimo = 100;
	v.passo = 5;
	v.unita = "%";
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ranges around you";
	v.chiave = "sovr_quadrato";
	v.titolo = "Square";
	v.aiuto = "Border of a square of cells around your character (e.g. 15 x 15). Off = no square.";
	v.tipo = PntVoceTipo::Cursore;
	v.tacche = { 0, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31 };
	v.minimo = 0;
	v.massimo = 31;
	v.zero = "Off";
	v.testo = &testo_quadrato;
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ranges around you";
	v.chiave = "sovr_quadrato_colore";
	v.titolo = "Color";
	v.tipo = PntVoceTipo::Colore;
	v.genitore = "sovr_quadrato";
	v.predefinito = 0xFFFF00;
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ranges around you";
	v.chiave = "sovr_quadrato_opacita";
	v.titolo = "Opacity";
	v.tipo = PntVoceTipo::Cursore;
	v.genitore = "sovr_quadrato";
	v.predefinito = 75;
	v.minimo = 10;
	v.massimo = 100;
	v.passo = 5;
	v.unita = "%";
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ranges around you";
	v.chiave = "sovr_cerchio";
	v.titolo = "Circle";
	v.aiuto = "Border of a circle around your character, radius in cells (e.g. 9 for a bow). Off = no circle.";
	v.tipo = PntVoceTipo::Cursore;
	v.minimo = 0;
	v.massimo = 15;
	v.zero = "Off";
	v.testo = &testo_cerchio;
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ranges around you";
	v.chiave = "sovr_cerchio_colore";
	v.titolo = "Color";
	v.tipo = PntVoceTipo::Colore;
	v.genitore = "sovr_cerchio";
	v.predefinito = 0x00E0E0;
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Overlays";
	v.gruppo = "Ranges around you";
	v.chiave = "sovr_cerchio_opacita";
	v.titolo = "Opacity";
	v.tipo = PntVoceTipo::Cursore;
	v.genitore = "sovr_cerchio";
	v.predefinito = 75;
	v.minimo = 10;
	v.massimo = 100;
	v.passo = 5;
	v.unita = "%";
	v.dove = PntSalva::Personaggio;
	pnt_voce(v);
}
