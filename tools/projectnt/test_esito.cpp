// Da un prompt MSVC x86, nella radice del progetto:
// cl /EHsc /std:c++17 tools/projectnt/test_esito.cpp tools/projectnt/dll/raffina.cpp user32.lib gdi32.lib
#include "dll/projectnt.hpp"
#include "dll/raffina_lettura.hpp"
#include "../../src/custom/projectnt_raffina_esito.hpp"
#include <cassert>
#include <cstdio>
#include <map>
namespace rete = projectnt::raffina::rete;
static_assert(6 < rete::VERSIONE && 7 >= rete::VERSIONE, "Il client ping v6 usa il dialogo, il v7 la finestra");

// Client senza risorse grafiche. Osserva le scritte e usa le relative aree per i clic.
static std::map<std::string, RECT> schermo;
static std::map<std::string, UINT> formato;
static std::map<std::string, COLORREF> colore;
static uint16_t inviato;
static uint32_t sessione_classica;
static std::string avviso;
void pnt_avviso(const char* testo, int) { avviso = testo; }
static rete::Richiesta scelta;
static rete::Conferma confermata;
static size_t lunghezza_conferma;
bool pnt_manda(uint16_t tipo, const void* dati, size_t n) {
	inviato = tipo;
	if (tipo == rete::CZ_CLASSICO) {
		assert(n == sizeof(sessione_classica));
		memcpy(&sessione_classica, dati, n);
	} else if (tipo == rete::CZ_SCELTA) {
		assert(n == 9 || n == 11);
		scelta = {};
		memcpy(&scelta, dati, n);
		assert(n == (scelta.posizione ? 11 : 9));
	} else if (tipo == rete::CZ_CONFERMA) {
		assert(n <= sizeof(confermata));
		confermata = {};
		memcpy(&confermata, dati, n);
		lunghezza_conferma = n;
	}
	return true;
}
static bool oggetti_caricati = true;
bool oggetti_pronti() { return oggetti_caricati; }
const PntOggetto* oggetto(uint32_t id) {
	if (!oggetti_pronti())
		return nullptr;
	static const PntOggetto knife{1201, "Knife", "", 3}, card{4001, "Poring Card"};
	return id == knife.id ? &knife : &card;
}
void tema_testo_formattato(HDC, const RECT& r, const char* s, PntColore tinta, HFONT, UINT stile) {
	schermo[s] = r;
	formato[s] = stile;
	colore[s] = tema_colore(tinta);
}
void tema_testo(HDC, const RECT& r, const char* s, PntColore tinta, int, bool, UINT) { schermo[s] = r; colore[s] = tema_colore(tinta); }
void tema_bottone(HDC, const RECT& r, const char* s, PntStato, bool, bool) { schermo[s] = r; }
void tema_con_skin(HDC dc, void (*f)(HDC)) { f(dc); }
void pnt_disegna_in_scala(HDC dc, float, void (*f)(HDC)) { f(dc); }
int pnt_schermo_larghezza() { return 1024; }
int pnt_schermo_altezza() { return 768; }
float pnt_scala() { return 1; }
int pnt_k() { return 1; }
int pnt_s(float v) { return int(v); }
bool pnt_dentro(const RECT& r, int x, int y) { return PtInRect(&r, {x, y}); }
int pnt_larghezza_testo(HDC, const char* s, HFONT) { return int(strlen(s)) * 6; }
void pnt_numero(char* s, size_t n, int64_t v) { snprintf(s, n, "%lld", v); }
bool pnt_leggi_file(const char*, std::vector<uint8_t>&) { return false; }
const PntIcona* oggetto_icona(uint32_t) { return nullptr; }
HFONT pnt_font(int, bool) { return nullptr; }
COLORREF tema_colore(PntColore c) { return static_cast<COLORREF>(c); }
PntTitolo tema_titolo_classico(HDC, const RECT&, const char*, int, int, bool) { return {}; }
bool pnt_info_oggetto(uint32_t, uint8_t, uint32_t, uint8_t, const uint32_t*, const RECT&) { return false; }
void pnt_ridisegna(void (*)(HDC)) {}
void pnt_libera_bitmap(const PntIcona*) {}
void pnt_bordo(HDC, const RECT&, COLORREF) {}
void pnt_riempi(HDC, const RECT&, COLORREF) {}
void tema_spunta(HDC, const RECT&, const char*, bool, bool) {}
static std::string suggerimento;
void tema_suggerimento_oggetto(HDC, const RECT&, int, int, const std::string& s) { suggerimento = s; }
void tema_barra_azioni(HDC, const RECT&) {}
void tema_campo(HDC, const RECT&, bool) {}
void tema_finestra(HDC, const RECT&) {}
void tema_freccia_orizzontale(HDC, const RECT& r, bool destra, bool attiva) {
	if (attiva)
		schermo[destra ? "Increase" : "Decrease"] = r;
}
void tema_icona(HDC, const RECT&, const PntIcona*) {}
void tema_ombra_oggetto(HDC, const RECT&) {}
void tema_moneta(HDC, const RECT&) {}
void tema_nome_inventario(HDC, const RECT& r, const std::string& nome, COLORREF, int) { schermo[nome] = r; }
void tema_quantita_icona(HDC, const RECT&, const std::string&) {}
void tema_imbuto(HDC, PntRiquadro, int) {}
RECT tema_controllo_fornace(HDC, PntRiquadro pannello, int x, int y, int w, int h, int) {
	return pannello(x, y - h / 2, w, h);
}
void tema_titolo_controllo_fornace(HDC, RECT, const char*) {}
void tema_riga_aiuto_fornace(HDC dc, const RECT& r, const RECT&, const char* livelli, const char* tasso, bool incluso) {
	tema_testo(dc, r, livelli, PntColore::Testo, 13, incluso, DT_LEFT);
	tema_testo(dc, r, tasso, PntColore::Testo, 13, incluso, DT_RIGHT);
}
void tema_aiuto_fornace(HDC, const RECT&) {}
RECT tema_spunta_fornace(HDC, RECT r, bool) { return r; }
bool tema_riposo_fornace(HDC, PntRiquadro, int, PntStato) { return false; }
void tema_targhetta_fornace(HDC, const RECT&, bool) {}
void tema_pulsante_fornace(HDC, const RECT&, PntStato) {}
void tema_avviso_fornace(HDC, const RECT&) {}
void tema_ripeti_fornace(HDC, const RECT&, bool) {}
void tema_ritorno_fornace(HDC, const RECT& r, const char* s, bool, PntStato) { schermo[s] = r; }
void tema_colpo_fornace(HDC, PntRiquadro, int) {}
void tema_esito_fornace(HDC, PntRiquadro, int, bool, bool) {}
void tema_intestazione(HDC, const RECT&) {}
void tema_ombra(HDC, const RECT&) {}
void tema_riga(HDC, const RECT& r, int, bool selezionata) {
	if (selezionata)
		schermo["Riga selezionata"] = r;
}
void tema_scheda_equip(HDC, const RECT& r, PntSchedaEquip, bool attiva, uint32_t, const char* sigla, bool) {
	schermo[sigla] = r;
	if (attiva)
		schermo[std::string("active ") + sigla] = r;
}
void tema_scorrimento(HDC, const RECT&, const RECT&) {}
void tema_separatore(HDC, int, int, int) {}

