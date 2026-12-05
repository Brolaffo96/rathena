// Project NT: conferma d'acquisto nei negozi (Vending), sempre (decisione di Simone, 04/12/2026).
//
// - La lista del negozio arriva con ZC_PC_PURCHASE_ITEMLIST_FROMMC 0x0b3d (client 2022: 12 byte di testa, poi 64 byte
//   per oggetto: prezzo .L, quantita' .W, indice .W, tipo .B, id .L, ...; raffinamento a +62). La DLL se la segna.
// - Gli zeny del personaggio: ZC_LONGPAR_CHANGE 0x00b1 con var 20 (SP_ZENY).
// - Il pulsante "Buy" della finestra del Vending manda CZ_PC_PURCHASE_ITEMLIST_FROMMC2 0x0801 (12 byte di testa, poi
//   quantita' .W e indice .W per oggetto). Lo si ferma in SendPacket (pacchetti.cpp), si mostra la nostra finestra e
//   lo si manda solo con "Buy" (Invio); "Cancel" (Esc) non compra niente.
// - Avvisi: zeny che non bastano (Buy spento) e prezzo molto sopra il prezzo abituale (se il catalogo lo conosce).
// - La finestrella di conferma di Gravity (UIMerchantItemPurchaseMSGWnd, id 0xe6) non si apre piu': nel "Buy" della
//   finestra d'acquisto (UIMerchantItemPurchaseWnd::SendMsg, 0x61ca23) al posto di MakeWindow(0xe6) si fa subito
//   quello che fa il suo OK (0x61c37b): CGameMode->SendMsg(0x53, [wnd+0xd8], [wnd+0xe4], 0, 0), che manda 0x0801
//   (fermato qui sopra). Solo con la DLL: senza, resta la conferma di Gravity.
#include "projectnt.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace {

const uint16_t ZC_LISTA_NEGOZIO = 0x0b3d;
const uint16_t ZC_LONGPAR_CHANGE = 0x00b1;
const uint16_t CZ_COMPRA = 0x0801;
const uint16_t SP_ZENY = 20;
const int VOCE_LISTA = 64;

struct Voce {
	int16_t indice;
	uint32_t nameid, prezzo;
	uint16_t quantita;
	uint8_t refine;
};

struct Acquisto {
	uint32_t nameid, prezzo;
	uint16_t quanti;
	uint8_t refine;
};

uint32_t g_lista_aid = 0;
std::vector<Voce> g_lista;
int64_t g_zeny = -1;

bool g_aperta = false;
bool g_mangia_char = false; // chiusa con Invio/Esc: il WM_CHAR che segue non va al gioco
std::vector<char> g_pacchetto;
std::vector<Acquisto> g_compra;
int64_t g_totale = 0;
bool g_hover_si = false, g_hover_no = false;
RECT g_si = {}, g_no = {}, g_box = {};

template <typename T>
T leggi(const char* p, int o)
{
	T v;
	memcpy(&v, p + o, sizeof(T));
	return v;
}

std::string zeny(int64_t v)
{
	char b[40];
	pnt_numero(b, sizeof(b), v);
	return std::string(b) + " z";
}

std::string nome(uint32_t id, uint8_t refine)
{
	const PntOggetto* o = oggetto(id);
	std::string n = refine > 0 ? "+" + std::to_string(refine) + " " : "";
	n += o != nullptr ? o->nome : "Item " + std::to_string(id);
	return n;
}

bool puo_comprare()
{
	return g_zeny < 0 || g_totale <= g_zeny;
}

void compra()
{
	if (!puo_comprare())
		return;
	bool ok = pnt_manda_grezzo(g_pacchetto.data(), static_cast<int>(g_pacchetto.size()));
	pnt_log("conferma: acquisto da %s %s", zeny(g_totale).c_str(), ok ? "mandato" : "NON mandato");
	g_aperta = false;
}

void annulla()
{
	pnt_log("conferma: acquisto annullato");
	g_aperta = false;
}

