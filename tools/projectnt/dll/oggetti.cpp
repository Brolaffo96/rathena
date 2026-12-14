// Project NT: nomi e icone degli oggetti presi dal client (per il catalogo del mercato e la conferma d'acquisto).
//
// Nomi: la tabella che il client riempie leggendo itemInfo (funzione Lua AddItem, 0x66a9d0):
//   [0x1118abc] = gestore delle informazioni degli oggetti; a +8 una std::map<int, voce> (MSVC: testa, quanti).
//   Nodo della mappa: +0 sinistra, +4 padre, +8 destra, +0xd "e' la testa" (nil), +0x10 id, +0x14 voce.
//   Voce: +0x04 nome non identificato, +0x1c risorsa non identificata, +0x40 nome identificato,
//         +0x58 risorsa identificata (std::string MSVC: 16 byte o puntatore, +0x10 lunghezza, +0x14 capacita'),
//         +0x7c numero di slot (dal 6o argomento di AddItem).
// Icone: data\texture\<interfaccia utente, in coreano>\item\<risorsa>.bmp, lette con la classe dei file del client (CFile: legge dai
//   GRF e dalla cartella data come il gioco): 0x4f8880 costruttore, 0x4f9010 Open(nome, 0, 0, 0) -> bool (con il
//   terzo argomento 1 il client mette "data\" davanti al nome: qui il nome e' gia' completo),
//   0x4f88f0 distruttore; dopo Open: [+8] dati, [+0x10] lunghezza. BMP a 8, 24 o 32 bit; il magenta e' trasparente.
#include "projectnt.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

const uintptr_t GESTORE = 0x1118abc;
const uintptr_t ADD_ITEM = 0x66a9d0;
const uint8_t ADD_ITEM_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0x1c, 0x28 };

const uintptr_t FILE_COSTRUTTORE = 0x4f8880;
const uint8_t FILE_COSTRUTTORE_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0xfb, 0x18, 0xbb, 0x00 };
const uintptr_t FILE_OPEN = 0x4f9010;
const uint8_t FILE_OPEN_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0x60, 0x1b, 0xbb, 0x00 };
const uintptr_t FILE_DISTRUTTORE = 0x4f88f0;
const uint8_t FILE_DISTRUTTORE_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0x2b, 0x19, 0xbb, 0x00 };

using tFileCostruttore = void*(__thiscall*)(void* file);
using tFileOpen = bool(__thiscall*)(void* file, const char* nome, int a, int b, int c);
using tFileDistruttore = void(__thiscall*)(void* file);

// "유저인터페이스" in EUC-KR (come nell'eseguibile, 0xd211cc)
const char CARTELLA_ICONE[] = "data\\texture\\\xc0\xaf\xc0\xfa\xc0\xce\xc5\xcd\xc6\xe4\xc0\xcc\xbd\xba\\item\\";

bool g_ok = false;          // indirizzi controllati
bool g_file_ok = false;
bool g_skin_ok = false;
std::vector<PntOggetto> g_oggetti;
std::unordered_map<uint32_t, size_t> g_indice;
std::vector<std::string> g_normalizzati; // stesso ordine di g_oggetti
DWORD g_ultimo_tentativo = 0;

std::unordered_map<std::string, PntIcona> g_icone; // per risorsa

bool leggibile(const void* p, size_t n)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (p == nullptr || VirtualQuery(p, &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT)
		return false;
	if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))
		return false;
	auto fine = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
	return n <= fine - reinterpret_cast<uintptr_t>(p);
}

// std::string di MSVC (32 bit)
std::string stringa(const uint8_t* s)
{
	uint32_t lun = *reinterpret_cast<const uint32_t*>(s + 0x10);
	uint32_t cap = *reinterpret_cast<const uint32_t*>(s + 0x14);
	if (!lun || lun > 200 || cap < lun)
		return {};
	const char* testo = cap >= 16 ? *reinterpret_cast<const char* const*>(s) : reinterpret_cast<const char*>(s);
	if (cap >= 16 && !leggibile(testo, lun))
		return {};
	return std::string(testo, lun);
}