void disegna() {
	schermo.clear();
	formato.clear();
	colore.clear();
	raffina_disegna(nullptr);
}
void clic(const char* testo) {
	disegna();
	if (!schermo.count(testo)) {
		fprintf(stderr, "Controllo assente: %s\n", testo);
		exit(2);
	}
	auto r = schermo.at(testo);
	int x = r.left + 2, y = (r.top + r.bottom) / 2;
	assert(raffina_mouse(WM_LBUTTONDOWN, x, y, 0));
	raffina_mouse(WM_LBUTTONUP, x, y, 0);
}
static_assert(sizeof(rete::Voce) == 29);
static_assert(rete::SCELTA_BASE == 9 && sizeof(rete::Richiesta) == 11);
static_assert(rete::dimensione_conferma(false) == 8 && rete::dimensione_conferma(true) == 9);
static_assert(!rete::supporta_aggiornamento_lista(13) && rete::supporta_aggiornamento_lista(14));
static_assert(rete::dimensione_riepilogo(7) == 820);
static_assert(rete::dimensione_riepilogo(9) == 900);
static_assert(rete::dimensione_riepilogo(12) == 942);
static_assert(rete::dimensione_riepilogo(14) == 946);
static_assert(rete::dimensione_riepilogo(15) == 947);
static_assert(rete::dimensione_esito(7) == 294);
static_assert(rete::dimensione_esito(10) == 298);
static_assert(rete::dimensione_esito(13) == 302);
void prova(bool carte_diverse, int versione) {
	rete::Lista lista{1, 0, 2};
	lista.voci[0] = {1201, 1, 1, 7, 1, 10, rete::Arma, 0, {4001}};
	lista.voci[1] = {1201, 2, 1, 7, 0, 10, rete::Arma};
	if (!carte_diverse) {
		lista.totale = 1;
		lista.voci[0].numero = 2;
	}
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, offsetof(rete::Lista, voci) + lista.totale * sizeof(rete::Voce));
	assert(scelta.riga == 0 && scelta.livello == 8);
	rete::Riepilogo p{1, 1, 2, 1, 1, 50, 1, 1};
	p.da[0] = {1, 7, "60%"};
	p.costo[0] = {1010, 1};
	p.con_carte = 1;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	clic("All (2)");
	assert(scelta.tutte);
	p.totale = p.da[0].numero = p.costo[0].numero = 2;
	p.zeny = 100;
	p.speciali = carte_diverse ? 1 : 2;
	p.carte_diverse = carte_diverse;
	rete::PreventivoLetto letto;
	assert(!rete::leggi_preventivo((const char*)&p, 945, scelta, letto));
	assert(rete::leggi_preventivo((const char*)&p, 946, scelta, letto));
	assert(letto.supporta_consenso && !letto.stato_esteso && !letto.conto.carte_diverse);
	assert(rete::leggi_preventivo((const char*)&p, 947, scelta, letto));
	assert(letto.stato_esteso && letto.conto.carte_diverse == p.carte_diverse);
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, carte_diverse ? rete::dimensione_riepilogo(versione) : sizeof(p));
	disegna();
	if (carte_diverse) {
		inviato = 0;
		clic(schermo.count("Refine 2 ea.") ? "Refine 2 ea." : "Refine");
		disegna();
		if (inviato || schermo.count("Confirm")) {
			fprintf(stderr, "Lotto con carte diverse confermabile\n");
			exit(5);
		}
		raffina_chiudi();
		return;
	}
	assert(schermo.count("+7 Knife (Poring Card)"));
	clic("Refine 2 ea.");
	clic("I accept item and card loss on failure.");
	disegna();
	const RECT prima = schermo.at("Riga selezionata");
	clic("Confirm");
	assert(inviato == rete::CZ_CONFERMA);
	disegna();
	if (!EqualRect(&prima, &schermo.at("Riga selezionata"))) {
		fprintf(stderr, "La riga cambia posizione o altezza durante il colpo\n");
		exit(2);
	}
	rete::Esito e{1, "Mixed results", 1};
	e.rotte[7] = e.raggiunte[7] = 1;
	e.usati[0] = 2;
	e.zeny_spesi = 80;
	e.carte_uniformi = 1;
	e.carte[0] = 4001;
	raffina_pacchetto(rete::ZC_ESITO, (const char*)&e, rete::dimensione_esito(versione));
	Sleep(1500);
	disegna();
	for (const auto& voce : schermo)
		if (voce.first.find("Knife") != std::string::npos)
			printf("%s\n", voce.first.c_str());
	// Anche con due copie uguali all'apertura una puo' essere sostituita prima del preventivo.
	assert(schermo.count("80 spent   20 kept") == (versione >= 11));
	if (!schermo.count(versione >= 14 ? "+8 Knife (Poring Card)" : "+8 Knife [3]")) {
		fprintf(stderr, "Carte dedotte dalla lista iniziale\n");
		exit(1);
	}
	raffina_chiudi();
}