const uintptr_t MSG_GRAVITY = 0x61ca23;
const uint8_t MSG_GRAVITY_BYTE[] = { 0x68, 0xe6, 0x00, 0x00, 0x00, 0xb9, 0xc8, 0x87, 0xee, 0x00, 0xe8, 0x6e, 0x7f, 0x01, 0x00, 0xff, 0xb7,
                                     0xe4, 0x00, 0x00, 0x00, 0x8b, 0xc8, 0xff, 0xb7, 0xd8, 0x00, 0x00, 0x00, 0xe8, 0xeb, 0x5f, 0x00, 0x00 };
const uint8_t MSG_NOSTRO[] = {
	0x8b, 0x0d, 0x04, 0xe3, 0xe8, 0x00, // mov ecx, [0xe8e304]   (modo di gioco attuale)
	0x8b, 0x01,                         // mov eax, [ecx]
	0x6a, 0x00, 0x6a, 0x00,             // push 0; push 0
	0xff, 0xb7, 0xe4, 0x00, 0x00, 0x00, // push [edi+0xe4]
	0xff, 0xb7, 0xd8, 0x00, 0x00, 0x00, // push [edi+0xd8]
	0x6a, 0x53,                         // push 0x53
	0xff, 0x50, 0x18,                   // call [eax+0x18]       (SendMsg)
	0xeb, 0x03,                         // jmp 0x61ca45          (resto come prima: chiude la finestra d'acquisto)
	0x90, 0x90, 0x90 };
static_assert(sizeof(MSG_NOSTRO) == sizeof(MSG_GRAVITY_BYTE), "stessa lunghezza");

} // namespace

void conferma_avvio()
{
	auto p = reinterpret_cast<uint8_t*>(MSG_GRAVITY);
	if (memcmp(p, MSG_GRAVITY_BYTE, sizeof(MSG_GRAVITY_BYTE)) != 0) {
		pnt_log("conferma: codice della conferma di Gravity inatteso, resta la sua");
		return;
	}
	DWORD vecchia;
	if (!VirtualProtect(p, sizeof(MSG_NOSTRO), PAGE_EXECUTE_READWRITE, &vecchia))
		return;
	memcpy(p, MSG_NOSTRO, sizeof(MSG_NOSTRO));
	VirtualProtect(p, sizeof(MSG_NOSTRO), vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), p, sizeof(MSG_NOSTRO));
	pnt_log("conferma: finestrella di conferma di Gravity sostituita dalla nostra");
}

void conferma_visto(const char* buf, int n)
{
	if (n < 2)
		return;
	uint16_t id = leggi<uint16_t>(buf, 0);
	if (id == ZC_LISTA_NEGOZIO && n >= 12) {
		g_lista_aid = leggi<uint32_t>(buf, 4);
		g_lista.clear();
		for (int o = 12; o + VOCE_LISTA <= n; o += VOCE_LISTA) {
			Voce v;
			v.prezzo = leggi<uint32_t>(buf, o);
			v.quantita = leggi<uint16_t>(buf, o + 4);
			v.indice = leggi<int16_t>(buf, o + 6);
			v.nameid = leggi<uint32_t>(buf, o + 9);
			v.refine = static_cast<uint8_t>(buf[o + 62]);
			g_lista.push_back(v);
		}
	} else if (id == ZC_LONGPAR_CHANGE && n >= 8 && leggi<uint16_t>(buf, 2) == SP_ZENY) {
		g_zeny = leggi<int32_t>(buf, 4);
	}
}

// true = il pacchetto e' fermato (lo mandera' la conferma)
bool conferma_intercetta(const char* buf, int len)
{
	if (len < 12 || leggi<uint16_t>(buf, 0) != CZ_COMPRA)
		return false;
	uint32_t aid = leggi<uint32_t>(buf, 4);
	if (aid != g_lista_aid || g_lista.empty()) {
		pnt_log("conferma: acquisto da un negozio sconosciuto (%u), lasciato passare", aid);
		return false;
	}
	std::vector<Acquisto> compra;
	int64_t totale = 0;
	for (int o = 12; o + 4 <= len; o += 4) {
		uint16_t quanti = leggi<uint16_t>(buf, o);
		int16_t indice = leggi<int16_t>(buf, o + 2);
		auto v = std::find_if(g_lista.begin(), g_lista.end(), [indice](const Voce& x) { return x.indice == indice; });
		if (v == g_lista.end()) {
			pnt_log("conferma: oggetto %d non nella lista, lasciato passare", indice);
			return false;
		}
		compra.push_back({ v->nameid, v->prezzo, quanti, v->refine });
		totale += static_cast<int64_t>(v->prezzo) * quanti;
	}
	if (compra.empty())
		return false;
	g_pacchetto.assign(buf, buf + len);
	g_compra = std::move(compra);
	g_totale = totale;
	g_aperta = true;
	return true;
}

