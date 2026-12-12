#include <algorithm>
// Project NT: il cursore del gioco sopra le nostre finestre (05/12/2026, chiesto da Simone).
//
// Il gioco disegna il suo cursore dentro il fotogramma, prima che la DLL disegni le sue finestre: sopra il catalogo e
// la conferma il cursore restava sotto, e prima si disegnava la freccia di Windows. Ora si disegna lo stesso sprite
// del gioco, con la forma e il fotogramma del momento:
// - 0x660d90 (metodo del modo di gioco, ecx = [0xe8e304]) disegna il cursore con data\sprite\cursors.act/.spr:
//   azione in [modo + 0x50], fotogramma (gia' calcolato dal gioco, animato) in [modo + 0x54], scala 1.
// - Qui si leggono i due file con CFile (pnt_leggi_file) e si disegnano gli strati del fotogramma: l'offset di uno
//   strato e' il centro dell'immagine rispetto alla punta del mouse.
// - Come sopra le finestre di Gravity (inventario ecc.): sempre la freccia normale (azione 0), animata come fa il
//   gioco (0x660d90: un fotogramma ogni 4 x 24 ms per l'azione 0), anche se sotto la finestra c'e' un mostro o un NPC.
// Se qualcosa non va (file che non si legge, valori strani) si torna alla freccia di Windows.
#include "projectnt.hpp"

#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace {


struct Strato {
	int x, y, spr, tipo; // tipo 0 = immagine a palette, 1 = RGBA
	bool specchio;
	uint8_t alfa;
	float scala_x, scala_y;
};
struct Fotogramma {
	std::vector<Strato> strati;
	HCURSOR nativo = nullptr;
	ULONGLONG riprova_dopo = 0;
};
using Azione = std::vector<Fotogramma>;

bool g_provato = false, g_pronto = false;
std::vector<Azione> g_azioni;
std::vector<PntIcona> g_pal, g_rgba;      // immagini dello SPR (premoltiplicate)
// Una stessa immagine puo' cambiare dimensione durante l'animazione.
using Variante = std::tuple<int, int, int, int>; // immagine, alfa/specchio, larghezza, altezza
std::map<Variante, PntIcona> g_varianti;

template <typename T>
bool leggi(const std::vector<uint8_t>& d, size_t& o, T& v)
{
	if (o + sizeof(T) > d.size())
		return false;
	memcpy(&v, d.data() + o, sizeof(T));
	o += sizeof(T);
	return true;
}