void prova_lotto_precedente(bool misto) {
	// I vecchi server offrivano anche il +4 quando si chiedeva di portare il +7 a +8.
	rete::Lista lista{1, 0, 2};
	lista.voci[0] = {1201, 1, 1, 7, 0, 10, rete::Arma};
	lista.voci[1] = {1201, 2, 1, 4, 0, 10, rete::Arma};
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, offsetof(rete::Lista, voci) + 2 * sizeof(rete::Voce));
	rete::Riepilogo p{1, 1, 2, 1, 0, 50, 1, 1};
	p.da[0] = {1, 7, "60%"};
	p.costo[0] = {1010, 1};
	auto preventivo = [](const rete::Riepilogo& r) {
		raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&r, rete::dimensione_riepilogo(7));
	};
	preventivo(p);
	clic("All (2)");
	auto lotto = p;
	lotto.codice = lotto.totale = 2;
	lotto.gruppi = misto ? 2 : 1;
	lotto.da[0] = {static_cast<uint16_t>(misto ? 1 : 2), 4, "60%"};
	lotto.da[1] = p.da[0];
	lotto.costo[0].numero = 5;
	lotto.zeny = 250;
	preventivo(lotto);
	inviato = 0;
	disegna();
	clic(schermo.count("Refine 2 ea.") ? "Refine 2 ea." : "Refine");
	disegna();
	if (inviato || schermo.count("Confirm")) {
		fprintf(stderr, "Il lotto con livelli di partenza diversi si puo' confermare.\n");
		exit(6);
	}
	clic("All (2)");
	assert(inviato == rete::CZ_SCELTA && !scelta.tutte && scelta.livello == 8);
	preventivo(p);
	clic("Refine");
	clic("Confirm");
	assert(inviato == rete::CZ_CONFERMA);
	raffina_chiudi();
}

void prova_preventivo_in_attesa() {
	rete::Lista lista{1, 0, 1};
	lista.voci[0] = {1201, 1, 2, 6, 0, 10, rete::Arma};
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, offsetof(rete::Lista, voci) + sizeof(rete::Voce));
	rete::Riepilogo p{1, 1, 2, 1, 0, 50, 1, 1};
	p.da[0] = {1, 6, "100%"};
	p.costo[0] = {1010, 1};
	p.garantito = 1;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	disegna();
	assert(schermo.count("100%") && schermo.count("Cost: 50 Zeny") && colore.at("+7") == tema_colore(PntColore::Garantito));
	clic("Increase");
	disegna();
	if (schermo.count("100%") || schermo.count("Cost: 50 Zeny") || colore.at("+8") != tema_colore(PntColore::NomeFornace)) {
		fprintf(stderr, "Preventivo precedente visibile: tasso=%u costo=%u garantito=%d\n",
		        unsigned(schermo.count("100%")), unsigned(schermo.count("Cost: 50 Zeny")),
		        colore.at("+8") == tema_colore(PntColore::Garantito));
		exit(7);
	}
	p.da[0] = {1, 6, "60%"};
	p.costo[0].numero = 2;
	p.zeny = 100;
	p.garantito = 0;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	disegna();
	assert(schermo.count("60%") && schermo.count("Cost: 100 Zeny") && colore.at("+8") == tema_colore(PntColore::Rosso));
	clic("All (2)");
	disegna();
	assert(!schermo.count("60%") && !schermo.count("Cost: 100 Zeny") && schermo.count("Cost: -- Zeny"));
	// Il giocatore e' gia' tornato a +7 quando arriva il costo delle due copie a +8.
	clic("Decrease");
	p.totale = p.da[0].numero = 2;
	p.zeny = 200;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	disegna();
	assert(scelta.tutte && scelta.livello == 7 && !schermo.count("60%") && schermo.count("Cost: -- Zeny"));
	p.da[0] = {2, 6, "100%"};
	p.zeny = 100;
	p.garantito = 1;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	disegna();
	assert(schermo.count("100%") && schermo.count("Cost: 100 Zeny") && schermo.count("Refine 2 ea."));
	raffina_chiudi();
}

