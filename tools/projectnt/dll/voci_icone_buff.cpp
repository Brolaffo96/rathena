// Project NT: voci della scheda Buffs di Project NT Settings (gruppo Q) e ricerca dei buff da nascondere. Tutto salvato
// per personaggio. Le icone sullo schermo le disegna icone_buff.cpp.
//
// Hidden buffs: si scrive il nome di un buff, la tendina mostra icona e nome, un clic lo mette nella tabella; la x lo
// toglie. E' la lista "buff_nascosti" (numeri degli stati), nascosta nella finestra: la disegna il Pezzo qui sotto.
// Buff cercabili: buff_elenco.inc (tools/projectnt/buff_elenco.py), solo quelli che il nostro server usa.
#include "icone_buff.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace {

const BuffInfo BUFF[] = {
#include "buff_elenco.inc"
};
const int N_BUFF = static_cast<int>(sizeof(BUFF) / sizeof(BUFF[0]));

const char* const LISTA = "buff_nascosti";
const int MASSIMO = 100, MAX_TROVATI = 8;
// Valori delle zone cliccabili (pnt_pezzo_area)
const int A_CAMPO = 1, A_TENDINA = 2, A_SVUOTA = 3, A_TROVATO = 100, A_TOGLI = 200;

std::string g_testo;
bool g_tendina = false;
std::vector<int> g_trovati; // indici in BUFF
int g_scelta = -1;
RECT g_campo = {};
std::vector<std::string> g_righe; // elementi della lista, in ordine di nome (dall'ultimo disegno)

std::string minuscolo(std::string t)
{
	for (char& c : t)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return t;
}

const char* nome_di(int efst)
{
	const BuffInfo* b = buff_info(efst);
	return b != nullptr ? b->nome : "Unknown buff";
}

void cerca()
{
	g_trovati.clear();
	g_scelta = -1;
	std::string t = minuscolo(g_testo);
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	if (t.empty())
		return;
	for (int giro = 0; giro < 2; ++giro) // prima i nomi che cominciano col testo, poi quelli che lo contengono
		for (int i = 0; i < N_BUFF && static_cast<int>(g_trovati.size()) < MAX_TROVATI; ++i) {
			if (!BUFF[i].usato)
				continue;
			size_t p = minuscolo(BUFF[i].nome).find(t);
			if (p != std::string::npos && (p == 0) == (giro == 0) && buff_icona(BUFF[i].efst) != nullptr)
				g_trovati.push_back(i);
		}
}

void aggiungi(size_t k)
{
	if (k >= g_trovati.size())
		return;
	int efst = BUFF[g_trovati[k]].efst;
	g_testo.clear();
	g_trovati.clear();
	g_tendina = false;
	if (!buff_nascosto(efst))
		pnt_lista_cambia(LISTA, 1, std::to_string(efst));
}

void miniatura(HDC dc, const RECT& riga, int efst, int lato)
{
	if (const PntIcona* ic = buff_icona(efst))
		pnt_disegna_pezzo(dc, riga.left + pnt_s(8), riga.top + (riga.bottom - riga.top - lato) / 2, lato, lato, ic);
}

