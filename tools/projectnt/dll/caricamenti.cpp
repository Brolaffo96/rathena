// Project NT: misura dei caricamenti dei file (13/12/2026, studio degli sprite caricati in un thread a parte).
// Solo diagnosi: projectnt_diagnosi.ini [diagnosi] caricamenti = 1 (file solo locale). Per ogni fotogramma piu' lungo
// di LENTO ms scrive nel log quanto e' durato, quanto tempo il thread principale ha passato in CFile::Open (lettura
// dal GRF e decompressione, voci_meteo.cpp mio_open) e i file piu' lenti di quel fotogramma.
#include "projectnt.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace {

const double LENTO = 25.0;
int g_acceso = -1;
DWORD g_thread = 0; // thread principale (quello che presenta i fotogrammi)
double g_freq = 0;
struct Letto { std::string nome; double ms; };
std::vector<Letto> g_letti; // fotogramma in corso
double g_open_ms = 0, g_open_altri_ms = 0;
unsigned g_open_n = 0, g_open_altri_n = 0, g_righe = 0;

double ora_ms()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<double>(t.QuadPart) * 1000.0 / g_freq;
}

bool acceso()
{
	if (g_acceso < 0) {
		char ini[MAX_PATH];
		GetModuleFileNameA(nullptr, ini, MAX_PATH);
		char* barra = strrchr(ini, '\\');
		if (barra)
			strcpy_s(barra + 1, ini + MAX_PATH - (barra + 1), "projectnt_diagnosi.ini");
		g_acceso = GetPrivateProfileIntA("diagnosi", "caricamenti", 0, ini) != 0 ? 1 : 0;
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		g_freq = static_cast<double>(f.QuadPart);
		if (g_acceso)
			pnt_log("caricamenti: misura accesa (fotogrammi oltre %.0f ms)", LENTO);
	}
	return g_acceso == 1;
}

} // namespace

// da mio_open (voci_meteo.cpp): prima e dopo la vera Open
double caricamenti_inizio()
{
	return acceso() ? ora_ms() : 0.0;
}

void caricamenti_fine(double inizio, const char* nome)
{
	if (inizio <= 0.0)
		return;
	double ms = ora_ms() - inizio;
	if (GetCurrentThreadId() != g_thread && g_thread != 0) { // thread di caricamento del client
		g_open_altri_ms += ms;
		++g_open_altri_n;
		return;
	}
	g_open_ms += ms;
	++g_open_n;
	if (g_letti.size() < 4000)
		g_letti.push_back({ nome ? nome : "?", ms });
}

// a ogni fotogramma presentato (motore_superfici.cpp)
void caricamenti_fotogramma()
{
	if (!acceso())
		return;
	g_thread = GetCurrentThreadId();
	static double prima = 0;
	double t = ora_ms();
	double dt = prima > 0 ? t - prima : 0;
	prima = t;
	if (dt > LENTO && g_righe < 300) {
		++g_righe;
		std::sort(g_letti.begin(), g_letti.end(), [](const Letto& a, const Letto& b) { return a.ms > b.ms; });
		pnt_log("caricamenti: fotogramma di %.1f ms, CFile::Open %.1f ms in %u file (altri thread %.1f ms in %u)", dt,
			g_open_ms, g_open_n, g_open_altri_ms, g_open_altri_n);
		for (size_t i = 0; i < g_letti.size() && i < 6; ++i)
			pnt_log("caricamenti:     %.2f ms %s", g_letti[i].ms, g_letti[i].nome.c_str());
	}
	g_letti.clear();
	g_open_ms = g_open_altri_ms = 0;
	g_open_n = g_open_altri_n = 0;
}