void prepara_singola(int versione, bool anteprima = false, bool con_carta = false) {
	const uint32_t sessione = anteprima ? 2 : 1;
	const uint8_t livello = static_cast<uint8_t>((con_carta ? 6 : 3) + anteprima);
	rete::Lista lista{sessione, 0, 1};
	lista.voci[0] = {1201, 1, 1, livello, 0, 10, rete::Arma};
	if (con_carta) {
		lista.voci[0].speciale = rete::Speciale;
		lista.voci[0].carte[0] = 4001;
	}
	raffina_pacchetto(anteprima ? rete::ZC_RITORNO : rete::tipo_lista(versione, true), (const char*)&lista, offsetof(rete::Lista, voci) + sizeof(rete::Voce));
	// Una risposta tardiva alla lista non deve annullare il preventivo successivo.
	if (anteprima && versione == 15)
		raffina_pacchetto(rete::ZC_RITORNO, (const char*)&sessione, sizeof(sessione));
	rete::Riepilogo p{sessione, 1, 1, 1, 0, 50, 1, 1};
	p.codice = anteprima ? 42 : 21;
	p.speciali = p.con_carte = con_carta;
	p.garantito = livello < 7;
	p.da[0] = p.garantito ? rete::Gruppo{1, livello, "100%"} : rete::Gruppo{1, livello, "60%"};
	p.tassi[livello] = p.garantito ? 10000 : 6000;
	p.disponibili[0] = 2;
	p.costo[0] = {1010, 1};
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
}

void prova_fuoco_conferma() {
	raffina_benvenuto(16, 1);
	prepara_singola(16);
	clic("Increase");
	rete::Riepilogo p{1, 22, 1, 1, 0, 100, 1, 1};
	p.da[0] = {1, 3, "60%"};
	p.costo[0] = {1010, 2};
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	clic("Refine");
	inviato = 0;
	for (UINT msg : {WM_MOUSEWHEEL, WM_LBUTTONUP, WM_RBUTTONUP})
		raffina_clic_fuori(msg);
	assert(raffina_tasto(WM_KEYDOWN, VK_ESCAPE, 0));
	disegna();
	assert(raffina_aperta() && !schermo.count("Confirm") && schermo.count("Classic") && !inviato);
	clic("Refine");
	raffina_clic_fuori(WM_LBUTTONDOWN);
	assert(!raffina_tasto(WM_KEYDOWN, VK_ESCAPE, 0));
	disegna();
	assert(schermo.count("Confirm") && !schermo.count("Classic") && !inviato);
	raffina_chiudi();
}

void prova_riga_stabile(int versione) {
	raffina_benvenuto(versione, 1);
	prepara_singola(versione);
	disegna();
	const RECT prima = schermo.at("Riga selezionata");
	clic("Increase");
	Sleep(180); // L'avviso sul preventivo compare dopo 150 ms.
	disegna();
	assert(schermo.count("Updating quote..."));
	const RECT attesa = schermo.at("Riga selezionata");
	assert(schermo.at("Updating quote...").top >= schermo.at("Cancel").top - 5);
	rete::Riepilogo p{1, 0, 1, 1, 0, 100, 1, 1};
	p.da[0] = {1, 3, "60%"};
	p.costo[0] = {1010, 2};
	strcpy_s(p.errore, "Not enough zeny.");
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	disegna();
	assert(schermo.count(p.errore));
	const RECT errore = schermo.at("Riga selezionata");
	const RECT rischio = schermo.at("Equipment and slotted cards will disappear when refine fails.");
	assert(schermo.at(p.errore).top >= schermo.at("Cancel").top - 5 && schermo.at(p.errore).bottom <= rischio.top);
	const auto primo_pulsante = schermo.at(versione >= 16 ? "Classic" : "Cancel");
	assert(rischio.right <= primo_pulsante.left && schermo.at(p.errore).right <= primo_pulsante.left);
	if (!EqualRect(&prima, &attesa) || !EqualRect(&prima, &errore)) {
		fprintf(stderr, "La riga si sposta: fondo %ld, in attesa %ld, con errore %ld\n", prima.bottom, attesa.bottom, errore.bottom);
		exit(7);
	}
	raffina_chiudi();
}

void prova_materiali_distinti() {
	prepara_singola(15);
	clic("Increase");
	rete::Riepilogo p{1, 0, 1, 1, 0, 100, 1, 2};
	p.da[0] = {1, 3, "60%"};
	p.costo[0] = {1010, 1};
	p.costo[1] = {1011, 2};
	p.disponibili[0] = p.disponibili[1] = 1;
	p.manca_materiale = 1;
	strcpy_s(p.errore, "Not enough materials");
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(15));
	disegna();
	if (!schermo.count("x1") || colore.at("x1") != tema_colore(PntColore::Testo) ||
	    !schermo.count("x2") || colore.at("x2") != tema_colore(PntColore::Rosso)) {
		fprintf(stderr, "Materiali distinti: la carenza non e' evidenziata.\n");
		exit(8);
	}
	raffina_chiudi();
}

