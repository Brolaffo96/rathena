// Project NT: voci della scheda "Display", gruppo "Weather & music" della finestra Project NT Settings (gruppo H di
// tools/projectnt/client/impostazioni_piano.md). Le usa solo il server (src/custom/projectnt_meteo.hpp): qui si
// registrano e basta. Voci dell'account: valgono su ogni PC.
#include "projectnt.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <string>

void voci_meteo_avvio()
{
	PntVoce v;
	v.scheda = "World";
	v.gruppo = "Weather";
	v.dove = PntSalva::Account;

	v.chiave = "meteo";
	v.titolo = "Weather";
	v.aiuto = "Map weather: the weather of each map. Off: no weather. The others: that weather on every map, only for you.";
	v.tipo = PntVoceTipo::Scelta;
	v.scelte = { "Map weather", "Off", "Snow", "Sakura", "Leaves", "Fog", "Clouds" };
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Sound";
	v.gruppo = "Music";
	v.dove = PntSalva::Account;
	v.chiave = "musica_npc";
	v.titolo = "Ignore music from NPCs and events";
	v.aiuto = "NPCs, events and instances can't change your music: you always hear the music of the map.";
	pnt_voce(v);

	v.chiave = "muta_canzoni";
	v.titolo = "Mute Bard and Dancer songs";
	v.aiuto = "No music when someone plays a song. You still see the animation and get the buff.";
	pnt_voce(v);
}

// --- Musica delle canzoni di Bard e Dancer (voce "muta_canzoni") ------------------------------------------------------
// La musica parte quando il client riceve "skill usata" di una canzone (in Project NT le canzoni sono buff di party,
// src/custom/projectnt_song.hpp) e dura anche 20 secondi. Il server non la puo' togliere senza togliere anche
// l'animazione, quindi la toglie la DLL, a ogni riproduzione:
// - CFile::Open (0x4f9010, la stessa di oggetti.cpp): quando il client legge il file di una canzone (una volta sola,
//   poi lo tiene in memoria) se ne tiene l'impronta (i primi byte);
// - AIL_set_sample_file / AIL_set_3D_sample_file di Miles (mss32.dll, tabella delle importazioni; non controllate
//   dall'anti-trucchi): con la voce accesa, se il suono e' una canzone si da' a Miles un WAV muto al suo posto.
// Il suono del client resta intatto: la voce si accende e si spegne quando si vuole. Prove scartate: Open che risponde
// "non trovato" (finestra "Wave :: Cannot find File"); azzerare i campioni dopo Open (il client tiene il suono muto in
// memoria fino alla chiusura del gioco).
// Diario: i primi 400 nomi di .wav diversi aperti finiscono in projectnt_dll.log ("suoni: ..."), per trovare i nomi.

namespace {

const uintptr_t FILE_OPEN = 0x4f9010;
const uint8_t FILE_OPEN_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68, 0x60, 0x1b, 0xbb, 0x00 };
using tFileOpen = bool(__thiscall*)(void* file, const char* nome, int a, int b, int c);
tFileOpen g_open = nullptr;

