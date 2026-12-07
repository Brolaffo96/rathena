// Project NT: scheda "Effects" (sezione Display) di Project NT Settings (gruppo I, tools/projectnt/client/impostazioni_piano.md):
// animazioni delle skill e notte. Prototipo A scelto da Simone il 07/12/2026.
//
// "Skill animations": "On my character" / "On others" in alto (per tutte le skill), poi la ricerca: si scrive il nome o
// l'id di una skill dei giocatori, la tendina mostra icona, nome e id, un clic la mette nella tabella. Nella tabella
// ogni skill ha lo slider dell'opacita' (0-100%, a passi di 10) e la x per toglierla; sotto Clear all e "n / 100".
// La tabella e' la lista dell'account "anim_skill" ("<id>:<opacita'>"): la usa il server (src/custom/projectnt_buff.hpp),
// che a 0% non manda l'animazione. Fra 10% e 90% la trasparenza la fa la DLL (effetti_opacita.cpp).
// La lista e' una voce Lista nascosta (scheda ""): la disegna il Pezzo qui sotto, non la finestra.
//
// Skill cercabili: tools/projectnt/dll/skill_elenco.inc (generato da tools/projectnt/skill_animazioni.py).
// Icone: data\texture\<interfaccia utente>\item\<nome aegis minuscolo>.bmp, lette con pnt_pezzo_ui("^item\\...")
// la prima volta che servono, poi in memoria. Leggero: la ricerca e' locale (383 skill), niente lavoro a ogni
// fotogramma se non mentre si trascina uno slider.
#include "projectnt.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct SkillInfo {
	int id;
	const char* aegis;
	const char* nome;  // come nel gioco (skillinfolist.lub del client)
	const char* altro; // nome di rAthena se diverso ("" = uguale): la ricerca trova anche questo
};
const SkillInfo SKILL[] = {
#include "skill_elenco.inc"
};
const int N_SKILL = static_cast<int>(sizeof(SKILL) / sizeof(SKILL[0]));

const char* LISTA = "anim_skill"; // = projectnt_buff.hpp
const int MASSIMO = 100;
const int MAX_TROVATI = 8;
const int PASSI = 11; // 0, 10, ..., 100

// Valori delle zone cliccabili (pnt_pezzo_area)
const int A_CAMPO = 1, A_TENDINA = 2, A_SVUOTA = 3, A_TROVATO = 100, A_TOGLI = 200, A_SLIDER = 1000; // A_SLIDER + riga*PASSI + passo

struct Riga {
	int id = 0, op = 0;
	std::string elemento; // come e' nella lista ("29:0")
};

std::string g_testo;
bool g_mostra_lista = false;
std::vector<int> g_trovati; // indici in SKILL
int g_scelta = -1;
RECT g_campo_r = {};
std::vector<Riga> g_righe; // tabella dell'ultimo disegno (in ordine di nome)
int g_trascina = -1;       // riga dello slider che si sta trascinando
int g_op_trascina = 0;

const SkillInfo* skill(int id)
{
	for (const SkillInfo& s : SKILL)
		if (s.id == id)
			return &s;
	return nullptr;
}

const PntIcona* icona(const SkillInfo* s)
{
	if (s == nullptr)
		return nullptr;
	std::string n = std::string("^item\\") + s->aegis;
	std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return pnt_pezzo_ui(n.c_str());
}

std::string minuscolo(std::string t)
{
	std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return t;
}

bool e_numero(const std::string& t)
{
	return !t.empty() && std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
}