void prova_garanzia_precedente(int versione) {
	prepara_singola(versione);
	inviato = 0;
	clic("Refine");
	if (inviato != rete::CZ_CONFERMA) {
		fprintf(stderr, "v%d: chiesta conferma per il 100%% garantito.\n", versione);
		exit(7);
	}
	raffina_chiudi();
	rete::Riepilogo p{1, 1, 1, 1, 1, 50, 1, 1};
	p.da[0] = {1, 3, "99.99%"};
	rete::PreventivoLetto letto;
	auto garantito = [&](int v) {
		assert(rete::leggi_preventivo((const char*)&p, rete::dimensione_riepilogo(v), {1, 0, 4}, letto));
		return letto.conto.garantito;
	};
	assert(!garantito(versione));
	strcpy_s(p.da[0].probabilita, "100%");
	assert(garantito(versione) && letto.conto.con_carte);
	assert(!garantito(12)); // Dalla v12 contano i tassi, non la scritta.
	p.tassi[3] = 10000;
	assert(garantito(12));
	p.gruppi = 2;
	assert(!garantito(versione));
}

void prova_scadenza(bool precedente) {
	prepara_singola(precedente ? 14 : 15);
	clic("Refine");
	unsigned char dati[320] = {1};
	strcpy_s(reinterpret_cast<char*>(dati + 4), 128, precedente ? rete::SCADUTO : "Session ended");
	dati[319] = 1;
	raffina_pacchetto(rete::ZC_ESITO, (const char*)dati, precedente ? 319 : 320);
	if (raffina_aperta())
		exit(4);
}

void prova_preventivo_cambiato(bool dopo_conferma) {
	prepara_singola(15);
	rete::Esito e{1, "Inventory or rates changed. Talk to the refiner again."};
	if (dopo_conferma) {
		clic("Refine");
		raffina_pacchetto(rete::ZC_ESITO, (const char*)&e, sizeof(e));
	} else {
		clic("Increase");
		rete::Riepilogo p{1};
		strcpy_s(p.errore, e.testo);
		raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	}
	disegna();
	RECT finestra{};
	if (!raffina_rect(finestra) || !schermo.count(e.testo) ||
	    schermo.at(e.testo).right > (finestra.left + finestra.right) / 2 ||
	    !(formato[e.testo] & DT_WORDBREAK) || !schermo.count("+3 Knife [3]")) {
		fprintf(stderr, "Il messaggio deve andare a capo nella lista, con l'oggetto ancora nella fornace.\n");
		exit(5);
	}
	clic("Close");
	assert(!raffina_aperta());
}

void prova_ritorno(int versione, bool ripeti) {
	raffina_benvenuto(versione, 1);
	prepara_singola(versione);
	clic("Refine");
	rete::Esito e{1, "Success", 1};
	e.ritorno = 2;
	raffina_pacchetto(rete::ZC_ESITO, (const char*)&e, rete::dimensione_esito(versione));
	prepara_singola(versione, true);
	Sleep(1500);
	inviato = 0;
	clic(ripeti ? "Refine" : "Back");
	if (ripeti) {
		assert(inviato == rete::CZ_CONFERMA && confermata.sessione == 2 && confermata.codice == 42);
		assert(lunghezza_conferma == (versione >= 13 ? 9 : 8));
	} else if (inviato != (versione >= 14 ? rete::CZ_RITORNO : rete::CZ_SCELTA)) {
		fprintf(stderr, "Back v%d: richiesta %d errata dopo anteprima\n", versione, inviato);
		exit(1);
	} else if (versione >= 16) {
		prepara_singola(versione, true);
		disegna();
		assert(schermo.count("Classic"));
		sessione_classica = 0;
		clic("Classic");
		assert(!raffina_aperta() && sessione_classica == e.ritorno);
	}
	raffina_chiudi();
}

void prova_consenso_ripetizione() {
	raffina_benvenuto(15, 1);
	prepara_singola(15, false, true);
	clic("Refine");
	assert(inviato == rete::CZ_CONFERMA && confermata.codice == 21 && !confermata.consenso_carte);
	rete::Esito e{1, "Success", 1};
	e.ritorno = 2;
	e.carte_uniformi = 1;
	e.carte[0] = 4001;
	raffina_pacchetto(rete::ZC_ESITO, (const char*)&e, sizeof(e));
	prepara_singola(15, true, true);
	Sleep(1500);
	inviato = 0;

	const char* consenso = "I accept item and card loss on failure.";
	clic("Refine");
	clic("Confirm");
	assert(!inviato);
	clic(consenso);
	clic("Back");
	clic("Refine");
	clic("Confirm");
	assert(!inviato); // Tornando all'esito si perde il consenso precedente.
	clic(consenso);
	clic("Confirm");
	assert(inviato == rete::CZ_CONFERMA && confermata.sessione == 2 &&
	       confermata.codice == 42 && confermata.consenso_carte == 1);
	raffina_chiudi();
}

void prova_consumi() {
	using namespace projectnt::raffina;
	Passi passi{};
	passi[3] = {10000, 985, 1000};
	passi[4] = {6000, 985, 2000};
	passi[5] = {5000, 985, 3000};
	Consumo consumo;
	rete::Esito esito{};
	// Il primo fallisce a +5, il secondo arriva a +6, il terzo fallisce a +6.
	assert(!risolvi(passi, 3, 6, 0.60, consumo, esito));
	assert(consumo.materiali.at(985) == 2 && consumo.zeny == 3000);
	assert(risolvi(passi, 3, 6, 0.29, consumo, esito));
	assert(!risolvi(passi, 3, 6, 0.30, consumo, esito));
	assert(consumo.materiali.at(985) == 8 && consumo.zeny == 15000);
	assert(esito.riuscite == 1 && esito.raggiunte[3] == 0);
	assert(esito.raggiunte[4] == 2 && esito.rotte[4] == 1);
	assert(esito.raggiunte[5] == 1 && esito.rotte[5] == 1);
}