// SkinName: verifica sia il gestore passato dal client sia la funzione che sceglie il nome.
// Non richiamiamo codice del gioco. L'indice attivo cambia prima del salvataggio delle opzioni.
bool riconosci_skin()
{
	const auto* chiamata = reinterpret_cast<const uint8_t*>(0x86df56);
	const auto* lettura = reinterpret_cast<const uint8_t*>(0x51d830);
	const uint8_t salva[] = { 0xb9, 0xd0, 0xc1, 0xe8, 0x00, 0xe8, 0xd0, 0xf8, 0xca, 0xff, 0x50, 0x68, 0xa8, 0x7b, 0xd3, 0x00 };
	const uint8_t nome[] = {
		0x8b, 0xd1, 0x8b, 0x42, 0x1c, 0x83, 0xf8, 0xff, 0x75, 0x14, 0x83, 0x3d, 0x34, 0xc2, 0xe8, 0x00,
		0x10, 0xb8, 0x20, 0xc2, 0xe8, 0x00, 0x0f, 0x43, 0x05, 0x20, 0xc2, 0xe8, 0x00, 0xc3, 0x8d, 0x0c,
		0x40, 0x8b, 0x42, 0x20, 0x83, 0x7c, 0xc8, 0x14, 0x10, 0x8d, 0x04, 0xc8, 0x72, 0x02, 0x8b, 0x00, 0xc3
	};
	return leggibile(chiamata, sizeof(salva)) && !memcmp(chiamata, salva, sizeof(salva)) &&
	       leggibile(lettura, sizeof(nome)) && !memcmp(lettura, nome, sizeof(nome));
}

bool leggi_skin(const uint8_t* gestore, std::string& nome)
{
	if (!leggibile(gestore, 0x2c))
		return false;
	const int indice = *reinterpret_cast<const int*>(gestore + 0x1c);
	if (indice == -1) {
		nome.clear(); // <Basic Skin> usa i GRF, anche se su disco c'e' ancora un'altra scelta.
		return true;
	}
	const auto* elenco = reinterpret_cast<const uintptr_t*>(gestore + 0x20);
	const uintptr_t inizio = elenco[0], fine = elenco[1], limite = elenco[2];
	constexpr size_t passo = 24; // std::string MSVC a 32 bit
	if (indice < 0 || !inizio || fine < inizio || fine > limite || (fine - inizio) % passo ||
	    static_cast<size_t>(indice) >= (fine - inizio) / passo)
		return false;
	const auto* voce = reinterpret_cast<const uint8_t*>(inizio + indice * passo);
	if (!leggibile(voce, passo))
		return false;
	nome = stringa(voce);
	return !nome.empty() && nome.find('\0') == std::string::npos;
}

std::string normalizza(const char* s)
{
	std::string r;
	for (; *s; ++s) {
		unsigned char c = static_cast<unsigned char>(*s);
		if (c < 128 && isalnum(c))
			r += static_cast<char>(tolower(c));
	}
	return r;
}

using Nodo = uint8_t;
bool nil(const Nodo* n)
{
	return n[0xd] != 0;
}
const Nodo* sx(const Nodo* n)
{
	return *reinterpret_cast<Nodo* const*>(n + 0);
}
const Nodo* padre(const Nodo* n)
{
	return *reinterpret_cast<Nodo* const*>(n + 4);
}
const Nodo* dx(const Nodo* n)
{
	return *reinterpret_cast<Nodo* const*>(n + 8);
}

const Nodo* successivo(const Nodo* n)
{
	if (!nil(dx(n))) {
		n = dx(n);
		while (!nil(sx(n)))
			n = sx(n);
		return n;
	}
	const Nodo* p = padre(n);
	while (!nil(p) && n == dx(p)) {
		n = p;
		p = padre(p);
	}
	return p;
}

