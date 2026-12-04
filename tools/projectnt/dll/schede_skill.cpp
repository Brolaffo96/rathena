// Project NT: schede della finestra delle skill al cambio di classe (richiesta del 30/11/2026).
//
// Il problema: quando il personaggio cambia classe (Job Change, @job, ecc.) le skill nella finestra si aggiornano,
// ma le schede in alto (una per classe della linea) restano quelle di prima, finche' non si chiude e riapre la
// finestra. Il client crea le schede solo quando crea la finestra; chiudendola la distrugge (UIWindowMgr la
// cancella) e riaprendola la ricrea con la classe nuova.
//
// La soluzione: si aggancia la funzione del client che cambia la classe della sessione (CSession, 0x899b50: e' quella
// che chiama anche il pacchetto 0x1d7 tipo 0). Se la classe e' davvero cambiata e la finestra delle skill esiste,
// la si chiude e, se era aperta, la si riapre subito: le schede sono quelle della classe nuova.
//
// Indirizzi (eseguibile 2022-04-06, trovati il 04/12/2026, appunti in tools/projectnt/client/note_dll.md):
// - 0x899b50  CSession::SetJob(classe), thiscall, ret 4; classe attuale in [sessione + 0x15cc]
// - 0xee87c8  il gestore delle finestre (UIWindowMgr, vtable 0xd27a48)
// - 0x6349a0  UIWindowMgr::MakeWindow(id), thiscall, ret 4: crea (o mostra) la finestra
// - 0x62b6c0  UIWindowMgr::DeleteWindow(id), thiscall, ret 4: la distrugge
// - finestra delle skill del client 2022: UINewSkillListWnd (vtable 0xd7a268), id 0x25 in [gestore + 0x2ac]
//   (provato il 04/12/2026: 0x72 e 0x7e, UISkillListWnd, sono vuote);
// - finestre vecchie delle skill (UISkillListWnd, vtable 0xd25e5c): id 0x72 in [gestore + 0x388], id 0x7e in [+ 0x390];
//   [finestra + 0x28] = visibile (UIWindow::SetShow scrive li')
#include "projectnt.hpp"

namespace {

const uintptr_t SET_JOB = 0x899b50;
const uint8_t SET_JOB_BYTE[] = { 0x55, 0x8b, 0xec, 0x53, 0x56 };   // push ebp; mov ebp,esp; push ebx; push esi
const uintptr_t GESTORE = 0xee87c8;
const uint32_t GESTORE_VTABLE = 0xd27a48;
const uintptr_t MAKE_WINDOW = 0x6349a0;
const uintptr_t DELETE_WINDOW = 0x62b6c0;
const int OFFSET_CLASSE = 0x15cc;
const int OFFSET_VISIBILE = 0x28;

struct finestra_skill {
	int id;
	int campo; // dove il gestore tiene il puntatore alla finestra
};
// 0x25 e' quella usata davvero dal client 2022 (Alt+S); 0x72 e 0x7e sono quelle vecchie, tenute per sicurezza.
const finestra_skill FINESTRE[] = { { 0x25, 0x2ac }, { 0x72, 0x388 }, { 0x7e, 0x390 } };

using tSetJob = void(__thiscall*)(void* sessione, int classe);
using tWindowId = void*(__thiscall*)(void* gestore, int id);
tSetJob g_set_job = nullptr;

template <typename T>
T leggi(uintptr_t base, int offset)
{
	return *reinterpret_cast<T*>(base + offset);
}

void rifai_finestre()
{
	if (leggi<uint32_t>(GESTORE, 0) != GESTORE_VTABLE) {
		pnt_log("schede_skill: gestore delle finestre inatteso, niente da fare");
		return;
	}
	auto make_window = reinterpret_cast<tWindowId>(MAKE_WINDOW);
	auto delete_window = reinterpret_cast<tWindowId>(DELETE_WINDOW);
	for (const auto& f : FINESTRE) {
		auto finestra = leggi<uintptr_t>(GESTORE, f.campo);
		if (finestra == 0)
			continue; // mai aperta: quando si apre ha gia' le schede giuste
		bool visibile = leggi<int>(finestra, OFFSET_VISIBILE) != 0;
		delete_window(reinterpret_cast<void*>(GESTORE), f.id);
		if (visibile)
			make_window(reinterpret_cast<void*>(GESTORE), f.id);
		pnt_log("schede_skill: finestra 0x%X rifatta (%s)", f.id, visibile ? "riaperta" : "era chiusa");
	}
}

// thiscall imitata con fastcall: "this" arriva in ecx, edx non si usa
void __fastcall mio_set_job(void* sessione, void* /*edx*/, int classe)
{
	int prima = leggi<int>(reinterpret_cast<uintptr_t>(sessione), OFFSET_CLASSE);
	g_set_job(sessione, classe);
	if (prima != classe && prima != 0) {
		pnt_log("schede_skill: classe %d -> %d", prima, classe);
		rifai_finestre();
	}
}

} // namespace

void schede_skill_avvio()
{
	g_set_job = reinterpret_cast<tSetJob>(pnt_aggancia(SET_JOB, SET_JOB_BYTE, sizeof(SET_JOB_BYTE),
	                                                  reinterpret_cast<void*>(&mio_set_job), "schede_skill (SetJob)"));
}
