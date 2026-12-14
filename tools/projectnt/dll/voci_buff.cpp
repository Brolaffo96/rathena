// Project NT: scheda "Effects" (sezione Display) di Project NT Settings (gruppo I, tools/projectnt/client/impostazioni_piano.md):
// animazioni delle skill, aree a terra e notte. Prototipo A scelto da Simone il 07/12/2026.
//
// "Skill animations": "On my character" / "On others" in alto (per tutte le skill), poi la ricerca: si scrive il nome o
// l'id di una skill dei giocatori, la tendina mostra icona, nome e id, un clic la mette nella tabella. Nella tabella
// ogni skill ha lo slider dell'opacita' (0-100%, a passi di 10) e la x per toglierla; sotto Clear all e "n / 100".
// La tabella e' la lista dell'account "anim_skill" ("<id>:<opacita'>"): la usa il server (src/custom/projectnt_buff.hpp),
// che a 0% non manda l'animazione. Fra 10% e 90% la trasparenza la fa la DLL (effetti_opacita.cpp).
// "Ground skills" (Simone, 07/12/2026): uguale, ma per le aree a terra (Magnus, Pneuma, Land Protector...): "Placed by
// me" / "Placed by others", lista "anim_terra", slider da 10% (un'area a terra non si nasconde: serve per giocare; le
// trappole non ci sono proprio). Solo DLL (effetti_opacita.cpp), il server non c'entra.
// Le liste sono voci Lista nascoste (scheda ""): le disegnano i Pezzi qui sotto, non la finestra.
//
// Skill cercabili: tools/projectnt/dll/skill_elenco.inc e skill_terra.inc (generati da tools/projectnt/skill_animazioni.py).
// Icone: data\texture\<interfaccia utente>\item\<nome aegis minuscolo>.bmp, lette con pnt_pezzo_ui("^item\\...")
// la prima volta che servono, poi in memoria. Leggero: la ricerca e' locale, niente lavoro a ogni fotogramma se non
// mentre si trascina uno slider.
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
	int unita = 0, unita2 = 0; // solo skill_terra.inc (le usa effetti_opacita.cpp)
};
const SkillInfo SKILL[] = {
#include "skill_elenco.inc"
};
const SkillInfo TERRA[] = {
#include "skill_terra.inc"
};

const int MAX_TROVATI = 8;
const int PASSI = 11; // 0, 10, ..., 100

// Valori delle zone cliccabili (pnt_pezzo_area)
const int A_CAMPO = 1, A_TENDINA = 2, A_SVUOTA = 3, A_TROVATO = 100, A_TOGLI = 200, A_SLIDER = 1000; // A_SLIDER + riga*PASSI + passo

struct Riga {
	int id = 0, op = 0;
	std::string elemento; // come e' nella lista ("29:0")
};

std::string minuscolo(std::string t)
{
	std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return t;
}

bool e_numero(const std::string& t)
{
	return !t.empty() && std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
}

const PntIcona* icona(const SkillInfo* s)
{
	if (s == nullptr)
		return nullptr;
	return pnt_pezzo_ui(minuscolo(std::string("^item\\") + s->aegis).c_str());
}

// Una sezione: ricerca + tabella con lo slider dell'opacita'
struct Tabella {
	const SkillInfo* elenco;
	int n;
	const char* lista;     // lista dell'account "<id>:<opacita'>"
	int massimo;           // elementi
	int minimo;            // opacita' minima (0 = si puo' nascondere)
	int iniziale;          // opacita' di una skill appena aggiunta
	const char* nessuna;   // tendina vuota

	std::string testo;
	bool mostra_lista = false;
	std::vector<int> trovati; // indici in elenco
	int scelta = -1;
	RECT campo_r = {};
	std::vector<Riga> righe; // tabella dell'ultimo disegno (in ordine di nome)
	int trascina = -1;       // riga dello slider che si sta trascinando
	int op_trascina = 0;

	const SkillInfo* skill(int id) const
	{
		for (int i = 0; i < n; ++i)
			if (elenco[i].id == id)
				return &elenco[i];
		return nullptr;
	}

	int passo_op(int p) const { return std::max(p * 10, minimo); }

