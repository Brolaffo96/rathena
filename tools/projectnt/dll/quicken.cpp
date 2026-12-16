// Project NT: Overlays > Disable Quicken yellow (gruppo O, 15/12/2026).
//
// Il client avvolge di giallo i personaggi con Two-Hand Quicken, One-Hand Quicken e Spear Quicken: e' un effetto
// (0x82, Spear Quicken 0xfa) nello spazio 0xa6 dell'attore. Lo crea in due punti:
// - gestore degli stati (switch sull'EFST a 0x755320): EFST 2 (TWOHANDQUICKEN) e 161 (ONEHAND) -> 0x755339, EFST 68
//   (SPEARQUICKEN) -> 0x7553db. Tolto l'effetto vecchio, `or esi, [ebp + 0x20]; je 0x75bc13` (0x755382 / 0x755423)
//   salta la creazione se lo stato si spegne: qui il je diventa un jmp, cosi' l'effetto non si crea mai;
// - personaggi che entrano nella visuale con opt3 (virtue) OPT3_QUICKEN: `test bl, 1; je 0x7e93cc` (0x7e9366) ->
//   jmp corto, si salta come se il bit non ci fosse.
// - entrata in gioco (relog): il client rilegge gli stati gia' attivi in un altro switch (0x83c961, tabella 0x83f918):
//   EFST 2 -> 0x83c98f, 161 -> 0x83c9ee, 68 -> 0x83cae4 creano l'effetto; qui si salta subito a 0x83f8f0, dove il
//   client va quando l'effetto non si crea (prossimo stato). Visto da Simone il 15/12/2026: al relog il giallo c'era.
// Si scrivono i byte all'avvio e a ogni cambio della voce (i byte originali si controllano prima). Gli effetti gia'
// creati restano finche' lo stato non si rinnova o il personaggio esce dalla visuale.
#include "projectnt.hpp"

#include <cstring>

namespace {

struct Punto {
	uintptr_t dove;
	uint8_t originale[6];
	uint8_t spento[6];
	int n;
};

// je near 0x75bc13 -> jmp near 0x75bc13 + nop; je short +0x61 -> jmp short +0x61
const Punto PUNTI[] = {
	{ 0x755385, { 0x0f, 0x84, 0x88, 0x68, 0x00, 0x00 }, { 0xe9, 0x89, 0x68, 0x00, 0x00, 0x90 }, 6 },
	{ 0x755426, { 0x0f, 0x84, 0xe7, 0x67, 0x00, 0x00 }, { 0xe9, 0xe8, 0x67, 0x00, 0x00, 0x90 }, 6 },
	{ 0x7e9369, { 0x74, 0x61 }, { 0xeb, 0x61 }, 2 },
	// entrata in gioco: jmp 0x83f8f0 al posto dell'inizio del caso
	{ 0x83c98f, { 0xc7, 0x45, 0xc4, 0x00, 0x00 }, { 0xe9, 0x5c, 0x2f, 0x00, 0x00 }, 5 },
	{ 0x83c9ee, { 0xc7, 0x45, 0xb8, 0x00, 0x00 }, { 0xe9, 0xfd, 0x2e, 0x00, 0x00 }, 5 },
	{ 0x83cae4, { 0x83, 0xec, 0x10, 0xc7, 0x85 }, { 0xe9, 0x07, 0x2e, 0x00, 0x00 }, 5 },
};

bool g_ok = false;

void scrivi(const Punto& p, const uint8_t* byte)
{
	DWORD vecchia;
	if (!VirtualProtect(reinterpret_cast<void*>(p.dove), p.n, PAGE_EXECUTE_READWRITE, &vecchia))
		return;
	memcpy(reinterpret_cast<void*>(p.dove), byte, p.n);
	VirtualProtect(reinterpret_cast<void*>(p.dove), p.n, vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(p.dove), p.n);
}

void cambiata(int valore)
{
	if (!g_ok)
		return;
	for (const Punto& p : PUNTI)
		scrivi(p, valore != 0 ? p.spento : p.originale);
}

} // namespace

void quicken_avvio()
{
	g_ok = true;
	for (const Punto& p : PUNTI)
		if (memcmp(reinterpret_cast<void*>(p.dove), p.originale, p.n) != 0) {
			g_ok = false;
			pnt_log("quicken: byte inattesi a 0x%08X, voce spenta", static_cast<unsigned>(p.dove));
		}

	PntVoce v;
	v.scheda = "Overlays";
	v.gruppo = "Characters";
	v.chiave = "quicken_giallo";
	v.titolo = "Disable Quicken yellow";
	v.aiuto = "No yellow glow on characters with Two-Hand, One-Hand or Spear Quicken.";
	v.cambiata = &cambiata;
	pnt_voce(v);

	cambiata(pnt_impostazione("quicken_giallo"));
}