int pezzo_disegna(HDC dc, int x0, int x1, int y, bool fuoco)
{
	const UINT sinistra = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
	RECT campo = { x0, y, x0 + std::min(pnt_s(300), (x1 - x0) / 2), y + pnt_s(28) };
	pnt_campo_testo(dc, campo, g_testo, "Buff name", fuoco, true);
	pnt_pezzo_area(campo, A_CAMPO);
	g_campo = campo;
	int fondo = campo.bottom + pnt_s(8), hr = pnt_s(28);
	g_righe = pnt_lista(LISTA);
	std::sort(g_righe.begin(), g_righe.end(), [](const std::string& a, const std::string& b) {
		return _stricmp(nome_di(atoi(a.c_str())), nome_di(atoi(b.c_str()))) < 0;
	});
	if (g_righe.empty()) {
		RECT r = { x0 + pnt_s(10), fondo, x1, fondo + hr };
		pnt_scrivi(dc, r, "Search a buff above to hide its icon.", tema_spento(), pnt_font(12, false), sinistra);
		return r.bottom;
	}
	for (size_t k = 0; k < g_righe.size(); ++k) {
		int efst = atoi(g_righe[k].c_str());
		RECT rr = { x0, fondo, x1, fondo + hr };
		tema_riga(dc, rr, static_cast<int>(k), false);
		miniatura(dc, rr, efst, pnt_s(22));
		RECT rx = { rr.right - pnt_s(28), rr.top, rr.right, rr.bottom };
		RECT rn = { rr.left + pnt_s(38), rr.top, rx.left - pnt_s(8), rr.bottom };
		pnt_scrivi(dc, rn, nome_di(efst), tema_colore(PntColore::Testo), pnt_font(13, false), sinistra | DT_END_ELLIPSIS);
		int vx = A_TOGLI + static_cast<int>(k);
		pnt_scrivi(dc, rx, "x", tema_colore(PntColore::Rosso), pnt_font(pnt_pezzo_sopra(vx) ? 15 : 13, true),
		           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
		pnt_pezzo_area(rx, vx);
		fondo = rr.bottom;
	}
	RECT piede = { x0, fondo + pnt_s(6), x1, fondo + pnt_s(30) };
	RECT sv = { piede.left, piede.top, piede.left + pnt_s(80), piede.bottom };
	tema_bottone(dc, sv, "Clear all", pnt_pezzo_sopra(A_SVUOTA) ? PntStato::Sopra : PntStato::Normale, false);
	pnt_pezzo_area(sv, A_SVUOTA);
	std::string conto = std::to_string(g_righe.size()) + " / " + std::to_string(MASSIMO);
	pnt_scrivi(dc, piede, conto.c_str(), tema_colore(PntColore::Debole), pnt_font(12, false), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
	return piede.bottom;
}

// Tendina dei buff trovati, sopra a tutto (come nella scheda Skill Effects)
void pezzo_sopra(HDC dc, const RECT& pagina, const RECT& finestra)
{
	RECT vis;
	if (!IntersectRect(&vis, &g_campo, &pagina) || !g_tendina || g_testo.empty())
		return;
	const UINT sinistra = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
	int hr = pnt_s(26), nr = static_cast<int>(g_trovati.size());
	int w = std::max<int>(g_campo.right - g_campo.left, pnt_s(320));
	RECT box = { g_campo.left, g_campo.bottom + pnt_s(2), g_campo.left + w, g_campo.bottom + pnt_s(2) + std::max(nr, 1) * hr + pnt_s(4) };
	if (box.bottom > finestra.bottom - pnt_s(4))
		OffsetRect(&box, 0, g_campo.top - pnt_s(2) - box.bottom);
	tema_tendina(dc, box);
	pnt_pezzo_area(box, A_TENDINA);
	if (nr == 0) {
		RECT r = { box.left + pnt_s(8), box.top + pnt_s(2), box.right - pnt_s(8), box.top + pnt_s(2) + hr };
		pnt_scrivi(dc, r, "No buff found.", tema_spento(), pnt_font(12, false), sinistra);
		return;
	}
	for (int k = 0; k < nr; ++k) {
		const BuffInfo& b = BUFF[g_trovati[k]];
		RECT rr = { box.left + 1, box.top + pnt_s(2) + k * hr, box.right - 1, box.top + pnt_s(2) + (k + 1) * hr };
		int val = A_TROVATO + k;
		tema_riga(dc, rr, k, k == g_scelta || pnt_pezzo_sopra(val));
		miniatura(dc, rr, b.efst, pnt_s(20));
		RECT rn = { rr.left + pnt_s(36), rr.top, rr.right - pnt_s(8), rr.bottom };
		bool c = buff_nascosto(b.efst);
		pnt_scrivi(dc, rn, (std::string(b.nome) + (c ? "  (hidden)" : "")).c_str(), c ? tema_spento() : tema_colore(PntColore::Testo),
		           pnt_font(13, false), sinistra | DT_END_ELLIPSIS);
		pnt_pezzo_area(rr, val);
	}
}

bool pezzo_clic(int v)
{
	if (v == A_CAMPO || v == A_TENDINA) {
		g_tendina = true;
		return true;
	}
	if (v >= A_TROVATO && v < A_TROVATO + MAX_TROVATI)
		aggiungi(static_cast<size_t>(v - A_TROVATO));
	else if (v == A_SVUOTA) {
		std::vector<std::string> tutti = pnt_lista(LISTA);
		for (const std::string& e : tutti)
			pnt_lista_cambia(LISTA, 2, e);
	} else if (v >= A_TOGLI && static_cast<size_t>(v - A_TOGLI) < g_righe.size())
		pnt_lista_cambia(LISTA, 2, g_righe[static_cast<size_t>(v - A_TOGLI)]);
	return false;
}

bool pezzo_tasto(UINT msg, WPARAM wp)
{
	if (msg == WM_KEYDOWN) {
		if (wp == VK_BACK && !g_testo.empty()) {
			g_testo.pop_back();
			g_tendina = true;
			cerca();
		} else if (wp == VK_DOWN && !g_trovati.empty()) {
			g_tendina = true;
			g_scelta = std::min(g_scelta + 1, static_cast<int>(g_trovati.size()) - 1);
		} else if (wp == VK_UP && !g_trovati.empty()) {
			g_scelta = std::max(g_scelta - 1, -1);
		} else if (wp == VK_RETURN) {
			aggiungi(static_cast<size_t>(std::max(g_scelta, 0)));
		} else if (wp == VK_ESCAPE) {
			if (g_testo.empty())
				return false; // lascia il campo
			g_testo.clear();
			cerca();
		}
	} else if (msg == WM_CHAR && wp >= 32 && wp < 127 && g_testo.size() < 23) {
		g_testo += static_cast<char>(wp);
		g_tendina = true;
		cerca();
	}
	return true;
}

} // namespace

const BuffInfo* buff_info(int efst)
{
	const BuffInfo* fine = BUFF + N_BUFF; // l'elenco e' in ordine di numero
	const BuffInfo* b = std::lower_bound(BUFF, fine, efst, [](const BuffInfo& x, int e) { return x.efst < e; });
	return b != fine && b->efst == efst ? b : nullptr;
}

bool buff_nascosto(int efst)
{
	for (const std::string& e : pnt_lista(LISTA))
		if (atoi(e.c_str()) == efst)
			return true;
	return false;
}

void voci_icone_buff_avvio()
{
	auto voce = [](const char* chiave, const char* titolo, PntVoceTipo tipo, int predefinito, const char* genitore) {
		PntVoce v;
		v.scheda = "Buffs";
		v.gruppo = "Buff icons";
		v.chiave = chiave;
		v.titolo = titolo;
		v.tipo = tipo;
		v.predefinito = predefinito;
		v.dove = PntSalva::Personaggio;
		v.genitore = genitore;
		return v;
	};
	PntVoce v = voce("icone_buff", "Advanced buff icons", PntVoceTipo::Spunta, 1, nullptr);
	v.aiuto = "Our icons on the right side of the screen. Off: the original ones.";
	pnt_voce(v);

	v = voce("icone_misura", "Icon size", PntVoceTipo::Cursore, 100, "icone_buff");
	v.minimo = 75;
	v.massimo = 200;
	v.passo = 25;
	v.unita = "%";
	pnt_voce(v);

	v = voce("icone_opacita", "Opacity", PntVoceTipo::Cursore, 100, "icone_buff");
	v.minimo = 10;
	v.massimo = 100;
	v.passo = 5;
	v.unita = "%";
	pnt_voce(v);

	v = voce("icone_ordine", "Order", PntVoceTipo::Scelta, 0, "icone_buff");
	v.scelte = { "Original", "Expiring first", "By type" };
	pnt_voce(v);

	v = voce("icone_verso", "Direction", PntVoceTipo::Scelta, 0, "icone_buff");
	v.scelte = { "Vertical", "Horizontal" };
	pnt_voce(v);

	v = voce("icone_separa", "Separate debuffs", PntVoceTipo::Spunta, 0, "icone_buff");
	v.aiuto = "Debuffs go in a second bar, with its own direction, opacity and position.";
	pnt_voce(v);
	v = voce("icone_verso_debuff", "Debuffs direction", PntVoceTipo::Scelta, 0, "icone_separa");
	v.scelte = { "Vertical", "Horizontal" };
	pnt_voce(v);

	v = voce("icone_opacita_debuff", "Debuffs opacity", PntVoceTipo::Cursore, 100, "icone_separa");
	v.minimo = 10;
	v.massimo = 100;
	v.passo = 5;
	v.unita = "%";
	pnt_voce(v);

	v = voce("icone_sposta", "Move the bars", PntVoceTipo::Spunta, 0, "icone_buff");
	v.aiuto = "Drag the bars with the mouse, then turn this off.";
	pnt_voce(v);
	v = voce("icone_posto", "Bar positions", PntVoceTipo::Pulsante, 0, "icone_buff");
	v.scelte = { "Reset" };
	v.cambiata = [](int) { icone_buff_posto_iniziale(); };
	pnt_voce(v);
	for (const char* chiave : { "icone_buff_x", "icone_buff_y", "icone_debuff_x", "icone_debuff_y" }) {
		v = voce(chiave, "Bar position", PntVoceTipo::Numero, 0, nullptr);
		v.scheda = ""; // nascoste: le cambia il trascinamento (icone_buff.cpp, "Barre")
		v.minimo = 0;
		v.massimo = 200000;
		pnt_voce(v);
	}

	pnt_voce(voce("icone_tempo", "Time on the icon", PntVoceTipo::Spunta, 1, "icone_buff"));
	v = voce("icone_rosso", "Red countdown", PntVoceTipo::Cursore, 10, "icone_tempo");
	v.minimo = 0;
	v.massimo = 60;
	v.passo = 5;
	v.unita = " s";
	v.zero = "Off";
	pnt_voce(v);

	pnt_voce(voce("icone_cornici", "Colored frames", PntVoceTipo::Spunta, 1, "icone_buff"));
	pnt_voce(voce("icone_col_buff", "Buffs", PntVoceTipo::Colore, 0x00E000, "icone_cornici"));
	pnt_voce(voce("icone_col_debuff", "Debuffs", PntVoceTipo::Colore, 0xFF0000, "icone_cornici"));
	pnt_voce(voce("icone_col_fisso", "No time limit", PntVoceTipo::Colore, 0xFFFF00, "icone_cornici"));

	v = PntVoce();
	v.scheda = ""; // la lista: nascosta, la disegna il Pezzo qui sotto
	v.chiave = LISTA;
	v.titolo = "Hidden buffs";
	v.tipo = PntVoceTipo::Lista;
	v.dove = PntSalva::Personaggio;
	v.massimo = MASSIMO;
	pnt_voce(v);

	v = voce("buff_nascosti_pezzo", "Find a buff", PntVoceTipo::Pezzo, 0, "icone_buff");
	v.gruppo = "Hidden buffs";
	v.aiuto = "Only the icon is hidden: the buff still works.";
	v.rientrata = false;
	v.pezzo_disegna = pezzo_disegna;
	v.pezzo_clic = pezzo_clic;
	v.pezzo_tasto = pezzo_tasto;
	v.pezzo_sopra = pezzo_sopra;
	pnt_voce(v);
}