// Nomi dei file (senza cartella, minuscoli) della musica delle canzoni. Quelli usati dal client 2022 sono in
// wav\effect\ con il nome coreano della skill (EUC-KR, scritti come byte; trovati con il diario "suoni:" il 06/12/2026).
// Quelli inglesi in wav\ sono dei client vecchi: restano per sicurezza.
const char* const CANZONI[] = {
	"\xbc\xae\xbe\xe7\xc0\xc7\x20\xbe\xee\xbd\xd8\xbd\xc5.wav", // Assassin Cross of Sunset
	"\xba\xea\xb6\xf3\xb1\xe2\xc0\xc7\x20\xbd\xc3.wav", // Poem of Bragi
	"\xc0\xcc\xb5\xd0\xc0\xc7\x20\xbb\xe7\xb0\xfa.wav", // Apple of Idun
	"\xc8\xef\xbe\xf3\xb0\xc5\xb8\xb2.wav", // Humming
	"\xc7\xe0\xbf\xee\xc0\xc7.wav", // Fortune's Kiss
	"\xb4\xe7\xbd\xc5\xc0\xbb\x20\xc0\xa7\xc7\xd1\x20\xbc\xad\xba\xf1\xbd\xba.wav", // Service for You
	"\xb3\xaa\xb8\xa6\xc0\xd8\xc1\xf6\xb8\xbb\xbe\xc6\xbf\xe4.wav", // Don't Forget Me
	"\xc0\xda\xc0\xe5\xb0\xa1.wav", // Lullaby
	"\xbf\xb5\xbf\xf8\xc0\xc7\x20\xc8\xa5\xb5\xb7.wav", // Eternal Chaos
	"\xc0\xfc\xc0\xe5\xc0\xc7.wav", // Drum on the Battlefield
	"\xb4\xcf\xba\xa7\xb7\xee\xb0\xd5\xc0\xc7\x20\xb9\xdd\xc1\xf6.wav", // Ring of Nibelungen
	"\xb7\xce\xc5\xb0.wav", // Loki's Veil
	"\xbd\xc9\xbf\xac\xbc\xd3\xc0\xb8\xb7\xce.wav", // Into the Abyss
	"\xb1\xe8\xbc\xad\xb9\xe6\xb5\xb7.wav", // Mr. Kim A Rich Man
	"\xba\xd2\xbb\xe7\xbd\xc5.wav", // Siegfried
	"\xc7\xec\xb8\xa3\xb8\xf0\xb5\xe5\xc0\xc7\x20\xc1\xf6\xc6\xce\xc0\xcc.wav", // Wand of Hermod
	"\xb0\xed\xbc\xba\xb9\xe6\xb0\xa1.wav", // Dissonance (probabilmente)
	"bragis_poem.wav", "humming.wav", "assassin_of_sunset.wav", "ring_of_nibelungen.wav", "in_to_the_abyss.wav",
	"dont_forget_me_not.wav", "chaos_of_eternity.wav",
};

std::set<std::string> g_visti;