bool leggi_spr(const std::vector<uint8_t>& d)
{
	if (d.size() < 8 || d[0] != 'S' || d[1] != 'P')
		return false;
	size_t o = 2;
	uint16_t ver = 0, npal = 0, nrgba = 0;
	leggi(d, o, ver);
	leggi(d, o, npal);
	if (ver >= 0x200)
		leggi(d, o, nrgba);
	if (d.size() < 1024)
		return false;
	const uint8_t* tavolozza = d.data() + d.size() - 1024; // 256 x RGBA (l'indice 0 e' trasparente)
	for (int i = 0; i < npal; ++i) {
		uint16_t w = 0, h = 0;
		if (!leggi(d, o, w) || !leggi(d, o, h))
			return false;
		std::vector<uint8_t> indici;
		indici.reserve(static_cast<size_t>(w) * h);
		if (ver >= 0x201) { // RLE: 0 seguito dal numero di zeri
			uint16_t n = 0;
			if (!leggi(d, o, n) || o + n > d.size())
				return false;
			for (size_t k = 0; k < n && indici.size() < static_cast<size_t>(w) * h; ++k) {
				uint8_t b = d[o + k];
				if (b == 0 && k + 1 < n) {
					uint8_t c = d[o + ++k];
					indici.insert(indici.end(), c == 0 ? 1 : c, 0);
				} else
					indici.push_back(b);
			}
			o += n;
		} else {
			if (o + static_cast<size_t>(w) * h > d.size())
				return false;
			indici.assign(d.begin() + o, d.begin() + o + static_cast<size_t>(w) * h);
			o += static_cast<size_t>(w) * h;
		}
		indici.resize(static_cast<size_t>(w) * h, 0);
		PntIcona ic;
		ic.w = w;
		ic.h = h;
		ic.pixel.resize(indici.size());
		for (size_t k = 0; k < indici.size(); ++k) {
			uint8_t idx = indici[k];
			if (idx == 0) {
				ic.pixel[k] = 0;
				continue;
			}
			const uint8_t* c = tavolozza + idx * 4;
			ic.pixel[k] = 0xff000000u | (c[0] << 16) | (c[1] << 8) | c[2];
		}
		g_pal.push_back(std::move(ic));
	}
	for (int i = 0; i < nrgba; ++i) { // ABGR, righe dal basso
		int16_t w = 0, h = 0;
		if (!leggi(d, o, w) || !leggi(d, o, h) || w <= 0 || h <= 0 || o + static_cast<size_t>(w) * h * 4 > d.size())
			return false;
		PntIcona ic;
		ic.w = w;
		ic.h = h;
		ic.pixel.resize(static_cast<size_t>(w) * h);
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x) {
				const uint8_t* p = d.data() + o + (static_cast<size_t>(h - 1 - y) * w + x) * 4;
				uint32_t a = p[0], b = p[1], g = p[2], r = p[3];
				ic.pixel[static_cast<size_t>(y) * w + x] = (a << 24) | ((r * a / 255) << 16) | ((g * a / 255) << 8) | (b * a / 255);
			}
		o += static_cast<size_t>(w) * h * 4;
		g_rgba.push_back(std::move(ic));
	}
	return true;
}

bool leggi_act(const std::vector<uint8_t>& d)
{
	if (d.size() < 16 || d[0] != 'A' || d[1] != 'C')
		return false;
	size_t o = 2;
	uint16_t ver = 0, nazioni = 0;
	leggi(d, o, ver);
	leggi(d, o, nazioni);
	o = 16;
	for (int a = 0; a < nazioni; ++a) {
		uint32_t nfot = 0;
		if (!leggi(d, o, nfot) || nfot > 1000)
			return false;
		Azione az;
		for (uint32_t f = 0; f < nfot; ++f) {
			o += 32; // riquadri (non usati)
			uint32_t nstrati = 0;
			if (!leggi(d, o, nstrati) || nstrati > 1000)
				return false;
			Fotogramma fot;
			for (uint32_t l = 0; l < nstrati; ++l) {
				int32_t x = 0, y = 0, spr = 0, specchio = 0, rot = 0, tipo = 0;
				uint32_t colore = 0xffffffff;
				float scala_x = 1.0f, scala_y = 1.0f;
				if (!leggi(d, o, x) || !leggi(d, o, y) || !leggi(d, o, spr) || !leggi(d, o, specchio))
					return false;
				if (ver >= 0x200) {
					if (!leggi(d, o, colore) || !leggi(d, o, scala_x))
						return false;
					scala_y = scala_x; // fino ad ACT 2.3 la scala e' unica
					if (ver >= 0x204 && !leggi(d, o, scala_y))
						return false;
					if (!leggi(d, o, rot) || !leggi(d, o, tipo))
						return false;
					if (ver >= 0x205)
						o += 8; // larghezza, altezza
				}
				fot.strati.push_back({ x, y, spr, tipo, specchio != 0, static_cast<uint8_t>(colore >> 24), scala_x, scala_y });
			}
			if (ver >= 0x200)
				o += 4; // evento
			if (ver >= 0x203) {
				uint32_t nattacchi = 0;
				if (!leggi(d, o, nattacchi) || nattacchi > 100)
					return false;
				o += nattacchi * 16;
			}
			az.push_back(std::move(fot));
		}
		g_azioni.push_back(std::move(az));
	}
	return !g_azioni.empty();
}