	void cerca()
	{
		trovati.clear();
		scelta = -1;
		std::string t = testo;
		while (!t.empty() && t.back() == ' ')
			t.pop_back();
		if (t.empty())
			return;
		if (e_numero(t)) {
			for (int i = 0; i < n && static_cast<int>(trovati.size()) < MAX_TROVATI; ++i)
				if (std::to_string(elenco[i].id).rfind(t, 0) == 0)
					trovati.push_back(i);
			return;
		}
		t = minuscolo(t);
		// prima quelle il cui nome comincia col testo, poi quelle che lo contengono (nel nome o nel nome aegis)
		for (int giro = 0; giro < 2; ++giro)
			for (int i = 0; i < n && static_cast<int>(trovati.size()) < MAX_TROVATI; ++i) {
				std::string nm = minuscolo(elenco[i].nome);
				bool inizio = nm.rfind(t, 0) == 0;
				bool dentro = nm.find(t) != std::string::npos || minuscolo(elenco[i].aegis).find(t) != std::string::npos
				              || minuscolo(elenco[i].altro).find(t) != std::string::npos;
				if (giro == 0 ? inizio : (dentro && !inizio))
					trovati.push_back(i);
			}
	}

	void leggi_righe()
	{
		righe.clear();
		for (const std::string& e : pnt_lista(lista)) {
			Riga r;
			r.elemento = e;
			r.id = atoi(e.c_str());
			size_t p = e.find(':');
			r.op = p == std::string::npos ? minimo : std::min(std::max(atoi(e.c_str() + p + 1), minimo), 100);
			righe.push_back(r);
		}
		std::sort(righe.begin(), righe.end(), [this](const Riga& a, const Riga& b) {
			const SkillInfo* sa = skill(a.id);
			const SkillInfo* sb = skill(b.id);
			return _stricmp(sa ? sa->nome : "", sb ? sb->nome : "") < 0 || (sa == sb && a.id < b.id);
		});
	}

	bool gia_in_tabella(int id) const
	{
		for (const std::string& e : pnt_lista(lista))
			if (atoi(e.c_str()) == id)
				return true;
		return false;
	}

	void aggiungi(int i)
	{
		if (i < 0 || i >= n)
			return;
		testo.clear();
		trovati.clear();
		mostra_lista = false;
		if (!gia_in_tabella(elenco[i].id))
			pnt_lista_cambia(lista, 1, std::to_string(elenco[i].id) + ":" + std::to_string(iniziale));
	}

	void imposta_opacita(const Riga& r, int op)
	{
		if (op == r.op)
			return;
		if (pnt_lista_cambia(lista, 2, r.elemento))
			pnt_lista_cambia(lista, 1, std::to_string(r.id) + ":" + std::to_string(op));
	}

