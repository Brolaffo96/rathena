// Project NT: opacita' parziale delle animazioni delle skill (scheda Effects, "Skill animations": voci_buff.cpp).
// 0% lo fa il server (src/custom/projectnt_buff.hpp: l'animazione non arriva). Fra 1% e 99% lo fa questo file:
// gli effetti nati da quella skill si disegnano piu' trasparenti. Solo per chi guarda, solo nel suo client.
//
// Come (eseguibile 2022-04-06, ricerca del 07/12/2026, appunti in tools/projectnt/client/note_dll.md):
// 1. Pacchetti delle skill (pacchetti.cpp chiama opacita_pacchetto): si ricorda l'ultimo (skill, chi, su chi).
//    Vale solo mentre il client lo lavora (gestori agganciati): niente finestra di tempo.
// 2. CGameActor::LaunchEffect (0x74bf80, thiscall, ecx = personaggio a cui e' attaccato l'effetto, 5 argomenti,
//    restituisce il CRagEffect nuovo): dentro il gestore del pacchetto, se il personaggio (GID a +0x110) e' chi lancia
//    o chi riceve, l'effetto prende l'opacita' della skill. "My character" / "Others" li decide il personaggio
//    dell'effetto: io = "My character" (anche se la skill l'ho lanciata su un altro, l'effetto sull'altro e'
//    "Others"). Diverso dallo 0% del server, che guarda chi lancia e chi riceve.
// 3. Disegno: CRagEffect::Render (0x703120, le animazioni .str) e CEffectPrim::Render (0x6addc0, i "pezzi" degli
//    effetti; il CRagEffect a cui appartengono e' a +0x140) mettono l'opacita' dell'effetto in g_fattore.
// 4. CRenderer::AddRP (0x4e60c0, thiscall(rp, flag)): ogni gruppo di triangoli passa di qui prima di essere messo in
//    coda. Con g_fattore < 100 si scala il colore dei vertici (rp+0 vertici da 0x20 byte, colore a +0x10, rp+4 quanti;
//    rp+0x18 / rp+0x1c = blend di origine / destinazione): l'alfa o l'RGB secondo la coda e il blend (vedi scala()).
// 5. CRenderer::DrawScene (0x4e81c0): dopo il disegno si rimettono i colori originali (gli effetti che non li
//    ricalcolano a ogni fotogramma non sbiadiscono sempre di piu').
// 6. Distruttore di CRagEffect (0x6d8090): l'effetto esce dalla tabella.
// Costo: fuori dagli effetti marcati solo un confronto per AddRP; tabella vuota = nessuna ricerca.
// Poi (07/12/2026, regole generali per tutte le skill): effetti speciali CEffect, figli che ereditano dal padre,
// aree a terra (CSkill), gestori dei pacchetti 0x117 / 0x9ca. Le trappole non cambiano mai.
#include "projectnt.hpp"

#include <windows.h>

#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

const uintptr_t LAUNCH_EFFECT = 0x74bf80;
const uint8_t LAUNCH_EFFECT_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
const uintptr_t EFFETTO_DTOR = 0x6d8090;
const uint8_t EFFETTO_DTOR_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
const uintptr_t EFFETTO_RENDER = 0x703120;
const uint8_t EFFETTO_RENDER_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
const uintptr_t PRIM_RENDER = 0x6addc0;
const uint8_t PRIM_RENDER_BYTE[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0xa4, 0x00, 0x00, 0x00 };
const uintptr_t ADD_RP = 0x4e60c0;
const uint8_t ADD_RP_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c };
const uintptr_t DRAW_SCENE = 0x4e81c0;
const uint8_t DRAW_SCENE_BYTE[] = { 0xa1, 0x0c, 0x96, 0xe8, 0x00 }; // mov eax,[0xe8960c] (indirizzo assoluto: copiabile)
const uintptr_t MIO_AID = 0x113520c;                                 // AID del mio personaggio (CSession)
const int ATTORE_GID = 0x110;                                        // CGameActor: GID (CWorld::GetActor 0x65c580)
const int PRIM_PADRE = 0x140;                                        // CEffectPrim: il CRagEffect (0x68e350)
// Aree a terra ("Ground skills"): ZC_SKILL_ENTRY (0x9ca) -> handler 0x7d3590 crea un CSkill (new 0x420, ctor 0x89ab80,
// vtable 0xd3df50) con l'id dell'unita' a +0x3f8 e il creatore a +0x3f0; i suoi effetti passano da LaunchEffect con
// ecx = il CSkill.
const uintptr_t CSKILL_VTABLE = 0xd3df50;
const int CSKILL_ID = 0x3f8;
const int D3DBLEND_ONE = 2, D3DBLEND_SRCALPHA = 5, D3DBLEND_INVSRCALPHA = 6;

// Effetti "speciali" (classi derivate da CEffect, ~110: Storm Gust, Heal, Meteor...): li crea CEffectMgr::Create
// (0x96aca0, thiscall ecx = [0x115c6c0], 9 argomenti, ret 0x24; 1o argomento = GID del personaggio, 0 se l'effetto
// nasce da un altro effetto; restituisce il CEffect). CGameActor prova prima questo e, se non c'e', LaunchEffect.
// Si disegnano dai metodi 3 e 4 della loro vtable (senza argomenti: per es. CStormGustEffect 4 = 0x9bb2a0 ->
// 0x984470 -> AddRP), si distruggono con il 24 (flag, ret 4). Le vtable si trovano all'avvio: [0] = 0x941a60 e
// [2] = 0x9926c0 (uguali per tutte), in .rdata.
const uintptr_t CREA_EFFETTO = 0x96aca0;
const uint8_t CREA_EFFETTO_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
// CEZ2STREffect (vtable 0xd4ec6c: Pneuma, effetto 0x8d, e gli altri effetti EZ2/STR) ha [0] = 0x9a87d0, stessi
// metodi 3, 4 e 24: e' la 112a classe.
const uintptr_t CEFFECT_SLOT0 = 0x941a60, CEZ2STR_SLOT0 = 0x9a87d0, CEFFECT_SLOT2 = 0x9926c0;
const uintptr_t RDATA_DA = 0xcdb000, RDATA_A = 0xdb0000; // dentro .rdata (0xcdb000-0xe7dde2)
// CRagEffect::OnProcess (vtable [1], 0x6f85c0, thiscall, ret): crea i figli (altri effetti) mentre lavora
const uintptr_t EFFETTO_PROCESS = 0x6f85c0;
const uint8_t EFFETTO_PROCESS_BYTE[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0xec, 0x00, 0x00, 0x00 };
// CSkill::Render (vtable [3], 0x8a0490, ret 4): aree che si disegnano da sole, senza effetto (Pneuma)
const uintptr_t CSKILL_RENDER = 0x8a0490;
const uint8_t CSKILL_RENDER_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x28 };
const int CSKILL_CREATORE = 0x3f0;
const uint32_t PRIMO_ID_NON_GIOCATORE = 100000000; // rAthena: account < 100.000.000, mostri/NPC da 110.000.000
// Gestori dei pacchetti (thiscall, 1 argomento = il pacchetto, ret 4; switch di 0x7a0570, tabella 0x7aab40):
// - ZC_NOTIFY_GROUNDSKILL 0x117 -> 0x7ffb80: crea l'animazione grande delle skill a terra (Storm Gust, LoV, Meteor,
//   Heaven's Drive...) senza padrone (CEffectMgr::Create con GID 0, o per posizione);
// - ZC_SKILL_ENTRY5 0x9ca -> 0x7d3590: crea il CSkill e con SendMsg 0x2d i suoi effetti.
// Mentre lavorano, g_contesto = opacita' della skill del pacchetto: gli effetti che nascono la prendono.
const uintptr_t GESTORE_117 = 0x7ffb80;
const uint8_t GESTORE_117_BYTE[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x8c, 0x00, 0x00, 0x00 };
const uintptr_t GESTORE_9CA = 0x7d3590;
const uint8_t GESTORE_9CA_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
// Controllo di tutte le skill (07/12/2026): i punti che creano effetti senza padrone (CEffectMgr::Create con GID 0)
// sono nei gestori 0x117 / 0x1de / 0x9cb, nei messaggi dei personaggi e del CSkill, e nel "lanciatore"
// CDummyEffectLauncher. Tutti questi ora mettono g_contesto:
// - ZC_NOTIFY_SKILL2 0x1de -> 0x801150 (thiscall(pacchetto), ret 4);
// - ZC_USE_SKILL2 0x9cb -> 0x8068e0 (thiscall(skid, livello, chi, su chi, esito), ret 0x14);
// - CGameActor::SendMsg 0x751c70 (thiscall, 11 argomenti, ret 0x2c; 2o argomento = messaggio): l'opacita' del
//   personaggio (le sue skill recenti), per gli effetti che crea mentre elabora un messaggio;
// - CSkill: vtable 0xd3df50, metodi 1 (OnProcess 0x89d980) e 2 (SendMsg 0x8a18f0): l'opacita' dell'area;
// - CDummyEffectLauncher (vtable 0xd32490, creato da 0x779bc0 per es. nel gestore 0x117, che subito gli manda il
//   messaggio 0xe; i suoi effetti partono piu' tardi da 1 = OnProcess e 2 = SendMsg 0x8a0a70; 0 = distruttore,
//   ret 4): prende g_contesto quando nasce e lo rimette ogni volta che lavora.
const uintptr_t GESTORE_115 = 0x803570;
const uint8_t GESTORE_115_BYTE[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x3c };
const uintptr_t GESTORE_1DE = 0x801150;
const uint8_t GESTORE_1DE_BYTE[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0xa8, 0x00, 0x00, 0x00 };
const uintptr_t GESTORE_9CB = 0x8068e0;
const uint8_t GESTORE_9CB_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
const uintptr_t MSG_ATTORE = 0x751c70;
const uint8_t MSG_ATTORE_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
const uintptr_t LANCIATORE_VTABLE = 0xd32490;
// Costruttore di CEZ2STREffect (0x995180, thiscall senza argomenti, ret): oltre che dalla fabbrica lo chiamano
// direttamente gli effetti che si fanno un figlio (CGlassWall = Ice Wall, metodi 0x988d90 e 0x988af0: il cristallo
// centrale). Il figlio nato cosi' prende g_contesto (l'effetto padre al lavoro).
const uintptr_t EZ2STR_CTOR = 0x995180;
const uint8_t EZ2STR_CTOR_BYTE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
// Classi CEffect che sono informazioni di gioco, non animazioni di skill: sempre intere (aree di avviso e di
// portata, oggetti a terra, aure di livello)
const uintptr_t CEFFECT_INFO[] = {
	0xd4cca8, // CWarningPlaneEffect
	0xd4e330, // CCellRangeEffect
	0xd4e940, // CSquareRangeEffect
	0xd65adc, // CItemDropEffect
	0xd4cfa8, // CRandomOptEffect
	0xd609c4, // CLevel99Effect
	0xd60a34, // CLevel99Orb1Effect
	0xd60aa4, // CLevel99Orb2Effect
	0xd4e570, // CLevel150Effect
	0xd4e5fc, // CLevel150SubEffect
};