bool costruisci()
{
	auto gestore = *reinterpret_cast<uint8_t**>(GESTORE);
	if (!leggibile(gestore, 16))
		return false;
	const uint8_t* mappa = gestore + 8;
	const Nodo* testa = *reinterpret_cast<Nodo* const*>(mappa);
	uint32_t quanti = *reinterpret_cast<const uint32_t*>(mappa + 4);
	if (!leggibile(testa, 0x20) || quanti < 100 || quanti > 200000)
		return false;
	std::vector<PntOggetto> v;
	v.reserve(quanti);
	size_t passi = 0;
	for (const Nodo* n = sx(testa); n != testa && !nil(n) && passi <= quanti; n = successivo(n), ++passi) {
		PntOggetto o;
		o.id = *reinterpret_cast<const uint32_t*>(n + 0x10);
		const uint8_t* voce = n + 0x14;
		o.nome = stringa(voce + 0x40);
		o.risorsa = stringa(voce + 0x58);
		int slot = *reinterpret_cast<const int*>(voce + 0x7c);
		o.slot = (slot >= 0 && slot <= 4) ? slot : 0;
		if (o.nome.empty())
			continue;
		v.push_back(std::move(o));
	}
	if (v.size() < 100)
		return false;
	g_oggetti = std::move(v);
	g_indice.clear();
	g_normalizzati.clear();
	g_normalizzati.reserve(g_oggetti.size());
	for (size_t k = 0; k < g_oggetti.size(); ++k) {
		g_indice[g_oggetti[k].id] = k;
		g_normalizzati.push_back(normalizza(g_oggetti[k].nome.c_str()));
	}
	auto prova = g_indice.find(501);
	pnt_log("oggetti: %u nomi letti dal client (501 = \"%s\")", static_cast<unsigned>(g_oggetti.size()),
	        prova != g_indice.end() ? g_oggetti[prova->second].nome.c_str() : "?");
	return true;
}

// Icona da un BMP in memoria: pixel BGRA premoltiplicati (per AlphaBlend), magenta trasparente.
bool decodifica_bmp(const uint8_t* d, size_t n, PntIcona& out, int limite = 256)
{
	if (n < 54 || d[0] != 'B' || d[1] != 'M')
		return false;
	uint32_t inizio = *reinterpret_cast<const uint32_t*>(d + 10);
	auto bi = reinterpret_cast<const BITMAPINFOHEADER*>(d + 14);
	if (bi->biSize < sizeof(*bi) || bi->biSize > n - 14 || inizio < 14 + bi->biSize || inizio > n || bi->biPlanes != 1)
		return false;
	int w = bi->biWidth, h = bi->biHeight;
	if (h < -limite)
		return false;
	bool dal_basso = h > 0;
	if (h < 0)
		h = -h;
	int bit = bi->biBitCount;
	if (w <= 0 || h <= 0 || w > limite || h > limite || bi->biCompression != BI_RGB || (bit != 8 && bit != 24 && bit != 32))
		return false;
	size_t riga = ((static_cast<size_t>(w) * bit + 31) / 32) * 4;
	if (riga * h > n - inizio)
		return false;
	const uint8_t* tavolozza = d + 14 + bi->biSize;
	uint32_t colori = bi->biClrUsed ? bi->biClrUsed : 256;
	if (bit == 8 && (colori > 256 || colori * 4 > inizio - 14 - bi->biSize))
		return false;
	out.w = w;
	out.h = h;
	out.pixel.assign(static_cast<size_t>(w) * h, 0);
	for (int y = 0; y < h; ++y) {
		const uint8_t* src = d + inizio + riga * (dal_basso ? h - 1 - y : y);
		for (int x = 0; x < w; ++x) {
			uint8_t b, g, r;
			if (bit == 8) {
				uint8_t i = src[x];
				if (i >= colori)
					i = 0;
				b = tavolozza[i * 4];
				g = tavolozza[i * 4 + 1];
				r = tavolozza[i * 4 + 2];
			} else {
				const uint8_t* p = src + x * (bit / 8);
				b = p[0];
				g = p[1];
				r = p[2];
			}
			bool trasparente = r >= 0xf0 && g <= 0x10 && b >= 0xf0; // magenta
			out.pixel[static_cast<size_t>(y) * w + x] =
			    trasparente ? 0u : (0xff000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b);
		}
	}
	return true;
}