void carica()
{
	g_provato = true;
	std::vector<uint8_t> act, spr;
	if (!pnt_leggi_file("data\\sprite\\cursors.act", act) || !pnt_leggi_file("data\\sprite\\cursors.spr", spr)) {
		pnt_log("cursore: cursors.act/.spr non letti, resta la freccia di Windows");
		return;
	}
	g_pronto = leggi_spr(spr) && leggi_act(act);
	pnt_log("cursore: %s (%u azioni, %u immagini)", g_pronto ? "sprite del gioco pronto" : "file non validi",
	        static_cast<unsigned>(g_azioni.size()), static_cast<unsigned>(g_pal.size() + g_rgba.size()));
}

// Campiona al centro del pixel, senza sfumare i bordi degli sprite.
int pixel_sorgente(int pos, int originale, int destinazione)
{
	return (2 * pos + 1) * originale / (2 * destinazione);
}

// Immagine di uno strato, con scala, specchio e trasparenza (in cache)
const PntIcona* immagine(const Strato& s)
{
	const std::vector<PntIcona>& v = s.tipo == 1 ? g_rgba : g_pal;
	if (s.spr < 0 || s.spr >= static_cast<int>(v.size()))
		return nullptr;
	const PntIcona& o = v[s.spr];
	float larghezza = o.w * s.scala_x, altezza = o.h * s.scala_y;
	if (!(larghezza > 0 && larghezza <= 128 && altezza > 0 && altezza <= 128))
		return nullptr;
	int w = std::max(1, static_cast<int>(larghezza + 0.5f));
	int h = std::max(1, static_cast<int>(altezza + 0.5f));
	Variante chiave{ (s.tipo == 1 ? 0x10000 : 0) + s.spr, (s.alfa << 1) | (s.specchio ? 1 : 0), w, h };
	auto it = g_varianti.find(chiave);
	if (it != g_varianti.end())
		return &it->second;
	PntIcona n;
	n.w = w;
	n.h = h;
	n.pixel.resize(static_cast<size_t>(w) * h);
	for (int y = 0; y < h; ++y) {
		int sy = pixel_sorgente(y, o.h, h);
		for (int x = 0; x < w; ++x) {
			int sx = pixel_sorgente(x, o.w, w);
			uint32_t p = o.pixel[static_cast<size_t>(sy) * o.w + (s.specchio ? o.w - 1 - sx : sx)];
			if (s.alfa != 255) {
				uint32_t a = (p >> 24) * s.alfa / 255, r = ((p >> 16) & 0xff) * s.alfa / 255,
				         g = ((p >> 8) & 0xff) * s.alfa / 255, b = (p & 0xff) * s.alfa / 255;
				p = (a << 24) | (r << 16) | (g << 8) | b;
			}
			n.pixel[static_cast<size_t>(y) * w + x] = p;
		}
	}
	return &g_varianti.emplace(chiave, std::move(n)).first->second;
}

bool disegna_sprite(HDC dc, int x, int y)
{
	if (!g_provato)
		carica();
	if (!g_pronto)
		return false;
	const Azione& az = g_azioni[0]; // freccia normale, come sopra le finestre di Gravity
	if (az.empty())
		return false;
	int fot = static_cast<int>((GetTickCount() / 24 / 4) % az.size());
	bool qualcosa = false;
	for (const Strato& s : az[fot].strati) {
		const PntIcona* ic = immagine(s);
		if (ic == nullptr || ic->w <= 0)
			continue;
		pnt_disegna_pezzo(dc, x + s.x - ic->w / 2, y + s.y - ic->h / 2, ic->w, ic->h, ic);
		qualcosa = true;
	}
	return qualcosa;
}

} // namespace