bool conferma_aperta()
{
	return g_aperta;
}

void conferma_disegna(HDC dc)
{
	if (!g_aperta)
		return;
	const COLORREF SFONDO = RGB(28, 32, 44), TITOLO = RGB(44, 51, 72), BORDO = RGB(79, 163, 255);
	const COLORREF TESTO = RGB(232, 235, 242), DEBOLE = RGB(150, 160, 180), VERDE = RGB(76, 195, 138);
	const COLORREF ARANCIO = RGB(255, 184, 77), ROSSO = RGB(255, 107, 107);
	int sw = pnt_schermo_larghezza(), sh = pnt_schermo_altezza();
	// Avvisi di prezzo
	std::vector<std::string> avvisi;
	for (auto& a : g_compra) {
		uint32_t ab = catalogo_prezzo_abituale(a.nameid);
		if (ab > 0 && static_cast<uint64_t>(a.prezzo) * 2 > static_cast<uint64_t>(ab) * 3) {
			int p = static_cast<int>((static_cast<double>(a.prezzo) - ab) * 100.0 / ab + 0.5);
			avvisi.push_back(nome(a.nameid, a.refine) + " costs " + std::to_string(p) + "% more than its usual price (" + zeny(ab) + ").");
		}
	}
	if (!puo_comprare())
		avvisi.insert(avvisi.begin(), "You don't have enough zeny.");
	int righe = static_cast<int>(std::min<size_t>(g_compra.size(), 8));
	int w = pnt_s(520);
	int h = pnt_s(34) + pnt_s(14) + righe * pnt_s(34) + (g_compra.size() > 8 ? pnt_s(22) : 0) + pnt_s(12) + pnt_s(28) +
	        (g_zeny >= 0 ? pnt_s(24) : 0) + static_cast<int>(avvisi.size()) * pnt_s(22) + pnt_s(14) + pnt_s(36) + pnt_s(14);
	RECT b = { (sw - w) / 2, (sh - h) / 2, (sw + w) / 2, (sh + h) / 2 };
	g_box = b;
	// ombra leggera dietro
	RECT ombra = { b.left + pnt_s(4), b.top + pnt_s(4), b.right + pnt_s(4), b.bottom + pnt_s(4) };
	pnt_riempi(dc, ombra, RGB(8, 9, 14));
	pnt_riempi(dc, b, SFONDO);
	pnt_bordo(dc, b, BORDO);
	RECT t = { b.left, b.top, b.right, b.top + pnt_s(34) };
	pnt_riempi(dc, t, TITOLO);
	RECT tt = { t.left + pnt_s(14), t.top, t.right, t.bottom };
	pnt_scrivi(dc, tt, "Confirm purchase", TESTO, pnt_font(15, true), DT_LEFT | DT_VCENTER);
	int y = t.bottom + pnt_s(14);
	int pad = pnt_s(16);
	for (int k = 0; k < righe; ++k) {
		const Acquisto& a = g_compra[k];
		RECT r = { b.left + pad, y, b.right - pad, y + pnt_s(34) };
		pnt_disegna_icona(dc, r.left, r.top + pnt_s(5), pnt_s(24), oggetto_icona(a.nameid));
		RECT n = { r.left + pnt_s(32), r.top, r.right - pnt_s(170), r.bottom };
		std::string s = std::to_string(a.quanti) + " x " + nome(a.nameid, a.refine);
		pnt_scrivi(dc, n, s.c_str(), TESTO, pnt_font(14, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		RECT p = { r.right - pnt_s(170), r.top, r.right, r.top + pnt_s(19) };
		pnt_scrivi(dc, p, zeny(static_cast<int64_t>(a.prezzo) * a.quanti).c_str(), TESTO, pnt_font(14, true), DT_RIGHT | DT_BOTTOM);
		if (a.quanti > 1) {
			RECT q = { r.right - pnt_s(170), r.top + pnt_s(18), r.right, r.bottom };
			pnt_scrivi(dc, q, (zeny(a.prezzo) + " each").c_str(), DEBOLE, pnt_font(11, false), DT_RIGHT | DT_TOP);
		}
		y += pnt_s(34);
	}
	if (g_compra.size() > 8) {
		RECT r = { b.left + pad, y, b.right - pad, y + pnt_s(22) };
		pnt_scrivi(dc, r, ("and " + std::to_string(g_compra.size() - 8) + " more items").c_str(), DEBOLE, pnt_font(12, false), DT_LEFT | DT_VCENTER);
		y += pnt_s(22);
	}
	y += pnt_s(6);
	RECT linea = { b.left + pad, y, b.right - pad, y + 1 };
	pnt_riempi(dc, linea, RGB(70, 80, 108));
	y += pnt_s(6);
	RECT tot = { b.left + pad, y, b.right - pad, y + pnt_s(28) };
	pnt_scrivi(dc, tot, "Total", TESTO, pnt_font(15, true), DT_LEFT | DT_VCENTER);
	pnt_scrivi(dc, tot, zeny(g_totale).c_str(), VERDE, pnt_font(16, true), DT_RIGHT | DT_VCENTER);
	y += pnt_s(28);
	if (g_zeny >= 0) {
		RECT z = { b.left + pad, y, b.right - pad, y + pnt_s(24) };
		std::string s = "Your zeny: " + zeny(g_zeny) + "  ->  " + (puo_comprare() ? zeny(g_zeny - g_totale) : std::string("not enough"));
		pnt_scrivi(dc, z, s.c_str(), puo_comprare() ? DEBOLE : ROSSO, pnt_font(13, false), DT_LEFT | DT_VCENTER);
		y += pnt_s(24);
	}
	for (size_t k = 0; k < avvisi.size(); ++k) {
		RECT r = { b.left + pad, y, b.right - pad, y + pnt_s(22) };
		pnt_scrivi(dc, r, avvisi[k].c_str(), (k == 0 && !puo_comprare()) ? ROSSO : ARANCIO, pnt_font(13, false), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
		y += pnt_s(22);
	}
	y += pnt_s(14);
	int bw = pnt_s(130), bh = pnt_s(36);
	g_no = { b.right - pad - bw, y, b.right - pad, y + bh };
	g_si = { g_no.left - pnt_s(10) - bw, y, g_no.left - pnt_s(10), y + bh };
	bool ok = puo_comprare();
	pnt_tondo(dc, g_si, ok ? (g_hover_si ? RGB(110, 185, 255) : BORDO) : RGB(36, 41, 56), ok ? BORDO : RGB(70, 80, 108), pnt_s(8));
	pnt_scrivi(dc, g_si, "Buy (Enter)", ok ? RGB(255, 255, 255) : DEBOLE, pnt_font(14, true), DT_CENTER | DT_VCENTER);
	pnt_tondo(dc, g_no, g_hover_no ? RGB(48, 57, 82) : TITOLO, RGB(70, 80, 108), pnt_s(8));
	pnt_scrivi(dc, g_no, "Cancel (Esc)", TESTO, pnt_font(14, false), DT_CENTER | DT_VCENTER);
}

void conferma_mouse(UINT msg, int x, int y, WPARAM)
{
	if (!g_aperta)
		return;
	g_hover_si = pnt_dentro(g_si, x, y);
	g_hover_no = pnt_dentro(g_no, x, y);
	if (msg == WM_LBUTTONUP) {
		if (g_hover_si)
			compra();
		else if (g_hover_no)
			annulla();
	}
}

bool conferma_tasto(UINT msg, WPARAM wp, LPARAM)
{
	if (!g_aperta) {
		if (g_mangia_char && (msg == WM_CHAR || msg == WM_KEYUP)) {
			if (msg == WM_CHAR)
				g_mangia_char = false;
			return true;
		}
		return false;
	}
	if (msg == WM_KEYDOWN) {
		if (wp == VK_RETURN) {
			compra();
			g_mangia_char = !g_aperta;
		} else if (wp == VK_ESCAPE) {
			annulla();
			g_mangia_char = true;
		}
	}
	return true;
}