void cerca()
{
	g_trovati.clear();
	g_scelta = -1;
	std::string t = g_testo;
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	if (t.empty())
		return;
	if (e_numero(t)) {
		for (int i = 0; i < N_SKILL && static_cast<int>(g_trovati.size()) < MAX_TROVATI; ++i)
			if (std::to_string(SKILL[i].id).rfind(t, 0) == 0)
				g_trovati.push_back(i);
		return;
	}
	t = minuscolo(t);
	// prima quelle il cui nome comincia col testo, poi quelle che lo contengono (nel nome o nel nome aegis)
	for (int giro = 0; giro < 2; ++giro)
		for (int i = 0; i < N_SKILL && static_cast<int>(g_trovati.size()) < MAX_TROVATI; ++i) {
			std::string n = minuscolo(SKILL[i].nome);
			bool inizio = n.rfind(t, 0) == 0;
			bool dentro = n.find(t) != std::string::npos || minuscolo(SKILL[i].aegis).find(t) != std::string::npos
			              || minuscolo(SKILL[i].altro).find(t) != std::string::npos;
			if (giro == 0 ? inizio : (dentro && !inizio))
				g_trovati.push_back(i);
		}
}

void leggi_righe()
{
	g_righe.clear();
	for (const std::string& e : pnt_lista(LISTA)) {
		Riga r;
		r.elemento = e;
		r.id = atoi(e.c_str());
		size_t p = e.find(':');
		r.op = p == std::string::npos ? 0 : std::min(std::max(atoi(e.c_str() + p + 1), 0), 100);
		g_righe.push_back(r);
	}
	std::sort(g_righe.begin(), g_righe.end(), [](const Riga& a, const Riga& b) {
		const SkillInfo* sa = skill(a.id);
		const SkillInfo* sb = skill(b.id);
		return _stricmp(sa ? sa->nome : "", sb ? sb->nome : "") < 0 || (sa == sb && a.id < b.id);
	});
}

bool gia_in_tabella(int id)
{
	for (const std::string& e : pnt_lista(LISTA))
		if (atoi(e.c_str()) == id)
			return true;
	return false;
}

void aggiungi(int i)
{
	if (i < 0 || i >= N_SKILL)
		return;
	g_testo.clear();
	g_trovati.clear();
	g_mostra_lista = false;
	if (!gia_in_tabella(SKILL[i].id))
		pnt_lista_cambia(LISTA, 1, std::to_string(SKILL[i].id) + ":0"); // si parte da 0% = nascosta
}

void imposta_opacita(const Riga& r, int op)
{
	if (op == r.op)
		return;
	if (pnt_lista_cambia(LISTA, 2, r.elemento))
		pnt_lista_cambia(LISTA, 1, std::to_string(r.id) + ":" + std::to_string(op));
}