bool leggi_file(const std::string& nome, std::vector<uint8_t>& dati)
{
	alignas(16) uint8_t file[0x80] = {};
	reinterpret_cast<tFileCostruttore>(FILE_COSTRUTTORE)(file);
	bool ok = false;
	__try {
		if (reinterpret_cast<tFileOpen>(FILE_OPEN)(file, nome.c_str(), 0, 0, 0)) {
			auto p = *reinterpret_cast<const uint8_t**>(file + 8);
			uint32_t n = *reinterpret_cast<const uint32_t*>(file + 0x10);
			if (p != nullptr && n > 0 && n < 32 * 1024 * 1024) { // il terreno (GND) di Lighthalzen e' 6 MB
				dati.assign(p, p + n);
				ok = true;
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	reinterpret_cast<tFileDistruttore>(FILE_DISTRUTTORE)(file);
	return ok;
}

bool costruisci_protetto()
{
	__try {
		return costruisci();
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		pnt_log("oggetti: errore leggendo la tabella del client (0x%08lX)", GetExceptionCode());
		return false;
	}
}

} // namespace

bool pnt_bmp_locale(const std::string& percorso, PntIcona& icona)
{
	std::ifstream file(percorso, std::ios::binary | std::ios::ate);
	if (!file)
		return false;
	std::streamoff n = file.tellg();
	if (n < 54 || n > 512 * 1024)
		return false;
	std::vector<uint8_t> dati(static_cast<size_t>(n));
	return file.seekg(0).read(reinterpret_cast<char*>(dati.data()), dati.size()) &&
	       decodifica_bmp(dati.data(), dati.size(), icona);
}

bool pnt_leggi_file(const char* nome, std::vector<uint8_t>& dati)
{
	return leggi_file(nome, dati);
}

void oggetti_avvio()
{
	g_skin_ok = riconosci_skin();
	pnt_log("skin: %s", g_skin_ok ? "selezione del client" : "client non riconosciuto, uso OptionInfo.lua");
	g_ok = memcmp(reinterpret_cast<void*>(ADD_ITEM), ADD_ITEM_BYTE, sizeof(ADD_ITEM_BYTE)) == 0;
	g_file_ok = memcmp(reinterpret_cast<void*>(FILE_COSTRUTTORE), FILE_COSTRUTTORE_BYTE, sizeof(FILE_COSTRUTTORE_BYTE)) == 0 &&
	            memcmp(reinterpret_cast<void*>(FILE_OPEN), FILE_OPEN_BYTE, sizeof(FILE_OPEN_BYTE)) == 0 &&
	            memcmp(reinterpret_cast<void*>(FILE_DISTRUTTORE), FILE_DISTRUTTORE_BYTE, sizeof(FILE_DISTRUTTORE_BYTE)) == 0;
	pnt_log("oggetti: tabella %s, file del client %s", g_ok ? "ok" : "NON riconosciuta", g_file_ok ? "ok" : "NON riconosciuti");
}

bool pnt_skin_client(std::string& nome)
{
	__try {
		return g_skin_ok && leggi_skin(reinterpret_cast<const uint8_t*>(0xe8c1d0), nome);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool oggetti_pronti()
{
	if (!g_ok)
		return false;
	if (!g_oggetti.empty())
		return true;
	DWORD ora = GetTickCount();
	if (g_ultimo_tentativo != 0 && ora - g_ultimo_tentativo < 2000)
		return false;
	g_ultimo_tentativo = ora;
	return costruisci_protetto();
}

const PntOggetto* oggetto(uint32_t id)
{
	if (!oggetti_pronti())
		return nullptr;
	auto i = g_indice.find(id);
	return i != g_indice.end() ? &g_oggetti[i->second] : nullptr;
}

std::vector<const PntOggetto*> oggetti_cerca(const char* testo, size_t massimo)
{
	std::vector<const PntOggetto*> r;
	if (!oggetti_pronti())
		return r;
	std::string q = normalizza(testo);
	if (q.empty())
		return r;
	bool numero = std::all_of(q.begin(), q.end(), [](char c) { return c >= '0' && c <= '9'; });
	// Punteggio: nome uguale, poi inizio del nome, poi inizio di una parola, poi dentro il nome. A parita', nome corto.
	struct Trovato {
		int punti;
		size_t lun;
		size_t k;
	};
	std::vector<Trovato> t;
	std::string q_parola = std::string(" ") + testo; // inizio di parola nel nome vero
	for (auto& c : q_parola)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	for (size_t k = 0; k < g_oggetti.size(); ++k) {
		const std::string& nn = g_normalizzati[k];
		int punti = -1;
		if (numero && std::to_string(g_oggetti[k].id) == q)
			punti = 0;
		else if (nn == q)
			punti = 1;
		else if (nn.compare(0, q.size(), q) == 0)
			punti = 2;
		else if (nn.find(q) != std::string::npos) {
			std::string basso = " " + g_oggetti[k].nome;
			for (auto& c : basso)
				c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
			punti = basso.find(q_parola) != std::string::npos ? 3 : 4;
		}
		if (punti >= 0)
			t.push_back({ punti, g_oggetti[k].nome.size(), k });
	}
	std::sort(t.begin(), t.end(), [](const Trovato& a, const Trovato& b) {
		if (a.punti != b.punti)
			return a.punti < b.punti;
		if (a.lun != b.lun)
			return a.lun < b.lun;
		return a.k < b.k;
	});
	// Stesso nome per id diversi (es. costumi o copie): restano tutti, il server tiene solo quelli in vendita.
	for (size_t i = 0; i < t.size() && r.size() < massimo; ++i)
		r.push_back(&g_oggetti[t[i].k]);
	return r;
}

const PntIcona* pnt_pezzo_ui(const char* nome)
{
	static std::unordered_map<std::string, PntIcona> pezzi;
	if (!g_file_ok || nome == nullptr)
		return nullptr;
	auto i = pezzi.find(nome);
	if (i != pezzi.end())
		return i->second.w > 0 ? &i->second : nullptr;
	// cartella basic_interface: la stessa delle icone (CARTELLA_ICONE) senza "item" in fondo
	std::string cartella = CARTELLA_ICONE;
	cartella.resize(cartella.size() - 5);
	std::string percorso = nome[0] == '^' ? cartella + (nome + 1) : cartella + "basic_interface\\" + nome;
	PntIcona t;
	std::vector<uint8_t> dati;
	// Gli sfondi della fornace sono 262 x 301. Il limite per le icone resta 256.
	if (!leggi_file(percorso + ".bmp", dati) || !decodifica_bmp(dati.data(), dati.size(), t, 320)) {
		pnt_log("interfaccia: pezzo %s non trovato nei GRF", nome);
		t = PntIcona();
	}
	auto& posto = pezzi[nome];
	posto = std::move(t);
	return posto.w > 0 ? &posto : nullptr;
}

const PntIcona* oggetto_icona(uint32_t id)
{
	const PntOggetto* o = oggetto(id);
	if (o == nullptr || o->risorsa.empty() || !g_file_ok)
		return nullptr;
	auto i = g_icone.find(o->risorsa);
	if (i != g_icone.end())
		return i->second.w > 0 ? &i->second : nullptr;
	PntIcona icona;
	std::vector<uint8_t> dati;
	std::string nome = std::string(CARTELLA_ICONE) + o->risorsa + ".bmp";
	if (!leggi_file(nome, dati) || !decodifica_bmp(dati.data(), dati.size(), icona)) {
		static int errori = 0;
		if (errori++ < 5)
			pnt_log("oggetti: icona di %u non letta (%s)", id, o->risorsa.c_str());
		icona = PntIcona();
	}
	auto& posto = g_icone[o->risorsa];
	posto = std::move(icona);
	return posto.w > 0 ? &posto : nullptr;
}