using tLaunch = void*(__thiscall*)(void* attore, int id, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
using tCrea = void*(__thiscall*)(void* mgr, uint32_t gid, int tipo, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
                                 uint32_t e, uint32_t f, uint32_t g);
using tDtor = void*(__thiscall*)(void* eff, int flag);
using tRender = void(__thiscall*)(void* obj, void* arg);
using tSenza = uint32_t(__thiscall*)(void* obj);
using tAddRP = void(__thiscall*)(void* renderer, void* rp, int flag);
using tDrawScene = bool(__thiscall*)(void* renderer);
tLaunch g_launch = nullptr;
tCrea g_crea = nullptr;
tDtor g_dtor = nullptr;
tRender g_render_eff = nullptr, g_render_prim = nullptr, g_render_cskill = nullptr;
tSenza g_process = nullptr;
tAddRP g_add_rp = nullptr;
tDrawScene g_draw = nullptr;
using tGestore = void(__thiscall*)(void* modo, const char* pacchetto);
tGestore g_gestore_117 = nullptr, g_gestore_9ca = nullptr, g_gestore_1de = nullptr, g_gestore_115 = nullptr;
using tGestore9cb = uint32_t(__thiscall*)(void* modo, uint32_t skid, uint32_t lv, uint32_t src, uint32_t bersaglio,
                                          uint32_t esito);
tGestore9cb g_gestore_9cb = nullptr;
using tMsg = uint32_t(__thiscall*)(void* obj, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                   uint32_t, uint32_t, uint32_t, uint32_t);
tMsg g_msg_attore = nullptr;
tSenza g_ez2_ctor = nullptr;

// Niente finestra di tempo (Simone, 07/12/2026: un colpo o una pozione subito dopo una skill prendevano la sua
// opacita'): una skill vale solo mentre il client lavora il suo pacchetto (gestori 0x117 / 0x115 / 0x1de / 0x9cb
// agganciati), per gli effetti che nascono li' dentro e per quelli che quel lavoro si porta dietro (aree a terra,
// lanciatori, figli: vedi g_contesto).
struct Pacchetto {
	uint16_t skid = 0;
	uint32_t src = 0, bersaglio = 0;
};
Pacchetto g_pacchetto;        // l'ultimo pacchetto di skill arrivato (opacita_pacchetto, prima del gestore)
bool g_nel_pacchetto = false; // dentro un gestore agganciato: g_pacchetto e' quello che il client sta lavorando

std::unordered_map<void*, uint8_t> g_effetti; // CRagEffect / CEffect -> opacita' (solo < 100)
uint8_t g_fattore = 100;                      // opacita' dell'oggetto che si sta disegnando
uint8_t g_contesto = 100; // opacita' dell'effetto che sta lavorando o disegnando: i figli che crea la ereditano
std::vector<std::pair<uint32_t*, uint32_t>> g_salvati; // colori originali da rimettere dopo DrawScene
std::unordered_set<void*> g_scalati;                   // vertici gia' scalati in questo fotogramma

uint32_t io()
{
	return *reinterpret_cast<const uint32_t*>(MIO_AID);
}

// Opacita' scelta per la skill nella tabella (100 = normale)
uint8_t opacita_di(uint16_t skid, const char* lista = "anim_skill")
{
	for (const std::string& e : pnt_lista(lista)) {
		if (atoi(e.c_str()) != skid)
			continue;
		size_t p = e.find(':');
		int op = p == std::string::npos ? 0 : atoi(e.c_str() + p + 1);
		return static_cast<uint8_t>(op < 0 ? 0 : (op > 100 ? 100 : op));
	}
	return 100;
}

void ricorda(uint16_t skid, uint32_t src, uint32_t bersaglio)
{
	g_pacchetto.skid = skid;
	g_pacchetto.src = src;
	g_pacchetto.bersaglio = bersaglio;
}

// "My character" o "Others" (Simone, 07/12/2026):
// - effetto su un giocatore: io = mio, un altro giocatore = degli altri (Blessing lanciato da me su un altro: altri);
// - effetto su un mostro, un NPC o a terra: di chi ha lanciato la skill (il mio Meteor Storm sui mostri: mio).
bool e_mio(uint32_t dove, uint32_t src)
{
	uint32_t me = io();
	if (dove != 0 && dove < PRIMO_ID_NON_GIOCATORE)
		return dove == me;
	return src == me;
}

// Opacita' della skill "skid" lanciata da "src", per un effetto su "dove" (0 = a terra o senza personaggio):
// - tabella Skill animations, con "My character" / "Others" (e_mio);
// - se non c'e' ma la skill e' in Ground skills: anche il suo lancio (l'animazione del pacchetto, es. i cristalli di
//   Ice Wall che spariscono subito) segue quella tabella (minimo 10, "Placed by me" / "Placed by others").
uint8_t op_lancio(uint16_t skid, uint32_t src, uint32_t dove)
{
	if (skid == 0)
		return 100;
	uint8_t op = opacita_di(skid);
	if (op < 100)
		return pnt_impostazione(e_mio(dove, src) ? "anim_su_me" : "anim_su_altri") != 0 ? op : 100;
	op = opacita_di(skid, "anim_terra");
	if (op >= 100)
		return 100;
	return pnt_impostazione(src == io() ? "terra_mie" : "terra_altri") != 0 ? (op < 10 ? 10 : op) : 100;
}

// Opacita' (< 100) per un effetto sul personaggio "gid" (o lanciato da "src_solo"): solo dentro il gestore del
// pacchetto della skill, se il pacchetto lo riguarda. 100 = niente.
uint8_t op_per(uint32_t gid, uint32_t src_solo = 0)
{
	if (!g_nel_pacchetto)
		return 100;
	const Pacchetto& e = g_pacchetto;
	bool tocca = src_solo != 0 ? e.src == src_solo : (gid != 0 && (e.src == gid || e.bersaglio == gid));
	if (!tocca)
		return 100;
	return op_lancio(e.skid, e.src, src_solo != 0 ? 0 : gid);
}

// Unita' a terra viste: id -> creatore e skill (pnt_skill_di_unita, voci_buff.cpp)
struct Unita {
	uint32_t creatore = 0;
	uint16_t skill = 0;
	bool trappola = false;
	uint32_t tipo = 0; // UNT_* (per le luci delle aree, motore_luci.cpp)
};
std::unordered_map<uint32_t, Unita> g_unita;

// Unita' delle trappole (skill_animazioni.py: IsTrap di skill_db): restano sempre normali, anche se la skill e' nella
// tabella Skill animations
const uint32_t UNITA_TRAPPOLE[] = {
#include "unita_trappole.inc"
};

bool e_trappola(uint32_t tipo)
{
	for (uint32_t t : UNITA_TRAPPOLE)
		if (t == tipo)
			return true;
	return false;
}

// Lanciatori di effetti (CDummyEffectLauncher) -> opacita' presa quando sono nati
std::unordered_map<void*, uint8_t> g_lanciatori;

// Id dell'unita' se l'oggetto e' un CSkill (area a terra), 0 se no
uint32_t unita_di(void* attore, uint32_t* creatore = nullptr)
{
	__try {
		if (*reinterpret_cast<const uintptr_t*>(attore) != CSKILL_VTABLE)
			return 0;
		if (creatore != nullptr)
			*creatore = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(attore) + CSKILL_CREATORE);
		return *reinterpret_cast<const uint32_t*>(static_cast<const char*>(attore) + CSKILL_ID);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

uint32_t gid_di(void* attore)
{
	__try {
		return *reinterpret_cast<const uint32_t*>(static_cast<const char*>(attore) + ATTORE_GID);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

// Ultima skill a terra (0x117) di ogni personaggio: le unita' invisibili (Dummyskill di Storm Gust, LoV, Meteor...)
// arrivano subito dopo il suo pacchetto, e i loro effetti sono di quella skill
std::unordered_map<uint32_t, uint16_t> g_terra_di;

uint8_t op_creatore(uint32_t creatore)
{
	if (creatore == 0)
		return 100;
	auto it = g_terra_di.find(creatore);
	if (it != g_terra_di.end())
		return op_lancio(it->second, creatore, 0);
	return op_per(0, creatore);
}

// Opacita' di un'area a terra della tabella "Ground skills" (minimo 10); 100 se non c'e' o la voce e' spenta;
// 255 se l'unita' non e' in tabella (Dummyskill di Meteor, LoV...: vale la skill del creatore)
uint8_t op_unita(uint32_t u, uint32_t creatore)
{
	auto it = g_unita.find(u);
	if (it != g_unita.end() && it->second.trappola)
		return 100;
	if (it == g_unita.end() || it->second.skill == 0)
		return 255;
	uint8_t op = opacita_di(it->second.skill, "anim_terra");
	if (op >= 100)
		return 100;
	if (op < 10)
		op = 10;
	bool mia = it->second.creatore == io() || (it->second.creatore == 0 && creatore == io());
	return pnt_impostazione(mia ? "terra_mie" : "terra_altri") != 0 ? op : 100;
}

// Opacita' di un effetto nuovo attaccato all'oggetto "attore" (personaggio o CSkill)
uint8_t op_attore(void* attore)
{
	if (attore == nullptr)
		return 100;
	if (!g_lanciatori.empty()) {
		auto it = g_lanciatori.find(attore);
		if (it != g_lanciatori.end())
			return it->second;
	}
	uint32_t creatore = 0;
	if (uint32_t u = unita_di(attore, &creatore)) {
		uint8_t op = op_unita(u, creatore);
		if (op != 255)
			return op;
		return op_creatore(creatore); // unita' invisibile: conta la skill a terra di chi l'ha creata
	}
	uint32_t gid = gid_di(attore);
	return gid != 0 ? op_per(gid) : 100;
}

// Opacita' di un effetto speciale creato per il "gid": un personaggio, o un'area a terra (CSkill: il suo GID e' l'id
// dell'unita'; Pneuma crea cosi' il suo effetto, CEffectMgr::Create con [CSkill+0x110])
uint8_t op_gid(uint32_t gid)
{
	if (gid == 0)
		return 100;
	auto it = g_unita.find(gid);
	if (it == g_unita.end())
		return op_per(gid);
	uint8_t op = op_unita(gid, it->second.creatore);
	if (op != 255)
		return op;
	return op_creatore(it->second.creatore);
}

// Dentro il gestore del pacchetto di una skill (op_per guarda g_pacchetto solo qui)
struct NelPacchetto {
	bool prima;
	NelPacchetto() : prima(g_nel_pacchetto)
	{
		g_nel_pacchetto = true;
	}
	~NelPacchetto()
	{
		g_nel_pacchetto = prima;
	}
};

// Luci delle skill (Simone, 12/12/2026): gli effetti nati per una skill con luce (pnt_skill_luce: Meteor Storm, LoV,
// Fire Bolt...) accendono una luce dove stanno finche' vivono (motore_luci.cpp, luci_effetto). Cosi' la luce dura
// quanto l'animazione vera, a qualunque FPS. Come per l'opacita': la skill la mettono i gestori dei pacchetti
// (0x117, 0x115, 0x1de, 0x9cb) mentre lavorano, il CDummyEffectLauncher la prende quando nasce e la rimette quando
// lavora, un effetto la passa ai figli che crea.
uint16_t g_luce_ctx = 0;                           // skill della luce in questo momento (0 = nessuna)
std::unordered_map<void*, uint16_t> g_eff_luce;    // effetto -> skill della sua luce
std::unordered_map<void*, uint16_t> g_lanc_luce;   // CDummyEffectLauncher -> skill
struct LuceCtx {
	uint16_t prima;
	explicit LuceCtx(uint16_t skill) : prima(g_luce_ctx)
	{
		g_luce_ctx = skill;
	}
	~LuceCtx()
	{
		g_luce_ctx = prima;
	}
};
uint16_t luce_per(uint16_t skid)
{
	return pnt_skill_luce(skid) ? skid : 0;
}
uint16_t luce_di(void* oggetto, const std::unordered_map<void*, uint16_t>& m)
{
	if (m.empty())
		return 0;
	auto it = m.find(oggetto);
	return it == m.end() ? 0 : it->second;
}
// Skill con luce recenti di ogni personaggio (chi lancia e bersaglio, 0x1de / 0x9cb): gli effetti creati mentre il
// personaggio elabora un messaggio (CGameActor::SendMsg) poco dopo sono di quella skill (Holy Light)
struct LuceRecente { uint16_t skill; ULONGLONG quando; };
std::unordered_map<uint32_t, LuceRecente> g_luce_recente;
const ULONGLONG LUCE_RECENTE = 1500;
void luce_ricorda(uint16_t skill, uint32_t src, uint32_t bersaglio)
{
	if (skill == 0)
		return;
	if (g_luce_recente.size() > 2000)
		g_luce_recente.clear();
	ULONGLONG ora = GetTickCount64();
	if (src != 0)
		g_luce_recente[src] = { skill, ora };
	if (bersaglio != 0)
		g_luce_recente[bersaglio] = { skill, ora };
}
uint16_t luce_recente(uint32_t gid)
{
	if (g_luce_recente.empty() || gid == 0)
		return 0;
	auto it = g_luce_recente.find(gid);
	return it != g_luce_recente.end() && GetTickCount64() - it->second.quando < LUCE_RECENTE ? it->second.skill : 0;
}

// Luce degli effetti creati da un'area a terra (CSkill): quella della sua skill. Le aree invisibili (Dummyskill)
// di Thunderstorm, Exploding Dragon, Meteor... sono della skill a terra appena lanciata dal creatore (g_terra_di):
// sono loro, una per cella, a creare i fulmini e le fiamme (log del 13/12/2026)
uint16_t luce_cskill(void* cs)
{
	uint32_t creatore = 0;
	uint32_t u = unita_di(cs, &creatore);
	if (u == 0)
		return 0;
	auto it = g_unita.find(u);
	if (it != g_unita.end() && it->second.skill != 0)
		return luce_per(it->second.skill);
	auto t = g_terra_di.find(creatore);
	return t == g_terra_di.end() ? 0 : luce_per(t->second);
}

uint32_t g_nati_con_luce = 0; // effetti nati con una luce (per tenere viva la luce recente di un personaggio)
void luce_nasce(void* eff)
{
	if (eff == nullptr)
		return;
	if (g_luce_ctx != 0) {
		if (g_eff_luce.size() > 5000)
			g_eff_luce.clear(); // distrutti senza passare dagli agganci: non si cresce all'infinito
		g_eff_luce[eff] = g_luce_ctx;
		++g_nati_con_luce;
	} else {
		if (!g_eff_luce.empty())
			g_eff_luce.erase(eff); // indirizzo riusato
	}
}
// Dove sta la luce: dove l'effetto si disegna davvero. Mentre un effetto con luce si disegna (CEZ2STREffect metodo 4,
// o i CEffectPrim di un CRagEffect), AddRP raccoglie i suoi vertici del mondo visibili (alfa >= ALFA_MIN) e il centro,
// riportato nel mondo, va al motore. La posizione scritta nell'oggetto non serve: negli effetti STR (Meteor, LoV) non
// e' a +0x10, e quella del CRagEffect di Jupitel e' di chi lancia mentre il fulmine e' sul bersaglio (prova di
// Simone, 12/12/2026). Un effetto ancora vivo ma trasparente non fa luce (Grand Cross restava acceso ~10 s).
const int ALFA_MIN = 16;
struct RaccoltaLuce { bool attiva; int n; double x, y, rhw; };
RaccoltaLuce g_rl = {};
void raccogli_luce(const void* rp)
{
	const uint8_t* v = *reinterpret_cast<const uint8_t* const*>(rp);
	int n = *reinterpret_cast<const int*>(static_cast<const uint8_t*>(rp) + 4);
	for (int i = 0; v != nullptr && i < n && i < 4096; ++i) {
		const float* f = reinterpret_cast<const float*>(v + i * 0x20);
		if (f[3] > 0.0f && f[3] < 0.05f && reinterpret_cast<const uint8_t*>(f + 4)[3] >= ALFA_MIN) {
			g_rl.x += f[0];
			g_rl.y += f[1];
			g_rl.rhw += f[3];
			++g_rl.n;
		}
	}
}
// prima e dopo il disegno di un oggetto (chiave = l'oggetto che si disegna) con la luce di quella skill
struct DisegnoLuce {
	uint16_t skill;
	const void* chiave;
	RaccoltaLuce prima;
	DisegnoLuce(uint16_t s, const void* k) : skill(s), chiave(k), prima(g_rl)
	{
		if (skill != 0)
			g_rl = { true, 0, 0, 0, 0 };
	}
	~DisegnoLuce()
	{
		if (skill == 0)
			return;
		RaccoltaLuce r = g_rl;
		g_rl = prima;
		float w[3];
		if (r.n > 0 && pnt_schermo_mondo(static_cast<float>(r.x / r.n), static_cast<float>(r.y / r.n),
		                                 static_cast<float>(r.rhw / r.n), w)) {
			pnt_luce_effetto(skill, chiave, w);
		}
	}
};

// Solo g_contesto (per i gestori dei pacchetti: non disegnano)
struct Contesto {
	uint8_t c;
	explicit Contesto(uint8_t op) : c(g_contesto)
	{
		if (op < 100)
			g_contesto = op;
	}
	~Contesto()
	{
		g_contesto = c;
	}
};

void marca(void* eff, uint8_t op)
{
	g_effetti.erase(eff); // indirizzo riusato: si riparte puliti
	if (op >= 100 && g_contesto < 100)
		op = g_contesto; // nato da un effetto trasparente: lo e' anche lui
	if (op < 100)
		g_effetti[eff] = op;
}


// Spiriti che girano intorno al personaggio (Sight, Ruwach). Ricerca del 12/12/2026 (log di due prove):
// - il client non tiene la posizione dello spirito in un campo: e' un'animazione (CRagEffect) che lancia di continuo
//   con LaunchEffect finche' dura lo stato: Sight = effetto 22, nuova ogni ~1,6 s, dura 270 fotogrammi (4,3 s);
//   Ruwach = 33, nuova ogni ~1,2 s, dura 200 (3,2 s). Cosi' a schermo ci sono 2-3 spiriti insieme;
// - contatore dei fotogrammi a +0x178, durata a +0x17c; i primi ~22 fotogrammi lo spirito compare fermo, poi gira
//   (Sight torna nello stesso punto ogni 72 fotogrammi, Ruwach ogni ~93,5);
// - i pezzi li disegnano i CEffectPrim figli, non il CRagEffect.
// Uno spirito solo (Simone, 12/12/2026): la prima animazione resta e, prima della fine, il contatore torna indietro
// di un numero intero di giri (stesso punto: niente salti); le animazioni nuove dello stesso personaggio finiscono
// subito (OnProcess restituisce 0, come alla fine naturale) e servono solo a dire che lo stato c'e' ancora: senza
// rilanci per SPIRITO_RILANCIO ms l'animazione arriva alla sua fine e sparisce.
// Una luce segue lo spirito (pnt_spirito -> motore_luci.cpp): mentre un pezzo si disegna, AddRP raccoglie i vertici
// (gia' sullo schermo: x, y, rhw) e il loro centro va al motore.
const int EFFETTO_SIGHT = 22, EFFETTO_RUWACH = 33;
const int SPIRITO_CONTATORE = 0x178, SPIRITO_DURATA = 0x17c;
struct GiroSpirito { int id, durata, indietro_da, giro; };
const GiroSpirito GIRI[] = {
	{ EFFETTO_SIGHT, 270, 230, 144 },  // 2 giri da 72: da 230 a 86
	{ EFFETTO_RUWACH, 200, 185, 94 },  // 1 giro (~93,5): da 185 a 91
};
const ULONGLONG SPIRITO_RILANCIO = 2500; // il client rilancia ogni 1,2-1,6 s finche' dura lo stato
// alti: altezza sopra i piedi dei pezzi del fotogramma (lo spirito ha due pezzi: lui e, piu' in basso, la sua ombra
// disegnata da Gravity); soglia = a meta' fra i due nel fotogramma prima (NAN = non ancora nota)
struct Spirito { int id; void* attore; unsigned foto; float basso, alto, soglia; };
std::unordered_map<void*, Spirito> g_spiriti; // CRagEffect -> spirito (solo quelli che restano)
std::unordered_set<void*> g_spiriti_doppi;     // animazioni nuove di uno spirito gia' a schermo: finiscono subito
struct SpiritoVivo { void* eff; ULONGLONG rilancio; };
std::unordered_map<uint64_t, SpiritoVivo> g_spirito_vivo; // personaggio + effetto -> animazione che resta
uint64_t chiave_spirito(void* attore, int id)
{
	return (static_cast<uint64_t>(reinterpret_cast<uintptr_t>(attore)) << 8) | static_cast<uint8_t>(id);
}
const GiroSpirito* giro_di(int id)
{
	for (const GiroSpirito& g : GIRI)
		if (g.id == id)
			return &g;
	return nullptr;
}
void spirito_via(void* eff)
{
	if (!g_spiriti_doppi.empty())
		g_spiriti_doppi.erase(eff);
	if (g_spiriti.empty())
		return;
	auto it = g_spiriti.find(eff);
	if (it == g_spiriti.end())
		return;
	auto v = g_spirito_vivo.find(chiave_spirito(it->second.attore, it->second.id));
	if (v != g_spirito_vivo.end() && v->second.eff == eff)
		g_spirito_vivo.erase(v);
	g_spiriti.erase(it);
}
// OnProcess dello spirito che resta: finche' il client lo rilancia, prima della fine torna indietro di giri interi.
// Il contatore e la durata si controllano: con valori diversi da quelli misurati (un altro client) non si tocca niente
void spirito_avanti(void* eff, const Spirito& sp)
{
	const GiroSpirito* g = giro_di(sp.id);
	auto v = g_spirito_vivo.find(chiave_spirito(sp.attore, sp.id));
	if (g == nullptr || v == g_spirito_vivo.end() || GetTickCount64() - v->second.rilancio > SPIRITO_RILANCIO)
		return;
	__try {
		int* contatore = reinterpret_cast<int*>(static_cast<char*>(eff) + SPIRITO_CONTATORE);
		int durata = *reinterpret_cast<const int*>(static_cast<const char*>(eff) + SPIRITO_DURATA);
		if (durata == g->durata && *contatore >= g->indietro_da && *contatore < durata)
			*contatore -= g->giro;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}
unsigned g_foto = 0; // fotogrammi (DrawScene)
const uintptr_t TICK_FOTOGRAMMA = 0x113bd44; // tick di gioco passati in questo fotogramma (0x90d4b0)
const int TICK_MAX = 4;                       // dopo un blocco lungo non si recupera tutto in un fotogramma
int leggi_tick()
{
	__try {
		return *reinterpret_cast<const int*>(TICK_FOTOGRAMMA);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 1;
	}
}
// Pezzi dello spirito in disegno (AddRP): il centro va alla luce. L'ombra che Gravity disegna sotto lo spirito (log
// del 12/12/2026: secondo pezzo, stesso blend, ~10-20 unita' piu' in basso) non conta per la luce e, con le luci del
// motore accese, non si disegna: sotto una cosa che fa luce non ci va un'ombra scura (Simone, 12/12/2026).
struct Raccolta { bool attiva; int n; double x, y, rhw; Spirito* sp; float piedi_y; };
Raccolta g_racc = {};
// true = il pezzo e' l'ombra dello spirito
bool raccogli(const void* rp)
{
	const uint8_t* v = *reinterpret_cast<const uint8_t* const*>(rp);
	int n = *reinterpret_cast<const int*>(static_cast<const uint8_t*>(rp) + 4);
	double x = 0, y = 0, rhw = 0;
	int k = 0;
	for (int i = 0; v != nullptr && i < n && i < 4096; ++i) {
		const float* f = reinterpret_cast<const float*>(v + i * 0x20);
		if (f[3] > 0.0f && f[3] < 0.05f) { // vertici del mondo (rhw come nel motore)
			x += f[0];
			y += f[1];
			rhw += f[3];
			++k;
		}
	}
	float w[3];
	if (k == 0 || !pnt_schermo_mondo(static_cast<float>(x / k), static_cast<float>(y / k), static_cast<float>(rhw / k), w))
		return false;
	Spirito& sp = *g_racc.sp;
	float h = g_racc.piedi_y - w[1]; // altezza sopra i piedi (y del mondo verso il basso)
	if (sp.foto != g_foto) {
		if (sp.foto != 0 && sp.alto - sp.basso > 3.0f)
			sp.soglia = (sp.alto + sp.basso) * 0.5f;
		sp.foto = g_foto;
		sp.basso = sp.alto = h;
	} else {
		sp.basso = (std::min)(sp.basso, h);
		sp.alto = (std::max)(sp.alto, h);
	}
	if (!std::isnan(sp.soglia) && h < sp.soglia)
		return true;
	g_racc.x += x;
	g_racc.y += y;
	g_racc.rhw += rhw;
	g_racc.n += k;
	return false;
}
// posizione del personaggio nel mondo (CGameActor + 0x10)
bool leggi_piedi(const void* attore, float* piedi)
{
	__try {
		memcpy(piedi, static_cast<const char*>(attore) + 0x10, 3 * sizeof(float));
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}
Spirito* spirito_di(void* eff)
{
	if (g_spiriti.empty())
		return nullptr;
	auto it = g_spiriti.find(eff);
	return it == g_spiriti.end() ? nullptr : &it->second;
}

void* __fastcall mio_launch(void* attore, void*, int id, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	LuceCtx lc(g_luce_ctx != 0 || attore == nullptr ? g_luce_ctx : luce_cskill(attore)); // effetto di un'area a terra
	void* eff = g_launch(attore, id, a, b, c, d);
	if (eff != nullptr)
		marca(eff, op_attore(attore));
	luce_nasce(eff);
	if (eff != nullptr && (id == EFFETTO_SIGHT || id == EFFETTO_RUWACH)) {
		spirito_via(eff); // indirizzo riusato
		uint64_t k = chiave_spirito(attore, id);
		auto v = g_spirito_vivo.find(k);
		if (v != g_spirito_vivo.end()) {
			v->second.rilancio = GetTickCount64(); // lo stato c'e' ancora
			g_spiriti_doppi.insert(eff);
		} else {
			g_spiriti[eff] = { id, attore, 0, 0, 0, NAN };
			g_spirito_vivo[k] = { eff, GetTickCount64() };
		}
	}
	return eff;
}

void* __fastcall mio_crea(void* mgr, void*, uint32_t gid, int tipo, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
                          uint32_t e, uint32_t f, uint32_t g)
{
	uint8_t op = op_gid(gid);
	void* eff;
	{
		Contesto ctx(op); // i figli creati mentre nasce (metodo 1) lo seguono
		eff = g_crea(mgr, gid, tipo, a, b, c, d, e, f, g);
	}
	if (eff != nullptr)
		marca(eff, op);
	luce_nasce(eff);
	return eff;
}

uint32_t __fastcall mio_ez2_ctor(void* eff, void*)
{
	uint32_t r = g_ez2_ctor(eff);
	if (g_contesto < 100)
		marca(eff, 100); // = g_contesto
	return r;
}

void* __fastcall mio_dtor(void* eff, void*, int flag)
{
	if (!g_effetti.empty())
		g_effetti.erase(eff);
	spirito_via(eff);
	if (!g_eff_luce.empty())
		g_eff_luce.erase(eff);
	return g_dtor(eff, flag);
}

uint8_t fattore_di(void* eff)
{
	if (g_effetti.empty() || eff == nullptr)
		return 100;
	auto it = g_effetti.find(eff);
	return it == g_effetti.end() ? 100 : it->second;
}

void __fastcall mio_gestore_117(void* modo, void*, const char* p)
{
	uint16_t skid;
	uint32_t src;
	memcpy(&skid, p + 2, 2);
	memcpy(&src, p + 4, 4);
	NelPacchetto np;
	LuceCtx lc(luce_per(skid));
	Contesto c(op_lancio(skid, src, 0));
	g_gestore_117(modo, p);
}

// ZC_NOTIFY_SKILL_POSITION 0x115 (0x803570, thiscall(pacchetto), ret 4): skill con danno e spostamento
void __fastcall mio_gestore_115(void* modo, void*, const char* p)
{
	uint16_t skid;
	uint32_t src, bersaglio;
	memcpy(&skid, p + 2, 2);
	memcpy(&src, p + 4, 4);
	memcpy(&bersaglio, p + 8, 4);
	NelPacchetto np;
	LuceCtx lc(luce_per(skid));
	Contesto c(op_lancio(skid, src, bersaglio));
	g_gestore_115(modo, p);
}

void __fastcall mio_gestore_9ca(void* modo, void*, const char* p)
{
	uint32_t uid;
	memcpy(&uid, p + 4, 4);
	Contesto c(op_gid(uid));
	g_gestore_9ca(modo, p);
}

void __fastcall mio_gestore_1de(void* modo, void*, const char* p)
{
	uint16_t skid;
	uint32_t src, bersaglio;
	memcpy(&skid, p + 2, 2);
	memcpy(&src, p + 4, 4);
	memcpy(&bersaglio, p + 8, 4);
	NelPacchetto np;
	luce_ricorda(luce_per(skid), src, bersaglio);
	LuceCtx lc(luce_per(skid));
	Contesto c(op_lancio(skid, src, bersaglio));
	g_gestore_1de(modo, p);
}

uint32_t __fastcall mio_gestore_9cb(void* modo, void*, uint32_t skid, uint32_t lv, uint32_t src, uint32_t bersaglio,
                                    uint32_t esito)
{
	NelPacchetto np;
	luce_ricorda(luce_per(static_cast<uint16_t>(skid)), src, bersaglio);
	LuceCtx lc(luce_per(static_cast<uint16_t>(skid)));
	Contesto c(op_lancio(static_cast<uint16_t>(skid), src, bersaglio));
	return g_gestore_9cb(modo, skid, lv, src, bersaglio, esito);
}

// CGameActor::SendMsg: gli effetti creati mentre un personaggio elabora un messaggio seguono le sue skill recenti
uint32_t __fastcall mio_msg_attore(void* att, void*, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5,
                                   uint32_t a6, uint32_t a7, uint32_t a8, uint32_t a9, uint32_t a10, uint32_t a11)
{
	// numeri di danno (numeri_danno.cpp): a2/a3 = messaggio, a4 = dati del colpo
	uint32_t numeri_prima = 0;
	if (numeri_danno_entra(att, a2, a3, a4, &numeri_prima))
		return 0;
	struct Numeri { uint32_t prima; ~Numeri() { numeri_danno_esci(prima); } } numeri{ numeri_prima };
	Contesto c(op_attore(att));
	uint32_t gid = g_luce_ctx != 0 ? 0 : gid_di(att);
	uint16_t recente = luce_recente(gid);
	LuceCtx lc(g_luce_ctx != 0 ? g_luce_ctx : recente);
	uint32_t nati = g_nati_con_luce;
	struct Rinnova { // i colpi a raffica (Lightning Bolt, uno ogni 0,2 s) tengono viva la luce finche' arrivano
		uint32_t gid; uint16_t skill; uint32_t nati;
		~Rinnova() { if (skill != 0 && g_nati_con_luce != nati) g_luce_recente[gid] = { skill, GetTickCount64() }; }
	} rinnova{ gid, recente, nati };
	return g_msg_attore(att, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11);
}

// CSkill (metodi 1 e 2) e CDummyEffectLauncher (0, 1 e 2): originali delle vtable
void* g_cskill_1 = nullptr;
void* g_cskill_2 = nullptr;
void* g_lanc_0 = nullptr;
void* g_lanc_1 = nullptr;
void* g_lanc_2 = nullptr;

uint8_t op_cskill(void* cs)
{
	uint32_t creatore = 0;
	uint32_t u = unita_di(cs, &creatore);
	if (u == 0)
		return 100;
	uint8_t op = op_unita(u, creatore);
	if (op != 255)
		return op;
	return op_creatore(creatore);
}

// --- Aree delle canzoni (13/12/2026) -------------------------------------------------------------------------------
// CSkill::OnProcess (0x89d980) sceglie l'animazione di ogni cella a terra con un elenco per unita' (0x7e-0x10c,
// tabella 0x89f39c / 0x89f240). Il client 2022 (Renewal) ha tolto le canzoni classiche: le unita' 0x9e-0xaf vanno
// al caso vuoto 0x89f230 e le aree non si vedono. Qui si fa quello che il client fa per le altre celle (es. 0xcc con
// EF_BOTTOM_MANHOLE): LaunchEffect dell'effetto a terra della canzone, salvato in [CSkill + 0x400] e tenuto vivo.
const uintptr_t CSKILL_UNITA = 0x74aea0;  // thiscall, numero dell'unita' (come all'inizio di OnProcess)
const uintptr_t CSKILL_PRIMA_1 = 0x74d950; // le due chiamate di OnProcess prima dell'elenco
const uintptr_t CSKILL_PRIMA_2 = 0x74f1e0;

// Unita' UNT_* della canzone -> EF_BOTTOM_* (src/map/skill.hpp e src/map/script.hpp); 0 = non e' una canzone
int effetto_canzone(uint32_t unita)
{
	if (unita >= 0x9e && unita <= 0xa5) // Lullaby ... Siegfried
		return static_cast<int>(unita) + 0x78;
	if (unita == 0xa6) // Dissonance
		return 0x115;
	if (unita >= 0xa7 && unita <= 0xaf) // Whistle ... Service for You
		return static_cast<int>(unita) + 0x77;
	return 0;
}

// true = cella di una canzone fatta qui (OnProcess restituisce 1), false = la fa il client
bool canzone_processa(void* cs)
{
	__try {
		uint8_t* p = static_cast<uint8_t*>(cs);
		int eff = effetto_canzone(reinterpret_cast<uint32_t(__thiscall*)(void*)>(CSKILL_UNITA)(cs));
		if (eff == 0)
			return false;
		reinterpret_cast<void(__thiscall*)(void*)>(CSKILL_PRIMA_1)(cs);
		reinterpret_cast<void(__thiscall*)(void*)>(CSKILL_PRIMA_2)(cs);
		void*& e = *reinterpret_cast<void**>(p + 0x400);
		if (e == nullptr)
			e = reinterpret_cast<void*(__thiscall*)(void*, int, uint32_t, uint32_t, uint32_t, uint32_t)>(LAUNCH_EFFECT)(
				cs, eff, 0, 0, 0, 0);
		if (e != nullptr) {
			void** vt = *reinterpret_cast<void***>(e);
			int f = reinterpret_cast<int(__thiscall*)(void*)>(vt[0x44 / 4])(e);
			reinterpret_cast<void(__thiscall*)(void*, int)>(vt[0x48 / 4])(e, f + 0x15);
		}
		++*reinterpret_cast<int*>(p + 0x3f4);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

uint32_t __fastcall cskill_1(void* cs, void*)
{
	Contesto c(g_unita.empty() ? 100 : op_cskill(cs));
	LuceCtx lc(luce_cskill(cs));
	if (canzone_processa(cs))
		return 1;
	return reinterpret_cast<uint32_t(__thiscall*)(void*)>(g_cskill_1)(cs);
}

uint32_t __fastcall cskill_2(void* cs, void*, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5,
                             uint32_t a6, uint32_t a7, uint32_t a8, uint32_t a9, uint32_t a10, uint32_t a11)
{
	Contesto c(g_unita.empty() ? 100 : op_cskill(cs));
	LuceCtx lc(luce_cskill(cs));
	return reinterpret_cast<tMsg>(g_cskill_2)(cs, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11);
}

uint8_t op_lanciatore(void* l)
{
	if (g_lanciatori.empty())
		return 100;
	auto it = g_lanciatori.find(l);
	return it == g_lanciatori.end() ? 100 : it->second;
}

void* __fastcall lanc_0(void* l, void*, int flag)
{
	g_lanciatori.erase(l);
	if (!g_lanc_luce.empty())
		g_lanc_luce.erase(l);
	return reinterpret_cast<void*(__thiscall*)(void*, int)>(g_lanc_0)(l, flag);
}

uint32_t __fastcall lanc_1(void* l, void*)
{
	Contesto c(op_lanciatore(l));
	LuceCtx lc(luce_di(l, g_lanc_luce));
	return reinterpret_cast<uint32_t(__thiscall*)(void*)>(g_lanc_1)(l);
}

uint32_t __fastcall lanc_2(void* l, void*, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5,
                           uint32_t a6, uint32_t a7, uint32_t a8, uint32_t a9, uint32_t a10, uint32_t a11)
{
	if (a2 == 0xe) { // nasce (0x779bc0): prende l'opacita' del momento (gestore del pacchetto, personaggio)
		if (g_lanciatori.size() > 5000)
			g_lanciatori.clear(); // distrutti senza passare dal metodo 0: non si cresce all'infinito
		if (g_contesto < 100)
			g_lanciatori[l] = g_contesto;
		else
			g_lanciatori.erase(l);
		if (g_lanc_luce.size() > 5000)
			g_lanc_luce.clear();
		if (g_luce_ctx != 0)
			g_lanc_luce[l] = g_luce_ctx;
		else
			g_lanc_luce.erase(l);
	}
	Contesto c(op_lanciatore(l));
	LuceCtx lc(luce_di(l, g_lanc_luce));
	return reinterpret_cast<tMsg>(g_lanc_2)(l, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11);
}

// Mentre un oggetto lavora o si disegna: g_fattore (disegno) e g_contesto (figli) = la sua opacita'
struct Dentro {
	uint8_t f, c;
	int ctx; // per il motore di luci: i pezzi disegnati qui dentro sono di un effetto (ombre_attori.cpp)
	explicit Dentro(uint8_t op) : f(g_fattore), c(g_contesto), ctx(ombre_effetto_entra())
	{
		g_fattore = op;
		g_contesto = op;
	}
	~Dentro()
	{
		g_fattore = f;
		g_contesto = c;
		ombre_effetto_esce(ctx);
	}
};

// Un oggetto senza opacita' sua disegnato dentro un altro (figlio tenuto dal padre, es. il CEZ2STREffect di
// CGlassWall a +0xd4) segue quello di fuori
uint8_t eredita(uint8_t op)
{
	return op < 100 ? op : g_fattore;
}

void __fastcall mio_render_eff(void* eff, void*, void* arg)
{
	Dentro d(eredita(fattore_di(eff)));
	uint16_t luce = luce_di(eff, g_eff_luce);
	LuceCtx lc(luce);
	DisegnoLuce dl(luce, eff);
	g_render_eff(eff, arg);
}

uint32_t __fastcall mio_process(void* eff, void*)
{
	Dentro d(eredita(fattore_di(eff)));
	LuceCtx lc(luce_di(eff, g_eff_luce)); // i figli che crea hanno la sua luce
	if (!g_spiriti_doppi.empty() && g_spiriti_doppi.count(eff))
		return 0; // copia di uno spirito gia' a schermo: finita (il client la toglie come alla fine naturale)
	// Velocita' delle animazioni uguale a ogni FPS (Simone, 13/12/2026: Heal piu' corto a 165 FPS). Il client conta i
	// tick di gioco del fotogramma (~62 al secondo, [TICK_FOTOGRAMMA], scritto a 0x7796c8) e OnProcess fa avanzare
	// quasi tutti gli effetti solo se ce n'e' almeno uno; una parte dei tipi (salti a 0x6f86a6 dell'interruttore sul
	// tipo, Heal compreso) avanza invece a ogni fotogramma: a 165 FPS 2,6 volte piu' veloce del previsto (sotto i 62
	// FPS gli altri rallentano: un passo per fotogramma anche con due tick). Qui ogni effetto avanza una volta per tick.
	int tick = leggi_tick();
	if (tick <= 0)
		return 1; // nessun tick in questo fotogramma: l'effetto resta com'e' (come fa il client per gli altri tipi)
	if (tick > TICK_MAX)
		tick = TICK_MAX;
	uint32_t r = 1;
	for (int i = 0; i < tick && r != 0; ++i) {
		if (Spirito* sp = spirito_di(eff))
			spirito_avanti(eff, *sp);
		r = g_process(eff); // 0 = effetto finito (il client lo toglie)
	}
	return r;
}

void __fastcall mio_render_prim(void* prim, void*, void* arg)
{
	motore::segna_campo(static_cast<char*>(prim));
	void* padre = *reinterpret_cast<void**>(static_cast<char*>(prim) + PRIM_PADRE);
	Dentro d(eredita(g_effetti.empty() ? 100 : fattore_di(padre)));
	DisegnoLuce dl(luce_di(padre, g_eff_luce), prim);
	Spirito* sp = spirito_di(padre);
	float piedi[3]; // posizione del personaggio: altezza dei pezzi e centro del giro della luce
	if (sp == nullptr || !leggi_piedi(sp->attore, piedi)) {
		g_render_prim(prim, arg);
		return;
	}
	g_racc = { true, 0, 0, 0, 0, sp, piedi[1] };
	g_render_prim(prim, arg);
	g_racc.attiva = false;
	if (g_racc.n > 0)
		pnt_spirito(sp->id, sp->attore, piedi, static_cast<float>(g_racc.x / g_racc.n),
			static_cast<float>(g_racc.y / g_racc.n), static_cast<float>(g_racc.rhw / g_racc.n));
}

void __fastcall mio_render_cskill(void* cs, void*, void* arg)
{
	uint8_t op = 100;
	if (!g_unita.empty()) {
		uint32_t creatore = 0;
		if (uint32_t u = unita_di(cs, &creatore)) {
			op = op_unita(u, creatore);
			if (op == 255)
				op = 100;
		}
	}
	Dentro d(op);
	// aree che disegnano da sole il fuoco o i fulmini (Exploding Dragon): la luce sta dove si disegnano
	uint16_t luce = luce_cskill(cs);
	LuceCtx lc(luce);
	DisegnoLuce dl(luce, cs);
	g_render_cskill(cs, arg);
}

// Metodi 3, 4 (disegno) e 24 (distruzione) di tutte le classi CEffect: una sola funzione per tutte, l'originale si
// cerca con la vtable dell'oggetto
struct Originali {
	void* m3 = nullptr;
	void* m4 = nullptr;
	void* m24 = nullptr;
	bool info = false; // CEFFECT_INFO: sempre intero
};
std::unordered_map<void**, Originali> g_cefx;

const Originali* originali(void* obj)
{
	auto it = g_cefx.find(*reinterpret_cast<void***>(obj));
	return it == g_cefx.end() ? nullptr : &it->second;
}

void __fastcall cefx_3(void* obj, void*)
{
	const Originali* o = originali(obj);
	if (o == nullptr)
		return;
	Dentro d(o->info ? 100 : eredita(fattore_di(obj)));
	LuceCtx lc(luce_di(obj, g_eff_luce)); // i figli che crea hanno la sua luce
	reinterpret_cast<void(__thiscall*)(void*)>(o->m3)(obj);
}

void __fastcall cefx_4(void* obj, void*)
{
	const Originali* o = originali(obj);
	if (o == nullptr)
		return;
	Dentro d(o->info ? 100 : eredita(fattore_di(obj)));
	DisegnoLuce dl(luce_di(obj, g_eff_luce), obj);
	reinterpret_cast<void(__thiscall*)(void*)>(o->m4)(obj);
}

void* __fastcall cefx_24(void* obj, void*, int flag)
{
	const Originali* o = originali(obj);
	void* m24 = o != nullptr ? o->m24 : nullptr;
	if (!g_effetti.empty())
		g_effetti.erase(obj);
	spirito_via(obj);
	if (!g_eff_luce.empty())
		g_eff_luce.erase(obj);
	return m24 != nullptr ? reinterpret_cast<void*(__thiscall*)(void*, int)>(m24)(obj, flag) : obj;
}

bool scrivi_vtable(void** voce, void* nuova)
{
	DWORD vecchia;
	if (!VirtualProtect(voce, sizeof(void*), PAGE_EXECUTE_READWRITE, &vecchia))
		return false;
	*voce = nuova;
	VirtualProtect(voce, sizeof(void*), vecchia, &vecchia);
	return true;
}

// Cambia i metodi "quali" della vtable "vt" con "nuovi"; gli originali in "orig"
bool aggancia_vtable(uintptr_t vt, const int* quali, void* const* nuovi, void** orig, int n)
{
	void** v = reinterpret_cast<void**>(vt);
	for (int i = 0; i < n; ++i) {
		if (v[quali[i]] == nuovi[i])
			return true; // gia' fatto
		orig[i] = v[quali[i]];
	}
	for (int i = 0; i < n; ++i)
		if (!scrivi_vtable(&v[quali[i]], nuovi[i]))
			return false;
	return true;
}

// Trova le vtable delle classi CEffect e cambia i metodi 3, 4 e 24. Restituisce quante.
int aggancia_cefx()
{
	int n = 0;
	for (uintptr_t a = RDATA_DA; a + 25 * 4 < RDATA_A; a += 4) {
		void** vt = reinterpret_cast<void**>(a);
		uintptr_t s0 = reinterpret_cast<uintptr_t>(vt[0]);
		if ((s0 != CEFFECT_SLOT0 && s0 != CEZ2STR_SLOT0) || reinterpret_cast<uintptr_t>(vt[2]) != CEFFECT_SLOT2)
			continue;
		Originali o{ vt[3], vt[4], vt[24] };
		for (uintptr_t i : CEFFECT_INFO)
			if (i == a)
				o.info = true;
		if (o.m3 == reinterpret_cast<void*>(&cefx_3))
			continue;
		g_cefx[vt] = o;
		scrivi_vtable(&vt[3], reinterpret_cast<void*>(&cefx_3));
		scrivi_vtable(&vt[4], reinterpret_cast<void*>(&cefx_4));
		scrivi_vtable(&vt[24], reinterpret_cast<void*>(&cefx_24));
		++n;
	}
	return n;
}

void rimetti_colori()
{
	for (auto it = g_salvati.rbegin(); it != g_salvati.rend(); ++it) // al contrario: il valore piu' vecchio vince
		*it->first = it->second;
	g_salvati.clear();
	g_scalati.clear();
}

// Diagnosi: ogni combinazione (flag di AddRP, blend del gruppo) vista negli effetti marcati, una volta, nel log
void registra(int flag, int origine, int destinazione, const char* cosa)
{
	static uint32_t viste[64];
	static int n = 0;
	uint32_t k = (static_cast<uint32_t>(flag) << 16) ^ (static_cast<uint32_t>(origine) << 8) ^ static_cast<uint32_t>(destinazione);
	for (int i = 0; i < n; ++i)
		if (viste[i] == k)
			return;
	if (n < 64) {
		viste[n++] = k;
		pnt_log("opacita': flag 0x%X blend %d/%d -> %s", flag, origine, destinazione, cosa);
	}
}

// Come si fa trasparente un gruppo: dipende dalla coda di CRenderer in cui AddRP lo mette (dai flag) e dal blend con
// cui CRenderer::DrawScene (0x4e9b80) disegna quella coda (07/12/2026):
// - flag 1|4 (con 8, o senza 0x200): code +0x184 / +0x160, blend del gruppo (rp+0x18 origine, rp+0x1c destinazione;
//   le .str passano flag 5 con il blend dello strato). SRCALPHA -> alfa; ONE/ONE -> RGB; altro (es. ONE/ZERO, opaco
//   con alpha test: la campana di Angelus, l'angelo di Providence diventavano neri) -> blend cambiato in
//   SRCALPHA/INVSRCALPHA (rimesso dopo il disegno) e alfa;
// - flag 1|2 senza 4: code +0x118 / +0x124 / +0x130, additive (ONE/ONE) -> RGB;
// - altri con 1: code con alfa (SRCALPHA/INVSRCALPHA) -> alfa;
// - senza 1: code opache: non si tocca (abbassare il colore le farebbe solo scure).
// I campi del blend esistono solo nei gruppi delle code a blend proprio: altrove a +0x18 ci sono altri dati.
void scala(void* rp, int flag)
{
	char* r = static_cast<char*>(rp);
	char* vertici = *reinterpret_cast<char**>(r);
	int n = *reinterpret_cast<int*>(r + 4);
	if (vertici == nullptr || n <= 0 || n > 4096)
		return;
	bool alfa = false, rgb = false;
	if ((flag & 1) && (flag & 4) && ((flag & 8) || !(flag & 0x200))) {
		int* bo = reinterpret_cast<int*>(r + 0x18);
		int* bd = reinterpret_cast<int*>(r + 0x1c);
		if (*bo == D3DBLEND_SRCALPHA) {
			alfa = true;
			registra(flag, *bo, *bd, "alfa");
		} else if (*bo == D3DBLEND_ONE && *bd == D3DBLEND_ONE) {
			rgb = true;
			registra(flag, *bo, *bd, "RGB");
		} else {
			registra(flag, *bo, *bd, "blend cambiato + alfa");
			g_salvati.emplace_back(reinterpret_cast<uint32_t*>(bo), static_cast<uint32_t>(*bo));
			g_salvati.emplace_back(reinterpret_cast<uint32_t*>(bd), static_cast<uint32_t>(*bd));
			*bo = D3DBLEND_SRCALPHA;
			*bd = D3DBLEND_INVSRCALPHA;
			alfa = true;
		}
	} else if ((flag & 1) && (flag & 2) && !(flag & 4)) {
		rgb = true;
		registra(flag, 0, 0, "RGB (coda additiva)");
	} else if (flag & 1) {
		alfa = true;
		registra(flag, 0, 0, "alfa (coda con alfa)");
	} else {
		registra(flag, 0, 0, "niente (coda opaca)");
		return;
	}
	if (!g_scalati.insert(vertici).second)
		return; // gia' scalati in questo fotogramma
	uint32_t f = g_fattore; // 0..99
	if (g_salvati.size() > 200000)
		rimetti_colori(); // DrawScene non e' arrivato (finestra ridotta?): non si cresce all'infinito
	for (int i = 0; i < n; ++i) {
		uint32_t* c = reinterpret_cast<uint32_t*>(vertici + i * 0x20 + 0x10);
		uint32_t v = *c;
		g_salvati.emplace_back(c, v);
		uint32_t a = v >> 24, rr = (v >> 16) & 0xff, gg = (v >> 8) & 0xff, bb = v & 0xff;
		if (alfa)
			a = a * f / 100;
		if (rgb) {
			rr = rr * f / 100;
			gg = gg * f / 100;
			bb = bb * f / 100;
		}
		*c = (a << 24) | (rr << 16) | (gg << 8) | bb;
	}
}

void __fastcall mio_add_rp(void* renderer, void*, void* rp, int flag)
{
	ombre_attori_add_rp(rp); // di quale attore e' questo pezzo (ombre dei personaggi, ombre_attori.cpp)
	if (g_rl.attiva && rp != nullptr) {
		__try {
			raccogli_luce(rp);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
	}
	if (g_racc.attiva && rp != nullptr) {
		bool ombra = false;
		__try {
			ombra = raccogli(rp);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
		if (ombra && pnt_luci_accese())
			return;
	}
	if (g_fattore < 100 && rp != nullptr) {
		__try {
			scala(rp, flag);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
		}
	}
	g_add_rp(renderer, rp, flag);
}

bool __fastcall mio_draw_scene(void* renderer, void*)
{
	++g_foto;
	bool r = g_draw(renderer);
	motore::fine_campo();
	if (!g_salvati.empty())
		rimetti_colori();
	return r;
}

bool g_attivo = false;

// CEffectPrim riserva 512 facce. Solo le particelle 0x75 create dalla griglia di
// Gravitation usano sempre le prime quattro (0x6ab9dd..0x6abefc). Lascia al client
// l'allocazione, il ciclo di inizializzazione e i campi dopo l'array.
__declspec(naked) void facce_gravitation()
{
	__asm {
		mov ecx, 512
		cmp dword ptr [ebp + 4], 0x6ea8ba  // costruttore chiamato da 0x6ea870
		jne avanti
		mov eax, [ebp]
		cmp dword ptr [eax + 4], 0x71ed1f  // chiamata della griglia
		jne avanti
		mov ecx, PNT_FACCE_GRAVITATION
	avanti:
		mov eax, 0x68d984  // lea eax, [esi + 0x2210]
		jmp eax
	}
}

void avvio_facce_gravitation()
{
	// Controlla i due frame EBP, le chiamate e il ciclo di disegno prima
	// di cambiare il contatore nel costruttore condiviso con gli altri effetti.
	const uint8_t prologo[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
	const uint8_t crea[] = { 0x6a, 0x75, 0x66, 0x0f, 0xd6, 0x00, 0x89, 0x48, 0x08, 0x8b, 0xcb, 0xe8, 0x51, 0xbb, 0xfc, 0xff };
	const uint8_t costruisci[] = { 0xe8, 0x56, 0x2c, 0xfa, 0xff };
	const uint8_t prima[] = { 0x8d, 0xb0, 0x10, 0x22, 0, 0 };
	const uint8_t ciclo[] = { 0x83, 0xc7, 0x24, 0x8b, 0x85, 0xd8, 0xfe, 0xff, 0xff, 0x83, 0xc6, 0x6c,
	                          0x81, 0xff, 0x90, 0, 0, 0, 0x0f, 0x8c, 0xe3, 0xfa, 0xff, 0xff };
	const uint8_t contatore[] = { 0xb9, 0, 2, 0, 0, 0x8d, 0x86, 0x10, 0x22, 0, 0 };
	if (!pnt_byte_attesi(0x68d510, prologo) || !pnt_byte_attesi(0x6ea870, prologo) || !pnt_byte_attesi(0x71ed0f, crea) ||
	    !pnt_byte_attesi(0x6ea8b5, costruisci) || !pnt_byte_attesi(0x6ab9dd, prima) || !pnt_byte_attesi(0x6abeea, ciclo) ||
	    !pnt_byte_attesi(0x68d97f, contatore)) {
		pnt_log("Gravitation Field: byte inattesi, resta l'inizializzazione completa delle facce");
		return;
	}
	motore::avvio_campo();
	pnt_aggancia(0x68d97f, contatore, 5, reinterpret_cast<void*>(&facce_gravitation), "Gravitation Field (facce)");
}

// EF_GRAVITATION (522): il lancio e ciascuna delle 25 unita' a terra generano
// una griglia sovrapposta. Mantieni centro ed estremi (-10, 0, 10) e una
// particella per trama in ogni punto. Nessun controllo nel ciclo di disegno.
void riduci_particelle_gravitation()
{
	const uint8_t chiamata[] = { 0xe8, 0xea, 0xc0, 0x02, 0x00 }; // call 0x71eca0
	if (!pnt_byte_attesi(0x6f2bb1, chiamata)) {
		pnt_log("Gravitation Field: chiamata inattesa, resta l'effetto originale");
		return;
	}

	const struct {
		uintptr_t indirizzo;
		uint8_t istruzione[3];
		uint8_t valore;
	} modifiche[] = {
		{ 0x71ef7c, { 0x83, 0xff, 2 }, 1 },  // cmp edi, 2: da stone.bmp a ice.tga
		{ 0x71efa1, { 0x83, 0xff, 4 }, 2 },  // cmp edi, 4: particelle per punto
		{ 0x71efaa, { 0x83, 0xc6, 5 }, 10 }, // add esi, 5: passo della griglia
		{ 0x71efbc, { 0x83, 0xc1, 5 }, 10 }, // add ecx, 5: passo sull'altro asse
	};
	for (const auto& m : modifiche) {
		if (!pnt_byte_attesi(m.indirizzo, m.istruzione)) {
			pnt_log("Gravitation Field: byte inattesi a %p, resta l'effetto originale", reinterpret_cast<void*>(m.indirizzo));
			return;
		}
	}

	auto inizio = reinterpret_cast<void*>(modifiche[0].indirizzo);
	const size_t n = modifiche[_countof(modifiche) - 1].indirizzo + 3 - modifiche[0].indirizzo;
	DWORD vecchia;
	if (!VirtualProtect(inizio, n, PAGE_EXECUTE_READWRITE, &vecchia)) {
		pnt_log("Gravitation Field: VirtualProtect non riuscita (errore %lu)", GetLastError());
		return;
	}
	for (const auto& m : modifiche)
		*reinterpret_cast<uint8_t*>(m.indirizzo + 2) = m.valore;
	if (!VirtualProtect(inizio, n, vecchia, &vecchia))
		pnt_log("Gravitation Field: ripristino della protezione non riuscito (errore %lu)", GetLastError());
	if (!FlushInstructionCache(GetCurrentProcess(), inizio, n))
		pnt_log("Gravitation Field: FlushInstructionCache non riuscita (errore %lu)", GetLastError());
	avvio_facce_gravitation();
}

} // namespace

// Tipo (UNT_*) dell'area a terra con quell'id, 0 se non vista (luci delle aree, motore_luci.cpp)
uint32_t pnt_unita_tipo(uint32_t uid)
{
	auto it = g_unita.find(uid);
	return it == g_unita.end() ? 0 : it->second.tipo;
}

// pacchetti.cpp: ogni pacchetto del server prima che lo veda il gioco
void opacita_pacchetto(const char* buf, int n)
{
	if (!g_attivo || n < 6)
		return;
	uint16_t id;
	memcpy(&id, buf, 2);
	uint16_t skid;
	uint32_t src, bersaglio = 0;
	switch (id) {
		case 0x09cb: // ZC_USE_SKILL2: SKID.W level.L target.L src.L
			memcpy(&skid, buf + 2, 2);
			memcpy(&bersaglio, buf + 8, 4);
			memcpy(&src, buf + 12, 4);
			break;
		case 0x01de: // ZC_NOTIFY_SKILL2: SKID.W AID.L target.L ...
		case 0x0115: // ZC_NOTIFY_SKILL_POSITION
			memcpy(&skid, buf + 2, 2);
			memcpy(&src, buf + 4, 4);
			memcpy(&bersaglio, buf + 8, 4);
			break;
		case 0x0117: // ZC_NOTIFY_GROUNDSKILL: SKID.W AID.L ...
			memcpy(&skid, buf + 2, 2);
			memcpy(&src, buf + 4, 4);
			break;
		case 0x07fb: // ZC_USESKILL_ACK2 (inizio del lancio): src.L target.L x.W y.W SKID.W
		case 0x0b1a: // ZC_USESKILL_ACK3
			memcpy(&src, buf + 2, 4);
			memcpy(&bersaglio, buf + 6, 4);
			memcpy(&skid, buf + 14, 2);
			break;
		case 0x09ca: { // ZC_SKILL_ENTRY5: len.W id.L creatore.L x.W y.W unita'.L ...
			if (n < 20)
				return;
			uint32_t uid, creatore, tipo;
			memcpy(&uid, buf + 4, 4);
			memcpy(&creatore, buf + 8, 4);
			memcpy(&tipo, buf + 16, 4);
			if (g_unita.size() > 20000)
				g_unita.clear();
			g_unita[uid] = { creatore, static_cast<uint16_t>(pnt_skill_di_unita(static_cast<int>(tipo))), e_trappola(tipo), tipo };
			return;
		}
		case 0x0120: { // ZC_SKILL_DISAPPEAR: id.L
			uint32_t uid;
			memcpy(&uid, buf + 2, 4);
			g_unita.erase(uid);
			return;
		}
		case 0x0091: // cambio di mappa: le unita' della mappa vecchia spariscono
		case 0x0092:
		case 0x0ac7:
			g_unita.clear();
			return;
		default:
			return;
	}
	if (n < 16)
		return;
	if (id == 0x07fb || id == 0x0b1a)
		skid = 0; // il cerchio del lancio resta normale (informazione di gioco)
	ricorda(skid, src, bersaglio);
	if (id == 0x0117 && src != 0) {
		if (g_terra_di.size() > 5000)
			g_terra_di.clear();
		g_terra_di[src] = skid;
	}
}

void opacita_avvio()
{
	riduci_particelle_gravitation();

	// Prima il ripristino dei colori: senza di lui niente scala
	g_draw = reinterpret_cast<tDrawScene>(pnt_aggancia(DRAW_SCENE, DRAW_SCENE_BYTE, sizeof(DRAW_SCENE_BYTE),
	                                                   reinterpret_cast<void*>(&mio_draw_scene), "opacita' (DrawScene)"));
	if (g_draw == nullptr)
		return;
	g_add_rp = reinterpret_cast<tAddRP>(pnt_aggancia(ADD_RP, ADD_RP_BYTE, sizeof(ADD_RP_BYTE),
	                                                 reinterpret_cast<void*>(&mio_add_rp), "opacita' (AddRP)"));
	if (g_add_rp == nullptr)
		return;
	g_render_eff = reinterpret_cast<tRender>(pnt_aggancia(EFFETTO_RENDER, EFFETTO_RENDER_BYTE, sizeof(EFFETTO_RENDER_BYTE),
	                                                      reinterpret_cast<void*>(&mio_render_eff), "opacita' (CRagEffect::Render)"));
	g_render_prim = reinterpret_cast<tRender>(pnt_aggancia(PRIM_RENDER, PRIM_RENDER_BYTE, sizeof(PRIM_RENDER_BYTE),
	                                                       reinterpret_cast<void*>(&mio_render_prim), "opacita' (CEffectPrim::Render)"));
	g_dtor = reinterpret_cast<tDtor>(pnt_aggancia(EFFETTO_DTOR, EFFETTO_DTOR_BYTE, sizeof(EFFETTO_DTOR_BYTE),
	                                              reinterpret_cast<void*>(&mio_dtor), "opacita' (~CRagEffect)"));
	if (g_dtor == nullptr)
		return; // senza distruttore la tabella degli effetti non si pulisce: niente marcatura
	g_launch = reinterpret_cast<tLaunch>(pnt_aggancia(LAUNCH_EFFECT, LAUNCH_EFFECT_BYTE, sizeof(LAUNCH_EFFECT_BYTE),
	                                                  reinterpret_cast<void*>(&mio_launch), "opacita' (LaunchEffect)"));
	g_attivo = g_launch != nullptr;
	if (!g_attivo)
		return;
	// Facoltativi: senza, quegli effetti restano solo interi
	g_process = reinterpret_cast<tSenza>(pnt_aggancia(EFFETTO_PROCESS, EFFETTO_PROCESS_BYTE, sizeof(EFFETTO_PROCESS_BYTE),
	                                                  reinterpret_cast<void*>(&mio_process), "opacita' (CRagEffect::OnProcess)"));
	g_render_cskill = reinterpret_cast<tRender>(pnt_aggancia(CSKILL_RENDER, CSKILL_RENDER_BYTE, sizeof(CSKILL_RENDER_BYTE),
	                                                         reinterpret_cast<void*>(&mio_render_cskill), "opacita' (CSkill::Render)"));
	g_gestore_117 = reinterpret_cast<tGestore>(pnt_aggancia(GESTORE_117, GESTORE_117_BYTE, sizeof(GESTORE_117_BYTE),
	                                                        reinterpret_cast<void*>(&mio_gestore_117), "opacita' (pacchetto 0x117)"));
	g_gestore_9ca = reinterpret_cast<tGestore>(pnt_aggancia(GESTORE_9CA, GESTORE_9CA_BYTE, sizeof(GESTORE_9CA_BYTE),
	                                                        reinterpret_cast<void*>(&mio_gestore_9ca), "opacita' (pacchetto 0x9ca)"));
	g_gestore_115 = reinterpret_cast<tGestore>(pnt_aggancia(GESTORE_115, GESTORE_115_BYTE, sizeof(GESTORE_115_BYTE),
	                                                        reinterpret_cast<void*>(&mio_gestore_115), "opacita' (pacchetto 0x115)"));
	g_gestore_1de = reinterpret_cast<tGestore>(pnt_aggancia(GESTORE_1DE, GESTORE_1DE_BYTE, sizeof(GESTORE_1DE_BYTE),
	                                                        reinterpret_cast<void*>(&mio_gestore_1de), "opacita' (pacchetto 0x1de)"));
	g_gestore_9cb = reinterpret_cast<tGestore9cb>(pnt_aggancia(GESTORE_9CB, GESTORE_9CB_BYTE, sizeof(GESTORE_9CB_BYTE),
	                                                           reinterpret_cast<void*>(&mio_gestore_9cb), "opacita' (pacchetto 0x9cb)"));
	g_msg_attore = reinterpret_cast<tMsg>(pnt_aggancia(MSG_ATTORE, MSG_ATTORE_BYTE, sizeof(MSG_ATTORE_BYTE),
	                                                   reinterpret_cast<void*>(&mio_msg_attore), "opacita' (CGameActor::SendMsg)"));
	{
		const int quali[] = { 1, 2 };
		void* const nuovi[] = { reinterpret_cast<void*>(&cskill_1), reinterpret_cast<void*>(&cskill_2) };
		void* orig[2] = {};
		bool ok = aggancia_vtable(CSKILL_VTABLE, quali, nuovi, orig, 2);
		if (ok && orig[0] != nullptr) {
			g_cskill_1 = orig[0];
			g_cskill_2 = orig[1];
		}
		pnt_log("opacita' (CSkill OnProcess/SendMsg): %s", ok ? "agganciata" : "NON agganciata");
	}
	{
		const int quali[] = { 0, 1, 2 };
		void* const nuovi[] = { reinterpret_cast<void*>(&lanc_0), reinterpret_cast<void*>(&lanc_1),
		                        reinterpret_cast<void*>(&lanc_2) };
		void* orig[3] = {};
		bool ok = aggancia_vtable(LANCIATORE_VTABLE, quali, nuovi, orig, 3);
		if (ok && orig[0] != nullptr) {
			g_lanc_0 = orig[0];
			g_lanc_1 = orig[1];
			g_lanc_2 = orig[2];
		}
		pnt_log("opacita' (CDummyEffectLauncher): %s", ok ? "agganciata" : "NON agganciata");
	}
	g_ez2_ctor = reinterpret_cast<tSenza>(pnt_aggancia(EZ2STR_CTOR, EZ2STR_CTOR_BYTE, sizeof(EZ2STR_CTOR_BYTE),
	                                                   reinterpret_cast<void*>(&mio_ez2_ctor), "opacita' (CEZ2STREffect)"));
	int n = aggancia_cefx();
	pnt_log("opacita': %d classi CEffect agganciate", n);
	if (n > 0)
		g_crea = reinterpret_cast<tCrea>(pnt_aggancia(CREA_EFFETTO, CREA_EFFETTO_BYTE, sizeof(CREA_EFFETTO_BYTE),
		                                              reinterpret_cast<void*>(&mio_crea), "opacita' (CEffectMgr::Create)"));
	pnt_log("opacita' delle skill: %s", g_attivo ? "attiva" : "spenta");
}