int disegna(HDC dc, int x0, int x1, int y, bool fuoco)
{
	if (!pnt_impostazioni_server()) {
		RECT t = { x0, y, x1, y + pnt_s(24) };
		pnt_scrivi(dc, t, "Enter the game to choose skills.", tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		return t.bottom;
	}
	RECT campo = { x0, y, x0 + std::min(pnt_s(300), (x1 - x0) / 2), y + pnt_s(28) };
	pnt_campo_testo(dc, campo, g_testo, "Skill name or ID", fuoco, true);
	pnt_pezzo_area(campo, A_CAMPO);
	g_campo_r = campo;
	int fondo = campo.bottom + pnt_s(8);

	leggi_righe();
	int hr = pnt_s(28);
	RECT testa = { x0, fondo, x1, fondo + pnt_s(24) };
	tema_intestazione(dc, testa);
	int wx = pnt_s(28), wop = pnt_s(200), wid = pnt_s(56);
	RECT ht_x = { testa.right - wx, testa.top, testa.right, testa.bottom };
	RECT ht_op = { ht_x.left - wop, testa.top, ht_x.left - pnt_s(8), testa.bottom };
	RECT ht_id = { ht_op.left - wid, testa.top, ht_op.left - pnt_s(12), testa.bottom };
	RECT ht_n = { testa.left + pnt_s(36), testa.top, ht_id.left - pnt_s(8), testa.bottom };
	HFONT fi = pnt_font(12, true);
	COLORREF ci = tema_colore(PntColore::Testo);
	pnt_scrivi(dc, ht_n, "Skill", ci, fi, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	pnt_scrivi(dc, ht_id, "ID", ci, fi, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
	pnt_scrivi(dc, ht_op, "Opacity", ci, fi, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	fondo = testa.bottom;

	if (g_righe.empty()) {
		RECT r = { x0 + pnt_s(10), fondo, x1, fondo + hr };
		pnt_scrivi(dc, r, "Search a skill above to add it.", tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		fondo = r.bottom;
	}
	for (size_t k = 0; k < g_righe.size(); ++k) {
		const Riga& r = g_righe[k];
		const SkillInfo* s = skill(r.id);
		RECT rr = { x0, fondo, x1, fondo + hr };
		tema_riga(dc, rr, static_cast<int>(k), false);
		if (const PntIcona* ic = icona(s))
			pnt_disegna_icona(dc, rr.left + pnt_s(8), rr.top + (hr - pnt_s(22)) / 2, pnt_s(22), ic);
		RECT rn = { ht_n.left, rr.top, ht_n.right, rr.bottom };
		RECT ri = { ht_id.left, rr.top, ht_id.right, rr.bottom };
		std::string nome = s != nullptr ? s->nome : "Skill " + std::to_string(r.id);
		pnt_scrivi(dc, rn, nome.c_str(), tema_colore(PntColore::Testo), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		pnt_scrivi(dc, ri, std::to_string(r.id).c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

		// Slider: PASSI zone cliccabili affiancate (un clic o un trascinamento sceglie il passo sotto il mouse)
		int op = g_trascina == static_cast<int>(k) ? g_op_trascina : r.op;
		RECT bin = { ht_op.left + pnt_s(8), rr.top, ht_op.right - pnt_s(56), rr.bottom };
		int base = A_SLIDER + static_cast<int>(k) * PASSI;
		bool sopra = false;
		bool trascinata = g_trascina == static_cast<int>(k);
		int w = bin.right - bin.left;
		for (int p = 0; p < PASSI; ++p) {
			RECT z = { bin.left + w * (2 * p - 1) / (2 * (PASSI - 1)), rr.top, bin.left + w * (2 * p + 1) / (2 * (PASSI - 1)), rr.bottom };
			if (p == 0)
				z.left = bin.left - pnt_s(8);
			if (p == PASSI - 1)
				z.right = bin.right + pnt_s(8);
			if (trascinata) { // mentre si trascina le zone vanno oltre la riga e lo slider: il mouse puo' uscirne
				z.top = -100000;
				z.bottom = 100000;
				if (p == 0)
					z.left = -100000;
				if (p == PASSI - 1)
					z.right = 100000;
			}
			pnt_pezzo_area(z, base + p);
			bool qui = pnt_pezzo_sopra(base + p); // risponde solo durante il disegno del Pezzo: qui, non in fotogramma()
			sopra |= qui;
			if (trascinata && qui)
				g_op_trascina = p * 10;
		}
		op = trascinata ? g_op_trascina : r.op;
		tema_slitta(dc, bin, op / 100.0f, sopra || trascinata, true);
		RECT rp = { bin.right + pnt_s(10), rr.top, ht_op.right, rr.bottom };
		std::string pc = op == 0 ? "Hidden" : std::to_string(op) + "%";
		pnt_scrivi(dc, rp, pc.c_str(), op == 0 ? tema_colore(PntColore::Rosso) : tema_colore(PntColore::Testo), pnt_font(12, op == 0),
		           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		RECT rx = { ht_x.left, rr.top, ht_x.right, rr.bottom };
		int vx = A_TOGLI + static_cast<int>(k);
		pnt_scrivi(dc, rx, "x", tema_colore(PntColore::Rosso), pnt_font(pnt_pezzo_sopra(vx) ? 15 : 13, true), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		pnt_pezzo_area(rx, vx);
		fondo = rr.bottom;
	}

	RECT piede = { x0, fondo + pnt_s(6), x1, fondo + pnt_s(30) };
	RECT sv = { piede.left, piede.top, piede.left + pnt_s(80), piede.bottom };
	if (!g_righe.empty()) {
		tema_bottone(dc, sv, "Clear all", pnt_pezzo_sopra(A_SVUOTA) ? PntStato::Sopra : PntStato::Normale, false);
		pnt_pezzo_area(sv, A_SVUOTA);
	}
	std::string conto = std::to_string(g_righe.size()) + " / " + std::to_string(MASSIMO);
	pnt_scrivi(dc, piede, conto.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
	return piede.bottom;
}

// Tendina delle skill trovate: sopra a tutto (pezzo_sopra), come la ricerca dei mostri della scheda Loot
void sopra(HDC dc, const RECT& pagina, const RECT& finestra)
{
	RECT vis;
	if (!pnt_impostazioni_server() || !IntersectRect(&vis, &g_campo_r, &pagina) || !g_mostra_lista || g_testo.empty())
		return;
	int hr = pnt_s(26);
	int w = std::max<int>(g_campo_r.right - g_campo_r.left, pnt_s(360));
	int righe = static_cast<int>(g_trovati.size());
	RECT box = { g_campo_r.left, g_campo_r.bottom + pnt_s(2), g_campo_r.left + w, g_campo_r.bottom + pnt_s(2) + std::max(righe, 1) * hr + pnt_s(4) };
	if (box.bottom > finestra.bottom - pnt_s(4))
		OffsetRect(&box, 0, g_campo_r.top - pnt_s(2) - box.bottom);
	tema_tendina(dc, box);
	pnt_pezzo_area(box, A_TENDINA);
	if (righe == 0) {
		RECT r = { box.left + pnt_s(8), box.top + pnt_s(2), box.right - pnt_s(8), box.top + pnt_s(2) + hr };
		pnt_scrivi(dc, r, "No player skill found.", tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
		return;
	}
	for (int k = 0; k < righe; ++k) {
		const SkillInfo& s = SKILL[g_trovati[k]];
		RECT rr = { box.left + 1, box.top + pnt_s(2) + k * hr, box.right - 1, box.top + pnt_s(2) + (k + 1) * hr };
		int val = A_TROVATO + k;
		tema_riga(dc, rr, k, k == g_scelta || pnt_pezzo_sopra(val));
		if (const PntIcona* ic = icona(&s))
			pnt_disegna_icona(dc, rr.left + pnt_s(6), rr.top + (hr - pnt_s(20)) / 2, pnt_s(20), ic);
		RECT ri = { rr.right - pnt_s(60), rr.top, rr.right - pnt_s(8), rr.bottom };
		RECT rn = { rr.left + pnt_s(34), rr.top, ri.left - pnt_s(6), rr.bottom };
		bool c = gia_in_tabella(s.id);
		std::string nome = std::string(s.nome) + (c ? "  (added)" : "");
		pnt_scrivi(dc, rn, nome.c_str(), c ? tema_spento() : tema_colore(PntColore::Testo), pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		pnt_scrivi(dc, ri, std::to_string(s.id).c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		pnt_pezzo_area(rr, val);
	}
}

bool clic(int valore)
{
	if (valore == A_CAMPO) {
		g_mostra_lista = true;
		return true;
	}
	if (valore == A_TENDINA)
		return true;
	if (valore >= A_TROVATO && valore < A_TROVATO + MAX_TROVATI) {
		size_t k = static_cast<size_t>(valore - A_TROVATO);
		if (k < g_trovati.size())
			aggiungi(g_trovati[k]);
		return false;
	}
	if (valore == A_SVUOTA) {
		std::vector<std::string> tutti = pnt_lista(LISTA);
		for (const std::string& e : tutti)
			pnt_lista_cambia(LISTA, 2, e);
		return false;
	}
	if (valore >= A_TOGLI && valore < A_TOGLI + MASSIMO) {
		size_t k = static_cast<size_t>(valore - A_TOGLI);
		if (k < g_righe.size())
			pnt_lista_cambia(LISTA, 2, g_righe[k].elemento);
		return false;
	}
	if (valore >= A_SLIDER) {
		int k = (valore - A_SLIDER) / PASSI;
		if (k < static_cast<int>(g_righe.size())) {
			g_trascina = k;
			g_op_trascina = ((valore - A_SLIDER) % PASSI) * 10;
			pnt_ridisegna();
		}
		return false;
	}
	return false;
}

bool tasto(UINT msg, WPARAM wp)
{
	if (msg == WM_KEYDOWN) {
		if (wp == VK_BACK && !g_testo.empty()) {
			g_testo.pop_back();
			g_mostra_lista = true;
			cerca();
		} else if (wp == VK_DOWN && !g_trovati.empty()) {
			g_mostra_lista = true;
			g_scelta = std::min(g_scelta + 1, static_cast<int>(g_trovati.size()) - 1);
		} else if (wp == VK_UP && !g_trovati.empty()) {
			g_scelta = std::max(g_scelta - 1, -1);
		} else if (wp == VK_RETURN) {
			if (!g_trovati.empty())
				aggiungi(g_trovati[g_scelta >= 0 ? g_scelta : 0]);
		} else if (wp == VK_ESCAPE) {
			if (g_testo.empty())
				return false; // lascia il campo
			g_testo.clear();
			g_trovati.clear();
			g_scelta = -1;
		}
	} else if (msg == WM_CHAR && wp >= 32 && wp < 127 && g_testo.size() < 23) {
		g_testo += static_cast<char>(wp);
		g_mostra_lista = true;
		cerca();
	}
	return true;
}

// Solo mentre si trascina uno slider: si ridisegna a ogni fotogramma (il passo sotto il mouse lo sceglie disegna(),
// l'unico momento in cui pnt_pezzo_sopra risponde); al rilascio si salva (una volta)
void fotogramma()
{
	if (g_trascina < 0)
		return;
	int k = g_trascina;
	if (k >= static_cast<int>(g_righe.size())) {
		g_trascina = -1;
		return;
	}
	pnt_ridisegna();
	if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
		Riga r = g_righe[k];
		g_trascina = -1;
		imposta_opacita(r, g_op_trascina);
		pnt_ridisegna();
	}
}

} // namespace

void voci_buff_avvio()
{
	opacita_avvio(); // ganci del disegno: trasparenza fra 10% e 90% (effetti_opacita.cpp)
	PntVoce v;
	v.scheda = "Effects";
	v.gruppo = "Skill animations";
	v.dove = PntSalva::Account;
	v.predefinito = 1;
	v.chiave = "anim_su_me";
	v.titolo = "On my character";
	v.aiuto = "Skills I use and skills used on me.";
	pnt_voce(v);
	v.chiave = "anim_su_altri";
	v.titolo = "On others";
	v.aiuto = "Skills of other players and monsters.";
	pnt_voce(v);

	// La tabella: lista dell'account, nascosta (scheda vuota), disegnata dal Pezzo
	v = PntVoce();
	v.scheda = "";
	v.chiave = LISTA;
	v.titolo = "Skill animations";
	v.tipo = PntVoceTipo::Lista;
	v.dove = PntSalva::Account;
	v.massimo = MASSIMO;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Effects";
	v.gruppo = "Skill animations";
	v.chiave = "anim_skill_pezzo";
	v.titolo = "Find a skill";
	v.aiuto = "0% hides the animation: the skill still works and buff icons stay. 10-90% makes it see-through.";
	v.tipo = PntVoceTipo::Pezzo;
	v.dove = PntSalva::PC; // non salva niente (la tabella e' la lista qui sopra)
	v.pezzo_disegna = disegna;
	v.pezzo_clic = clic;
	v.pezzo_tasto = tasto;
	v.pezzo_fotogramma = fotogramma;
	v.pezzo_sopra = sopra;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Effects";
	v.gruppo = "Day and night";
	v.dove = PntSalva::Account;
	v.chiave = "notte_spenta";
	v.titolo = "Hide the night";
	v.aiuto = "The screen never gets dark at night. Only for you.";
	pnt_voce(v);
}