void prova_copie_distinguibili() {
	raffina_benvenuto(15, 1);
	rete::Lista lista{1, 0, 4};
	lista.voci[0] = {1201, 2, 1, 5, rete::Speciale, 10, rete::Arma, 0, {4001}};
	lista.voci[1] = {1201, 6, 1, 5, rete::Speciale | rete::Preferito, 10, rete::Arma, 0, {4001}};
	lista.voci[2] = {1201, 9, 1, 5, rete::ConOpzioni, 10, rete::Arma};
	lista.voci[3] = {1201, 14, 1, 5, rete::ConOpzioni, 10, rete::Arma};
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, offsetof(rete::Lista, voci) + lista.totale * sizeof(rete::Voce));
	// La prima lettura della tabella del client puo' arrivare dopo il primo disegno.
	oggetti_caricati = false;
	disegna();
	oggetti_caricati = true;
	const auto r = schermo.at("Riga selezionata");
	const int x = r.left + 10;
	rete::Riepilogo p{1, 1, 4, 1, 1, 50, 1, 1};
	p.da[0] = {1, 5, "100%"};
	p.garantito = 1;
	p.costo[0] = {1010, 1};
	for (int i = 0; i < 4; ++i) {
		raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
		const int y = (r.top + r.bottom) / 2 + i * (r.bottom - r.top);
		raffina_mouse(WM_MOUSEMOVE, x, y, 0);
		suggerimento.clear();
		disegna();
		const auto contiene = [](const char* s) { return suggerimento.find(s) != std::string::npos; };
		if (!contiene("Knife") || contiene("Poring Card") != (i < 2) || contiene("Favorite") != (i == 1) ||
		    contiene("Slot ") != (i >= 2) || (i >= 2 && !contiene(i == 2 ? "Slot 9" : "Slot 14"))) {
			fprintf(stderr, "Copia %d non distinguibile: %s\n", i, suggerimento.c_str());
			exit(2);
		}
		raffina_mouse(WM_LBUTTONDOWN, x, y, 0);
		raffina_mouse(WM_LBUTTONUP, x, y, 0);
		assert(scelta.riga == i && !scelta.tutte);
	}
	raffina_chiudi();
}

void prova_rilascio_con_filtro(int versione) {
	raffina_benvenuto(versione, 1);
	rete::Lista lista{1, 0, 2};
	lista.voci[0] = {1201, 1, 2, 7, 0, 10, rete::Arma};
	lista.voci[1] = {2102, 2, 2, 4, 0, 10, rete::Armatura, rete::Scudo};
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, offsetof(rete::Lista, voci) + 2 * sizeof(rete::Voce));
	rete::Posizioni pos{1, {{3, 1}, {4, 0}}};
	raffina_pacchetto(rete::ZC_COPIE, (const char*)&pos, offsetof(rete::Posizioni, copie) + 2 * sizeof(pos.copie[0]));
	rete::Riepilogo p{1, 1, 2, 1, 0, 50, 1, 1};
	p.da[0] = {1, 7, "60%"};
	p.costo[0] = {1010, 1};
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
	clic("W");
	clic("All (2)");
	assert(scelta.tutte && scelta.riga == 0);
	p.totale = p.da[0].numero = p.costo[0].numero = 2;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));

	RECT finestra{};
	assert(raffina_rect(finestra));
	// CGameMode 2022. Solo un rilascio di inventario valido consuma la
	// protezione. Negli altri casi resta disponibile per CZ_ITEM_THROW2.
	struct { char dati[0x300]; int tipo, indice; } gioco{};
	auto rilascia = [&](int x) {
		inviato = 0;
		raffina_proteggi_rilascio(x, finestra.top + 100);
		gioco.tipo = 0;
		gioco.indice = 4;
		assert(!raffina_rilascio_nativo(nullptr));
		assert(!raffina_rilascio_nativo(&gioco));
		gioco.tipo = 1;
		gioco.indice = 1;
		assert(!raffina_rilascio_nativo(&gioco));
		gioco.indice = 4; // Secondo scudo, posizione 3.
		assert(raffina_rilascio_nativo(&gioco));
		assert(!raffina_rilascio_nativo(&gioco));
		disegna();
	};
	rilascia(finestra.left + 20);
	assert(!inviato && schermo.count("active W"));
	rilascia(finestra.right - 100);
	if (versione >= 14) {
		assert(inviato == rete::CZ_RITORNO);
		raffina_pacchetto(rete::ZC_RITORNO, (const char*)&lista, offsetof(rete::Lista, voci) + 2 * sizeof(rete::Voce));
		raffina_pacchetto(rete::ZC_COPIE, (const char*)&pos, offsetof(rete::Posizioni, copie) + 2 * sizeof(pos.copie[0]));
		disegna();
	}
	assert(inviato == rete::CZ_SCELTA && schermo.count("active Sh"));
	assert(!scelta.tutte && scelta.riga == 1 && scelta.posizione == 3 && scelta.livello == 5);
	raffina_chiudi();
	raffina_proteggi_rilascio(-1, -1);
	if (raffina_rilascio_nativo(&gioco) || !raffina_rilascio_pendente()) {
		fprintf(stderr, "Finestra chiusa, rilascio consumato prima del pacchetto\n");
		exit(1);
	}
	raffina_azzera_rilascio();
}