void cursore_disegna(HDC dc, int x, int y)
{
	int m = pnt_s(96.0f); // lo sprite del cursore (anche animato) sta qui dentro
	pnt_strato_area(x - m, y - m, x + 2 * m, y + 2 * m); // motore Direct3D 11 (motore_strato.cpp)
	bool ok = false;
	__try {
		ok = disegna_sprite(dc, x, y);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	if (!ok) {
		int lato = pnt_s(32.0f);
		DrawIconEx(dc, x, y, LoadCursor(nullptr, IDC_ARROW), lato, lato, 0, nullptr, DI_NORMAL);
	}
}

// Windows positions the pointer. The client still picks its action and frame.
namespace {
HWND owner = nullptr;
HCURSOR current = nullptr, previous = nullptr;
int raised = 0;
bool drawn = false;
size_t g_nativi = 0;

HCURSOR make_pointer(const Fotogramma& layers) {
    int l=0,t=0,r=1,b=1;
    bool visible=false;
    for (const auto& s: layers.strati) {
        auto im=immagine(s);
        if (!im || !s.alfa) continue;
        if (s.x < -128 || s.x > 128 || s.y < -128 || s.y > 128) return nullptr;
        int x=s.x-im->w/2, y=s.y-im->h/2;
        l=std::min(l,x); t=std::min(t,y);
        r=std::max(r,x+im->w); b=std::max(b,y+im->h);
    }
    int size=32;
    while (size<128 && (size<r-l || size<b-t)) size*=2;
    if (size<r-l || size<b-t) return nullptr;
    BITMAPINFO info={};
    auto& hdr=info.bmiHeader;
    hdr.biSize=sizeof(hdr); hdr.biWidth=size; hdr.biHeight=-size;
    hdr.biPlanes=1; hdr.biBitCount=32; hdr.biCompression=BI_RGB;
    void* bits=nullptr;
    HBITMAP color=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if (!color) return nullptr;
    auto out=static_cast<uint32_t*>(bits);
    memset(out,0,size*size*4);
    unsigned char mask[2048]={};
    for (const auto& s: layers.strati) {
        auto im=immagine(s);
        if (!im || !s.alfa) continue;
        int x=s.x-im->w/2-l, y=s.y-im->h/2-t;
        for(int j=0;j<im->h;++j) for(int i=0;i<im->w;++i) {
            uint32_t p=im->pixel[j*im->w+i], a=p>>24;
            if (!a) continue;
            visible=true;
            auto& dst=out[(y+j)*size+x+i];
            uint32_t result=0;
            for(int k=0;k<32;k+=8)
                result|=(((p>>k)&255)+(((dst>>k)&255)*(255-a)+127)/255)<<k;
            dst=result;
        }
    }
    HCURSOR h=nullptr;
    if (visible) {
        for(int i=0;i<size*size;++i) if(!(out[i]>>24)) mask[i/8]|=128>>(i%8);
        HBITMAP mono=CreateBitmap(size,size,1,1,mask);
        if (mono) {
            ICONINFO ii={FALSE,DWORD(-l),DWORD(-t),mono,color};
            h=CreateIconIndirect(&ii);
            DeleteObject(mono);
        }
    }
    DeleteObject(color);
    return h;
}

void release_pointer() {
    if (current && GetCursor()==current) SetCursor(previous);
    current=nullptr;
    while (raised>0) { ShowCursor(FALSE); --raised; }
}
bool use_pointer(int a,int f) {
    if (GetForegroundWindow()!=owner) return false;
    POINT pt;
    RECT rc;
    if (!GetCursorPos(&pt) || WindowFromPoint(pt)!=owner ||
        !ScreenToClient(owner,&pt) || !GetClientRect(owner,&rc) || !PtInRect(&rc,pt)) return false;
    if (!g_provato) carica();
    if (!g_pronto) return false;
    if (cursor_overlay() && !g_azioni[0].empty()) {
        a=0; f=int((GetTickCount()/96)%g_azioni[0].size());
    }
    if (unsigned(a)>=g_azioni.size() || unsigned(f)>=g_azioni[a].size()) return false;
	Fotogramma& fot = g_azioni[a][f];
	if (!fot.nativo) {
		if (g_nativi >= 512 || GetTickCount64() < fot.riprova_dopo)
			return false;
		fot.nativo = make_pointer(fot);
		if (!fot.nativo) {
			// Un errore temporaneo di Windows non deve disattivare il fotogramma per tutta la sessione.
			fot.riprova_dopo = GetTickCount64() + 1000;
			return false;
		}
		++g_nativi;
	}
    if (!current) previous=GetCursor();
    current=fot.nativo;
    if (GetCursor()!=current) SetCursor(current);
    CURSORINFO ci={sizeof(ci)};
    if (!GetCursorInfo(&ci)) return false;
    if (!ci.flags && !raised) {
        do { ++raised; } while (ShowCursor(TRUE)<0 && raised<8);
        ci.cbSize = sizeof(ci);
        if (!GetCursorInfo(&ci)) return false;
    }
    if (!(ci.flags&CURSOR_SHOWING) || ci.hCursor!=current) return false;
    static bool reported=false;
    if (!reported) { reported=true; pnt_log("native cursor: visible, ShowCursor balance %d",raised); }
    drawn=true;
    return true;
}

using Draw = void (__thiscall*)(void*,int,int,void*,void*,int,int,float,float,unsigned,int);
void __fastcall cursor_draw(void* self,void*,int x,int y,void* spr,void* act,int a,int f,float scale,float angle,unsigned tint,int flags) {
    bool ok=false;
    __try { ok=use_pointer(a,f); } __except(EXCEPTION_EXECUTE_HANDLER) { ok=false; }
    if (ok) return;
    release_pointer();
    reinterpret_cast<Draw>(0x660f60)(self,x,y,spr,act,a,f,scale,angle,tint,flags);
}
}

void cursor_install(HWND finestra)
{
	if (GetWindowThreadProcessId(finestra, nullptr) != GetCurrentThreadId()) {
		pnt_log("cursore: thread diverso da quello della finestra, resta il disegno del gioco");
		return;
	}
	// Solo la chiamata che disegna il cursore, dopo la scelta del fotogramma da parte del gioco.
	auto chiamata = reinterpret_cast<unsigned char*>(0x660f1b);
	const unsigned char attesi[] = { 0xe8, 0x40, 0, 0, 0, 0x5f, 0x5e, 0x5b };
	if (memcmp(chiamata, attesi, sizeof(attesi)) != 0) {
		pnt_log("cursore: byte inattesi a 0x00660F1B, resta il disegno del gioco (eseguibile diverso?)");
		return;
	}
	DWORD vecchia;
	if (!VirtualProtect(chiamata, 5, PAGE_EXECUTE_READWRITE, &vecchia)) {
		pnt_log("cursore: VirtualProtect non riuscita (errore %lu), resta il disegno del gioco", GetLastError());
		return;
	}
	owner = finestra;
	auto distanza = reinterpret_cast<uintptr_t>(&cursor_draw) - reinterpret_cast<uintptr_t>(chiamata + 5);
	memcpy(chiamata + 1, &distanza, 4);
	if (!VirtualProtect(chiamata, 5, vecchia, &vecchia))
		pnt_log("cursore: ripristino della protezione non riuscito (errore %lu)", GetLastError());
	if (!FlushInstructionCache(GetCurrentProcess(), chiamata, 5))
		pnt_log("cursore: FlushInstructionCache non riuscita (errore %lu)", GetLastError());
	pnt_log("cursore: aggancio nativo installato");
}

bool cursor_message(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if (w!=owner) return false;
    if (msg==WM_SETCURSOR && LOWORD(lp)==HTCLIENT && current && GetForegroundWindow()==w) {
        SetCursor(current); return true;
    }
    if (msg==WM_KILLFOCUS || msg==WM_DESTROY || (msg==WM_ACTIVATEAPP && !wp) ||
        (msg==WM_SETCURSOR && LOWORD(lp)!=HTCLIENT)) release_pointer();
    if (msg==WM_DESTROY) {
		for (Azione& azione : g_azioni)
			for (Fotogramma& fot : azione) {
				if (fot.nativo)
					DestroyCursor(fot.nativo);
				fot.nativo = nullptr;
				fot.riprova_dopo = 0;
			}
		g_nativi = 0;
		owner = nullptr;
    }
    return false;
}
bool cursor_end_frame() {
    if (!drawn) release_pointer();
    drawn=false;
    return current!=nullptr;
}