	int disegna(HDC dc, int x0, int x1, int y, bool fuoco)
	{
		if (!pnt_impostazioni_server()) {
			RECT t = { x0, y, x1, y + pnt_s(24) };
			pnt_scrivi(dc, t, "Enter the game to choose skills.", tema_colore(PntColore::Debole), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			return t.bottom;
		}
		RECT campo = { x0, y, x0 + std::min(pnt_s(300), (x1 - x0) / 2), y + pnt_s(28) };
		pnt_campo_testo(dc, campo, testo, "Skill name or ID", fuoco, true);
		pnt_pezzo_area(campo, A_CAMPO);
		campo_r = campo;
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

		if (righe.empty()) {
			RECT r = { x0 + pnt_s(10), fondo, x1, fondo + hr };
			pnt_scrivi(dc, r, "Search a skill above to add it.", tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			fondo = r.bottom;
		}
		for (size_t k = 0; k < righe.size(); ++k) {
			const Riga& r = righe[k];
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
			RECT bin = { ht_op.left + pnt_s(8), rr.top, ht_op.right - pnt_s(56), rr.bottom };
			int base = A_SLIDER + static_cast<int>(k) * PASSI;
			bool sopra = false;
			bool trascinata = trascina == static_cast<int>(k);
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
					op_trascina = passo_op(p);
			}
			int op = trascinata ? op_trascina : r.op;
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
		if (!righe.empty()) {
			tema_bottone(dc, sv, "Clear all", pnt_pezzo_sopra(A_SVUOTA) ? PntStato::Sopra : PntStato::Normale, false);
			pnt_pezzo_area(sv, A_SVUOTA);
		}
		std::string conto = std::to_string(righe.size()) + " / " + std::to_string(massimo);
		pnt_scrivi(dc, piede, conto.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
		return piede.bottom;
	}

	// Tendina delle skill trovate: sopra a tutto (pezzo_sopra), come la ricerca dei mostri della scheda Loot
	void sopra(HDC dc, const RECT& pagina, const RECT& finestra)
	{
		RECT vis;
		if (!pnt_impostazioni_server() || !IntersectRect(&vis, &campo_r, &pagina) || !mostra_lista || testo.empty())
			return;
		int hr = pnt_s(26);
		int w = std::max<int>(campo_r.right - campo_r.left, pnt_s(360));
		int nr = static_cast<int>(trovati.size());
		RECT box = { campo_r.left, campo_r.bottom + pnt_s(2), campo_r.left + w, campo_r.bottom + pnt_s(2) + std::max(nr, 1) * hr + pnt_s(4) };
		if (box.bottom > finestra.bottom - pnt_s(4))
			OffsetRect(&box, 0, campo_r.top - pnt_s(2) - box.bottom);
		tema_tendina(dc, box);
		pnt_pezzo_area(box, A_TENDINA);
		if (nr == 0) {
			RECT r = { box.left + pnt_s(8), box.top + pnt_s(2), box.right - pnt_s(8), box.top + pnt_s(2) + hr };
			pnt_scrivi(dc, r, nessuna, tema_spento(), pnt_font(12, false), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			return;
		}
		for (int k = 0; k < nr; ++k) {
			const SkillInfo& s = elenco[trovati[k]];
			RECT rr = { box.left + 1, box.top + pnt_s(2) + k * hr, box.right - 1, box.top + pnt_s(2) + (k + 1) * hr };
			int val = A_TROVATO + k;
			tema_riga(dc, rr, k, k == scelta || pnt_pezzo_sopra(val));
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
			mostra_lista = true;
			return true;
		}
		if (valore == A_TENDINA)
			return true;
		if (valore >= A_TROVATO && valore < A_TROVATO + MAX_TROVATI) {
			size_t k = static_cast<size_t>(valore - A_TROVATO);
			if (k < trovati.size())
				aggiungi(trovati[k]);
			return false;
		}
		if (valore == A_SVUOTA) {
			std::vector<std::string> tutti = pnt_lista(lista);
			for (const std::string& e : tutti)
				pnt_lista_cambia(lista, 2, e);
			return false;
		}
		if (valore >= A_TOGLI && valore < A_TOGLI + massimo) {
			size_t k = static_cast<size_t>(valore - A_TOGLI);
			if (k < righe.size())
				pnt_lista_cambia(lista, 2, righe[k].elemento);
			return false;
		}
		if (valore >= A_SLIDER) {
			int k = (valore - A_SLIDER) / PASSI;
			if (k < static_cast<int>(righe.size())) {
				trascina = k;
				op_trascina = passo_op((valore - A_SLIDER) % PASSI);
				pnt_ridisegna();
			}
			return false;
		}
		return false;
	}

	bool tasto(UINT msg, WPARAM wp)
	{
		if (msg == WM_KEYDOWN) {
			if (wp == VK_BACK && !testo.empty()) {
				testo.pop_back();
				mostra_lista = true;
				cerca();
			} else if (wp == VK_DOWN && !trovati.empty()) {
				mostra_lista = true;
				scelta = std::min(scelta + 1, static_cast<int>(trovati.size()) - 1);
			} else if (wp == VK_UP && !trovati.empty()) {
				scelta = std::max(scelta - 1, -1);
			} else if (wp == VK_RETURN) {
				if (!trovati.empty())
					aggiungi(trovati[scelta >= 0 ? scelta : 0]);
			} else if (wp == VK_ESCAPE) {
				if (testo.empty())
					return false; // lascia il campo
				testo.clear();
				trovati.clear();
				scelta = -1;
			}
		} else if (msg == WM_CHAR && wp >= 32 && wp < 127 && testo.size() < 23) {
			testo += static_cast<char>(wp);
			mostra_lista = true;
			cerca();
		}
		return true;
	}

	// Solo mentre si trascina uno slider: si ridisegna a ogni fotogramma (il passo sotto il mouse lo sceglie disegna(),
	// l'unico momento in cui pnt_pezzo_sopra risponde); al rilascio si salva (una volta)
	void fotogramma()
	{
		if (trascina < 0)
			return;
		int k = trascina;
		if (k >= static_cast<int>(righe.size())) {
			trascina = -1;
			return;
		}
		pnt_ridisegna();
		if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
			Riga r = righe[k];
			trascina = -1;
			imposta_opacita(r, op_trascina);
			pnt_ridisegna();
		}
	}
};

// "anim_skill" = projectnt_buff.hpp (il server nasconde lo 0%); "anim_terra" = effetti_opacita.cpp
Tabella g_tabelle[2] = {
	{ SKILL, static_cast<int>(sizeof(SKILL) / sizeof(SKILL[0])), "anim_skill", 100, 0, 0, "No player skill found." },
	{ TERRA, static_cast<int>(sizeof(TERRA) / sizeof(TERRA[0])), "anim_terra", 50, 10, 50, "No ground skill found." },
};

// I Pezzi vogliono funzioni semplici: una copia per tabella
template <int T> int disegna_t(HDC dc, int x0, int x1, int y, bool fuoco) { return g_tabelle[T].disegna(dc, x0, x1, y, fuoco); }
template <int T> void sopra_t(HDC dc, const RECT& p, const RECT& f) { g_tabelle[T].sopra(dc, p, f); }
template <int T> bool clic_t(int v) { return g_tabelle[T].clic(v); }
template <int T> bool tasto_t(UINT m, WPARAM w) { return g_tabelle[T].tasto(m, w); }
template <int T> void fotogramma_t() { g_tabelle[T].fotogramma(); }

template <int T>
void registra_tabella(const char* gruppo, const char* chiave_pezzo, const char* aiuto)
{
	const Tabella& t = g_tabelle[T];
	PntVoce v;
	v.scheda = ""; // la lista: nascosta, la disegna il Pezzo
	v.chiave = t.lista;
	v.titolo = gruppo;
	v.tipo = PntVoceTipo::Lista;
	v.dove = PntSalva::Account;
	v.massimo = t.massimo;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Skill Effects";
	v.gruppo = gruppo;
	v.chiave = chiave_pezzo;
	v.titolo = "Find a skill";
	v.aiuto = aiuto;
	v.tipo = PntVoceTipo::Pezzo;
	v.dove = PntSalva::PC; // non salva niente (la tabella e' la lista qui sopra)
	v.pezzo_disegna = disegna_t<T>;
	v.pezzo_clic = clic_t<T>;
	v.pezzo_tasto = tasto_t<T>;
	v.pezzo_fotogramma = fotogramma_t<T>;
	v.pezzo_sopra = sopra_t<T>;
	pnt_voce(v);
}

} // namespace

// effetti_opacita.cpp: skill che mette l'unita' a terra di quel tipo (UNT_*), 0 se non e' nell'elenco
int pnt_skill_di_unita(int unita)
{
	if (unita <= 0)
		return 0;
	for (const SkillInfo& s : TERRA)
		if (s.unita == unita || s.unita2 == unita)
			return s.id;
	return 0;
}

void voci_buff_avvio()
{
	opacita_avvio(); // ganci del disegno: trasparenza fra 10% e 90% (effetti_opacita.cpp)
	PntVoce v;
	v.scheda = "Skill Effects";
	v.gruppo = "Skill animations";
	v.dove = PntSalva::Account;
	v.predefinito = 1;
	v.chiave = "anim_su_me";
	v.titolo = "On my character";
	v.aiuto = "Skills on me, and my skills on monsters or on the ground.";
	pnt_voce(v);
	v.chiave = "anim_su_altri";
	v.titolo = "On others";
	v.aiuto = "Skills on other players, and their skills on monsters or on the ground.";
	pnt_voce(v);
	registra_tabella<0>("Skill animations", "anim_skill_pezzo",
	                    "0% hides the animation: the skill still works and buff icons stay. 10-90% makes it see-through.");

	v = PntVoce();
	v.scheda = "Skill Effects";
	v.gruppo = "Ground skills";
	v.dove = PntSalva::Account;
	v.predefinito = 1;
	v.chiave = "terra_mie";
	v.titolo = "Placed by me";
	v.aiuto = "Areas I put on the ground (Magnus Exorcismus, Pneuma, songs...).";
	pnt_voce(v);
	v.chiave = "terra_altri";
	v.titolo = "Placed by others";
	v.aiuto = "Areas put on the ground by other players and monsters.";
	pnt_voce(v);
	registra_tabella<1>("Ground skills", "anim_terra_pezzo",
	                    "Areas stay on the map: they can't be hidden, only made see-through. Traps are never changed.");

	v = PntVoce();
	v.scheda = "World";
	v.gruppo = "Day and night";
	v.dove = PntSalva::Account;
	v.chiave = "notte_spenta";
	v.titolo = "Hide the night";
	v.aiuto = "The screen never gets dark at night. Only for you.";
	pnt_voce(v);
}