void prova_scarto() {
	POINT punto{};
	raffina_proteggi_rilascio(30, 40);
	raffina_chiudi();
	assert(raffina_rilascio_pendente());
	assert(pnt_annulla_scarto(punto));
	assert(punto.x < 0 && punto.y < 0);
	assert(!pnt_annulla_scarto(punto));
	raffina_proteggi_rilascio(50, 60);
	raffina_azzera_rilascio();
	assert(!pnt_annulla_scarto(punto));
}

void prova_rilascio_lista_vuota(int versione) {
	raffina_benvenuto(versione, 1);
	avviso.clear();
	rete::Lista lista{19, 0, 0};
	const int base = offsetof(rete::Lista, voci);
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, base);
	disegna();
	assert(schermo.count("No eligible equipment."));
	assert(schermo.count("Unequip the item and remove") && schermo.count("it from Equipment Switch."));
	assert(schermo.count("Rentals cannot be refined."));
	RECT r{};
	assert(raffina_rect(r));
	inviato = 0;
	raffina_rilascia(r.right - 100, r.top + 100, 7);
	if (versione < 14) {
		if (inviato || avviso.empty()) {
			fprintf(stderr, "v%d: RITORNO non supportato su lista vuota.\n", versione);
			exit(6);
		}
		raffina_chiudi();
		return;
	}
	assert(inviato == rete::CZ_RITORNO);
	lista.totale = 1;
	lista.voci[0] = {2102, 6, 1, 4, 0, 10, rete::Armatura, rete::Scudo};
	raffina_pacchetto(rete::ZC_RITORNO, (const char*)&lista, base + sizeof(rete::Voce));
	assert(inviato == rete::CZ_SCELTA && scelta.sessione == 19 && !scelta.riga && !scelta.posizione && scelta.livello == 5);
	rete::Riepilogo p{19, 1, 1, 1, 0, 2000, 1, 1};
	p.da[0] = {1, 4, "60%"};
	p.costo[0] = {985, 1};
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
	raffina_chiudi();
}

void prova_rilascio_dopo_apertura(int versione, bool prima_del_preventivo, bool scambio = false) {
	raffina_benvenuto(versione, 1);
	rete::Lista lista{17, 0, 1};
	lista.voci[0] = {1201, 1, 1, 7, 0, 10, rete::Arma};
	if (scambio)
		lista.voci[0].posizione = 3; // Lo scudo prende il posto occupato prima dal coltello.
	const int base = offsetof(rete::Lista, voci);
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, base + sizeof(rete::Voce));
	rete::Riepilogo p{17, 1, 1, 1, 0, 50, 1, 1};
	p.da[0] = {1, 7, "60%"};
	p.costo[0] = {1010, 1};
	if (!prima_del_preventivo)
		raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
	clic("W");
	RECT r{};
	assert(raffina_rect(r));
	inviato = 0;
	avviso.clear();
	raffina_rilascia(r.right - 100, r.top + 100, 4); // Scudo appena tolto, posizione 3.
	if (prima_del_preventivo)
		raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
	if (versione < 14) {
		assert(!inviato && !avviso.empty());
		clic("Increase");
		assert(inviato == rete::CZ_SCELTA && scelta.riga == 0 && scelta.livello == 9);
		raffina_chiudi();
		return;
	}
	if (inviato != rete::CZ_RITORNO) {
		fprintf(stderr, "Inventario non aggiornato al rilascio di una nuova copia\n");
		exit(1);
	}
	lista.totale = 2;
	lista.voci[0].posizione = 1;
	lista.voci[1] = {2102, 2, 2, 4, 0, 10, rete::Armatura, rete::Scudo};
	raffina_pacchetto(rete::ZC_RITORNO, (const char*)&lista, base + 2 * sizeof(rete::Voce));
	assert(inviato == rete::CZ_RITORNO); // Nessuna scelta arbitraria in attesa delle posizioni.
	disegna(); // La vecchia riga dell'arma è ancora a schermo durante l'attesa.
	const RECT riga_vecchia = schermo.at("Riga selezionata");
	rete::Posizioni pos{17, {{3, 1}}};
	raffina_pacchetto(rete::ZC_COPIE, (const char*)&pos, offsetof(rete::Posizioni, copie) + sizeof(pos.copie[0]));
	// Clic sulla vecchia riga prima del ridisegno: non deve spostare la scelta.
	const int x = riga_vecchia.left + 2, y = (riga_vecchia.top + riga_vecchia.bottom) / 2;
	raffina_mouse(WM_LBUTTONDOWN, x, y, 0);
	raffina_mouse(WM_LBUTTONUP, x, y, 0);
	disegna();
	assert(inviato == rete::CZ_SCELTA && scelta.sessione == 17 && scelta.riga == 1 && scelta.posizione == 3);
	assert(!scelta.tutte && scelta.livello == 5 && schermo.count("active Sh"));
	p.da[0].da = 4;
	p.compatibili = 2;
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
	clic("Increase");
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, rete::dimensione_riepilogo(versione));
	if (scelta.riga != 1 || scelta.posizione != 3 || scelta.livello != 6) {
		fprintf(stderr, "Dopo il clic sulla vecchia riga: posizione %u, livello %u (attesi 3 e 6)\n",
		        unsigned(scelta.posizione), unsigned(scelta.livello));
		exit(1);
	}
	raffina_rilascia(r.right - 100, r.top + 100, 8); // Oggetto non raffinabile.
	assert(inviato == rete::CZ_RITORNO);
	raffina_pacchetto(rete::ZC_RITORNO, (const char*)&lista, base + 2 * sizeof(rete::Voce));
	raffina_pacchetto(rete::ZC_COPIE, (const char*)&pos, offsetof(rete::Posizioni, copie) + sizeof(pos.copie[0]));
	if (inviato != rete::CZ_SCELTA || scelta.posizione != 3 || scelta.livello != 6) {
		fprintf(stderr, "Il rilascio non valido ha cambiato la scelta\n");
		exit(1);
	}
	raffina_chiudi();
}

