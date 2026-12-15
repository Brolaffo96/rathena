// Project NT: voci del gruppo N (Interface) di Project NT Settings, tools/projectnt/client/impostazioni_piano.md.
//
// 1) Mouse cursor: dimensione e colore. Il lavoro lo fa cursore.cpp (cursore_imposta).
// 2) Invert the mouse wheel zoom (zoom_invertito). Il client mette la rotella del fotogramma in [0xe9ab94] (CMouse
//    0xe9ab78 + 0x1c, copiata da +0x28 in 0x9078a0). Lo zoom e' in CGameMode (0x781bb7): `cmp [0xe9ab94], 0` e
//    `jle 0x781bca` (0x7e 0x0a a 0x781bbe) sceglie il passo, avvicina (rotella in su) o allontana; poi cambia
//    [CView + 0x4c]. Rovesciando quel salto (jg, 0x7f) la rotella fa l'opposto solo per lo zoom: le finestre (0x63fcdf,
//    0x63feb2), Shift + rotella (0x7819ad) e il resto leggono lo stesso valore e non cambiano. Arriva qui solo con
//    rotella != 0 (0x78193b).
// 3) Hide shop signs (insegne_nascoste): voce dell'account, il lavoro lo fa il server (src/custom/projectnt_insegne.hpp).
#include "projectnt.hpp"

#include <cstring>

namespace {

const uintptr_t ZOOM_SALTO = 0x781bbe;
const uint8_t ZOOM_ATTESO[] = { 0x83, 0x3d, 0x94, 0xab, 0xe9, 0x00, 0x00 }; // cmp dword ptr [0xe9ab94], 0 (0x781bb7)
const uint8_t JLE = 0x7e, JG = 0x7f;
bool g_zoom_ok = false;

void zoom_imposta(int invertito)
{
	if (!g_zoom_ok)
		return;
	uint8_t* p = reinterpret_cast<uint8_t*>(ZOOM_SALTO);
	uint8_t voluto = invertito != 0 ? JG : JLE;
	if (*p == voluto)
		return;
	DWORD vecchia;
	if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &vecchia))
		return;
	*p = voluto;
	VirtualProtect(p, 1, vecchia, &vecchia);
	FlushInstructionCache(GetCurrentProcess(), p, 1);
}

void cursore_cambiato(int)
{
	cursore_imposta(pnt_impostazione("cursore_scala"),
		pnt_impostazione("cursore_colora") != 0 ? pnt_impostazione("cursore_colore") : -1);
}

} // namespace

void voci_interfaccia_avvio()
{
	const uint8_t* z = reinterpret_cast<const uint8_t*>(ZOOM_SALTO - 7);
	g_zoom_ok = memcmp(z, ZOOM_ATTESO, sizeof(ZOOM_ATTESO)) == 0 && (z[7] == JLE || z[7] == JG) && z[8] == 0x0a;
	if (!g_zoom_ok)
		pnt_log("voci_interfaccia: byte dello zoom inattesi a 0x00781BB7, rotella invertita non disponibile");

	PntVoce v;
	v.scheda = "Interface";
	v.gruppo = "Mouse cursor";
	v.chiave = "cursore_scala";
	v.titolo = "Cursor size";
	v.tipo = PntVoceTipo::Cursore;
	v.predefinito = 100;
	v.minimo = 100;
	v.massimo = 250;
	v.passo = 25;
	v.unita = "%";
	v.cambiata = &cursore_cambiato;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Mouse cursor";
	v.chiave = "cursore_colora";
	v.titolo = "Color the cursor";
	v.aiuto = "Off: the game's own colors.";
	v.cambiata = &cursore_cambiato;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Mouse cursor";
	v.chiave = "cursore_colore";
	v.titolo = "Cursor color";
	v.tipo = PntVoceTipo::Colore;
	v.genitore = "cursore_colora";
	v.predefinito = 0x00E0E0;
	v.cambiata = &cursore_cambiato;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Camera";
	v.chiave = "zoom_invertito";
	v.titolo = "Invert the mouse wheel zoom";
	v.aiuto = "Wheel up zooms out, wheel down zooms in. Windows and Shift + wheel do not change.";
	v.cambiata = &zoom_imposta;
	pnt_voce(v);

	v = PntVoce();
	v.scheda = "Interface";
	v.gruppo = "Shops";
	v.chiave = "insegne_nascoste";
	v.titolo = "Hide shop signs";
	v.aiuto = "Signs of other players' shops (selling and buying). Open shops from the catalog (@market).";
	v.dove = PntSalva::Account;
	pnt_voce(v);

	cursore_cambiato(0);
	zoom_imposta(pnt_impostazione("zoom_invertito"));
}