std::string base_minuscola(const char* nome)
{
	const char* b = nome;
	for (const char* p = nome; *p; ++p)
		if (*p == '\\' || *p == '/')
			b = p + 1;
	std::string s(b);
	for (char& c : s)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

// true = file di una canzone (e scrive il nome nel diario la prima volta)
bool e_canzone(const char* nome)
{
	size_t n = strlen(nome);
	if (n < 4 || _stricmp(nome + n - 4, ".wav") != 0)
		return false;
	std::string b = base_minuscola(nome);
	if (g_visti.size() < 400 && g_visti.insert(b).second)
		pnt_log("suoni: %s", nome);
	for (const char* c : CANZONI)
		if (b == c)
			return true;
	return false;
}

// Impronte delle canzoni: i primi IMPRONTA byte del file (testata del WAV e inizio dei campioni). Il client copia il
// file cosi' com'e' nel suo suono (CWaveRes, vtable 0xd67f4c, Load 0xa08f60) e da' quella copia a Miles.
const size_t IMPRONTA = 128;
std::set<std::string> g_impronte;

// Dopo Open di un file: se e' una canzone ne tiene l'impronta
void ricorda(void* file, const char* nome)
{
	if (nome == nullptr || !e_canzone(nome))
		return;
	auto f = static_cast<uint8_t*>(file);
	const uint8_t* d = *reinterpret_cast<uint8_t**>(f + 8);
	uint32_t n = *reinterpret_cast<uint32_t*>(f + 0x10);
	if (d == nullptr || n < IMPRONTA || memcmp(d, "RIFF", 4) != 0)
		return;
	if (g_impronte.insert(std::string(reinterpret_cast<const char*>(d), IMPRONTA)).second)
		pnt_log("suoni: canzone riconosciuta: %s", nome);
}

void ricorda_sicuro(void* file, const char* nome)
{
	__try {
		ricorda(file, nome);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

bool __fastcall mio_open(void* file, void* /*edx*/, const char* nome, int a, int b, int c)
{
	double t0 = caricamenti_inizio();
	bool ok = g_open(file, nome, a, b, c);
	caricamenti_fine(t0, nome);
	if (ok) {
		ricorda_sicuro(file, nome);
		// motore Direct3D 11: luci della mappa dall'RSW (motore_luci.cpp; dati in [+8], lunghezza in [+0x10])
		if (motore_luci_attive_file())
			motore_luci_file(nome, *reinterpret_cast<void**>(static_cast<char*>(file) + 8),
				*reinterpret_cast<uint32_t*>(static_cast<char*>(file) + 0x10));
	}
	return ok;
}

// Un WAV muto (PCM 16 bit, mono, 22050 Hz, 0,1 s) da dare a Miles al posto della canzone
struct WavMuto {
	char riff[4]; uint32_t lung; char wave[4];
	char fmt[4]; uint32_t lung_fmt; uint16_t formato, canali; uint32_t frequenza, byte_al_secondo; uint16_t blocco, bit;
	char data[4]; uint32_t lung_data;
	int16_t campioni[2205];
};
WavMuto g_muto = {
	{ 'R', 'I', 'F', 'F' }, sizeof(WavMuto) - 8, { 'W', 'A', 'V', 'E' },
	{ 'f', 'm', 't', ' ' }, 16, 1, 1, 22050, 44100, 2, 16,
	{ 'd', 'a', 't', 'a' }, sizeof(int16_t) * 2205, {},
};

bool e_impronta(const void* immagine)
{
	return g_impronte.count(std::string(static_cast<const char*>(immagine), IMPRONTA)) != 0;
}

// Questa immagine di file e' una canzone da non suonare?
bool da_mutare(const void* immagine)
{
	if (immagine == nullptr || g_impronte.empty() || pnt_impostazione("muta_canzoni") == 0)
		return false;
	__try {
		return e_impronta(immagine);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

using tSetSampleFile = int(__stdcall*)(void* campione, const void* immagine, int blocco);
using tSet3DSampleFile = uint32_t(__stdcall*)(void* campione, const void* immagine);
tSetSampleFile g_set_sample_file = nullptr;
tSet3DSampleFile g_set_3d_sample_file = nullptr;

int __stdcall mio_set_sample_file(void* campione, const void* immagine, int blocco)
{
	if (da_mutare(immagine))
		immagine = &g_muto;
	return g_set_sample_file(campione, immagine, blocco);
}

uint32_t __stdcall mio_set_3d_sample_file(void* campione, const void* immagine)
{
	if (da_mutare(immagine))
		immagine = &g_muto;
	return g_set_3d_sample_file(campione, immagine);
}

}

// dllmain.cpp, DOPO oggetti_avvio (che controlla i byte originali di Open prima che li cambiamo)
void canzoni_avvio()
{
	g_open = reinterpret_cast<tFileOpen>(pnt_aggancia(FILE_OPEN, FILE_OPEN_BYTE, sizeof(FILE_OPEN_BYTE),
	                                                  reinterpret_cast<void*>(&mio_open), "canzoni (CFile::Open)"));
	HMODULE mss = GetModuleHandleA("mss32.dll");
	bool a = mss != nullptr && pnt_aggancia_iat(reinterpret_cast<void*>(GetProcAddress(mss, "_AIL_set_sample_file@12")),
	                                            reinterpret_cast<void*>(&mio_set_sample_file),
	                                            reinterpret_cast<void**>(&g_set_sample_file));
	bool b = mss != nullptr && pnt_aggancia_iat(reinterpret_cast<void*>(GetProcAddress(mss, "_AIL_set_3D_sample_file@8")),
	                                            reinterpret_cast<void*>(&mio_set_3d_sample_file),
	                                            reinterpret_cast<void**>(&g_set_3d_sample_file));
	pnt_log("canzoni: AIL_set_sample_file %s, AIL_set_3D_sample_file %s", a ? "agganciata" : "NON trovata",
	        b ? "agganciata" : "NON trovata");
}