void prova_tutte_per_carte(bool con_carte) {
	raffina_benvenuto(15, 1);
	rete::Lista lista{1, 0, 2};
	lista.voci[0] = {1201, 1, 2, 7, 0, 10, rete::Arma};
	lista.voci[1] = {1201, 3, 1, 7, rete::Speciale, 10, rete::Arma, 0, {4001}};
	if (con_carte) {
		lista.voci[0] = {1201, 1, 2, 7, rete::Speciale, 10, rete::Arma, 0, {4001}};
		lista.voci[1] = {1201, 3, 1, 7, 0, 10, rete::Arma};
		lista.voci[2] = {1201, 4, 1, 7, rete::Speciale, 10, rete::Arma, 0, {0, 4001}};
		lista.voci[3] = {1201, 5, 1, 7, rete::Speciale, 10, rete::Arma, 0, {4002}};
		lista.totale = 4;
	}
	raffina_pacchetto(rete::ZC_LISTA, (const char*)&lista, offsetof(rete::Lista, voci) + lista.totale * sizeof(rete::Voce));
	disegna();
	assert(schermo.count("All (2)"));
	rete::Riepilogo p{1, 1, 2, 1, 0, 50, 1, 1};
	p.con_carte = con_carte;
	p.da[0] = {1, 7, "60%"};
	p.costo[0] = {1010, 1};
	raffina_pacchetto(rete::ZC_PREVENTIVO, (const char*)&p, sizeof(p));
	clic("All (2)");
	assert(scelta.tutte && scelta.riga == 0);
	raffina_chiudi();
}

void prova_classico(int versione, bool vuoto, bool abilitato = true) {
	rete::Lista lista{1234, 0, 1};
	lista.voci[0] = {1201, 1, 1, 7, 0, 10, rete::Arma};
	if (vuoto)
		lista.totale = 0;
	const auto tipo = rete::tipo_lista(versione, abilitato);
	assert(tipo == (versione >= 16 && abilitato ? rete::ZC_LISTA_CLASSICO : rete::ZC_LISTA));
	raffina_pacchetto(tipo, (const char*)&lista, offsetof(rete::Lista, voci) + lista.totale * sizeof(rete::Voce));
	assert(raffina_aperta());
	disegna();
	if (versione < 16 || !abilitato) {
		if (schermo.count("Classic")) {
			fprintf(stderr, "Classic visibile anche se non disponibile\n");
			exit(9);
		}
		raffina_chiudi();
		return;
	}
	sessione_classica = 0;
	clic("Classic");
	assert(!raffina_aperta() && inviato == rete::CZ_CLASSICO && sessione_classica == lista.sessione);
}

int main() {
	// Un reload di feature.refineui tra due aperture non richiede un nuovo login.
	raffina_benvenuto(16, 1);
	prova_classico(16, false);
	prova_classico(16, false, false);
	prova_classico(16, true);
	raffina_benvenuto(15, 1);
	prova_classico(15, false);
	prova_tutte_per_carte(false);
	prova_tutte_per_carte(true);
	prova_copie_distinguibili();
	for (int versione : {7, 13, 14, 15})
		prova_rilascio_lista_vuota(versione);
	for (int versione : {13, 14, 15})
		for (bool prima : {false, true}) {
			prova_rilascio_dopo_apertura(versione, prima);
			if (versione >= 14)
				prova_rilascio_dopo_apertura(versione, prima, true);
		}
	prova_preventivo_in_attesa();
	prova_fuoco_conferma();
	prova_riga_stabile(15);
	prova_riga_stabile(16);
	prova_materiali_distinti();
	prova_lotto_precedente(true);
	prova_lotto_precedente(false);
	prova_scarto();
	for (int versione : {13, 14, 15})
		prova_rilascio_con_filtro(versione);
	for (int versione : {7, 8, 9, 10, 11})
		prova_garanzia_precedente(versione);
	prova_scadenza(true);
	prova_scadenza(false);
	prova_preventivo_cambiato(true);
	prova_preventivo_cambiato(false);
	prova_consumi();
	prova_ritorno(13, false);
	prova_ritorno(14, false);
	prova_ritorno(16, false);
	prova_ritorno(12, true);
	prova_ritorno(15, true);
	prova_consenso_ripetizione();
	using namespace projectnt::raffina;
	assert(riepilogo(1, 1, 0, 4) == "Total 1    Succeeded 1\nDestroyed 0    From +0 to +4");
	assert(riepilogo(5, 2, 4, 6) == "Total 5    Succeeded 2\nDestroyed 3    From +4 to +6");
	assert(ricevuta_zeny(15000, 10000) == "Zeny: 10,000 spent, 5,000 kept");
	assert(ricevuta_zeny(350, 350) == "Zeny: 350 spent, 0 kept");
	prova(true, 14);
	prova(true, 15);
	prova(false, 10);
	prova(false, 13);
	prova(false, 14);
}
