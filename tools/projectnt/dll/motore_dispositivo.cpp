// Project NT: motore Direct3D 11, parte Direct3D (IDirect3D7, IDirect3DDevice7: shader, stati, disegno).
// Spiegazione generale in motore_d3d11.hpp.
//
// Come si traduce il disegno del client:
// - i vertici arrivano gia' proiettati sullo schermo (XYZRHW): lo shader dei vertici li riporta nelle coordinate di
//   Direct3D 11 (con il mezzo pixel di differenza fra Direct3D 7 e 11) e tiene la w per la prospettiva;
// - le "fasi delle texture" di Direct3D 7 (COLOROP, ALPHAOP, argomenti) le fa lo shader dei pixel leggendo le
//   impostazioni da un buffer di costanti: un solo shader per tutte le combinazioni;
// - alpha test, specular e nebbia dei vertici nello shader; blend, z e cull con gli oggetti di stato di Direct3D 11,
//   creati una volta per combinazione e ricordati.
#include <algorithm>
#include <unordered_set>
#include <tuple>
#include <mutex>
#include <array>
#include <unordered_map>
#include "ombre_modelli.hpp"
#include "motore_d3d11.hpp"

#include <cfloat>
#include <cstring>
#include <map>
#include <string>

namespace motore {

namespace {

// Shader: sorgente in motore_shader.hlsl, gia' compilati da crea_shader.py (niente d3dcompiler nel gioco)
#include "motore_shader.inc"

struct Parametri {
	float scala[2];
	float alfa_rif;
	int alfa_test;
	int f0a[4], f0b[4], f1a[4], f1b[4];
	float fattore[4];
	float nebbia[4];
	int varie[4];
	int varie2[4]; // [0] sprite (strisce di 4 vertici con la trasparenza): lato sinistro/destro per la luce (fase 3c)
};

struct Risorse {
	ID3D11VertexShader* vs = nullptr;
	ID3D11PixelShader* ps = nullptr;
	ID3D11PixelShader* ps_piatto = nullptr;
	ID3D11VertexShader* vs_strato = nullptr;
	ID3D11PixelShader* ps_strato = nullptr;
	ID3D11PixelShader* ps_luci = nullptr; // passata finale delle luci (fase 1, motore_luci.cpp)
	// ombre del sole (fase 4)
	ID3D11VertexShader* vs_ombra = nullptr;
	ID3D11PixelShader* ps_ombra = nullptr;
	ID3D11InputLayout* lay_ombra = nullptr;
	ID3D11Buffer* vb_ombra = nullptr;
	UINT vb_ombra_dim = 16u << 20; // modelli di tutta la mappa (fase 4c): Prontera ~185.000 vertici
	ID3D11Buffer* cb_ombra = nullptr;
	ID3D11Texture2D* tex_ombra = nullptr;
	ID3D11DepthStencilView* dsv_ombra = nullptr;
	ID3D11ShaderResourceView* srv_ombra = nullptr;
	// seconda mappa: solo personaggi e mostri (cosi' uno sprite non fa ombra su se stesso)
	ID3D11Texture2D* tex_ombra2 = nullptr;
	ID3D11DepthStencilView* dsv_ombra2 = nullptr;
	ID3D11ShaderResourceView* srv_ombra2 = nullptr;
	ID3D11Buffer* vb_sprite = nullptr;
	UINT vb_sprite_dim = 1u << 20;
	ID3D11SamplerState* cmp_ombra = nullptr;
	ID3D11RasterizerState* raster_ombra = nullptr;
	// ombre dei fuochi (fase 4d): 6 facce per posto, PUNTI_MAX posti
	ID3D11VertexShader* vs_ombra_punto = nullptr;
	ID3D11PixelShader* ps_ombra_punto = nullptr;
	ID3D11Texture2D* tex_punti = nullptr;
	ID3D11DepthStencilView* dsv_punti[6 * 8] = {}; // 6 * PUNTI_MAX
	ID3D11ShaderResourceView* srv_punti = nullptr;
	// personaggi e mostri visti dai fuochi (passo 2): rifatte a ogni fotogramma
	ID3D11Texture2D* tex_punti2 = nullptr;
	ID3D11DepthStencilView* dsv_punti2[6 * 8] = {};
	ID3D11ShaderResourceView* srv_punti2 = nullptr;
	ID3D11Buffer* vb_sprite_punti = nullptr;
	ID3D11Buffer* cb_faccia = nullptr; // b3 del vertex shader
	ID3D11Buffer* cb_punti = nullptr;  // b4 di ps_luci
	ID3D11SamplerState* cmp_punti = nullptr;
	std::string vs_codice;
	ID3D11Buffer* vb = nullptr;
	UINT vb_dim = 8u << 20;
	UINT vb_pos = 0;
	bool vb_nuovo = true;
	ID3D11Buffer* mancanti = nullptr; // slot 1: valori per gli elementi che il formato dei vertici non ha
	ID3D11Buffer* cb = nullptr;
	ID3D11Buffer* mondo = nullptr; // cbuffer Mondo (b1): telecamera e luci, una volta per fotogramma (motore_luci.cpp)
	std::map<DWORD, std::pair<ID3D11InputLayout*, UINT>> layout;
	std::map<uint32_t, ID3D11BlendState*> blend;
	std::map<uint32_t, ID3D11DepthStencilState*> zeta;
	std::map<uint32_t, ID3D11RasterizerState*> raster;
	std::map<uint32_t, ID3D11SamplerState*> campionatori;
};
Risorse r;

} // namespace

// Ombre del sole (fase 4, note_luci.md): risorse create una volta; se qualcosa manca le ombre restano spente
const UINT OMBRE_LATO = 2048; // come in motore_luci.cpp
// ombre dei fuochi (fase 4d): come PUNTI_MAX, PUNTO_LATO in motore_shader.hlsl
// 8 fuochi con l'ombra (erano 4: nelle fogne di Prontera i bracieri vicini sono di piu' e uno che perdeva l'ombra
// illuminava di colpo la sua zona, Simone 09/12/2026)
const UINT PUNTI_MAX = 8, PUNTI_LATO = 512;
struct PuntiCb {
	int slot[MAX_LUCI];
	float pos[PUNTI_MAX][4];
	float par[4];
	float forza[PUNTI_MAX]; // posto -> quanto e' accesa la luce del suo fuoco (sale e scende in 0,4 s: niente lampi)
};
void ombre_avvia()
{
	g.dev->CreateVertexShader(SHADER_VS_OMBRA, sizeof(SHADER_VS_OMBRA), nullptr, &r.vs_ombra);
	g.dev->CreatePixelShader(SHADER_PS_OMBRA, sizeof(SHADER_PS_OMBRA), nullptr, &r.ps_ombra);
	D3D11_INPUT_ELEMENT_DESC el[3] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};
	g.dev->CreateInputLayout(el, 3, SHADER_VS_OMBRA, sizeof(SHADER_VS_OMBRA), &r.lay_ombra);
	D3D11_BUFFER_DESC d = {};
	d.ByteWidth = r.vb_ombra_dim;
	d.Usage = D3D11_USAGE_DYNAMIC;
	d.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	g.dev->CreateBuffer(&d, nullptr, &r.vb_ombra);
	D3D11_BUFFER_DESC dc = {};
	dc.ByteWidth = 16;
	dc.Usage = D3D11_USAGE_DEFAULT;
	dc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	g.dev->CreateBuffer(&dc, nullptr, &r.cb_ombra);
	auto mappa = [](ID3D11Texture2D*& tex, ID3D11DepthStencilView*& dsv, ID3D11ShaderResourceView*& srv) {
		D3D11_TEXTURE2D_DESC t = {};
		t.Width = t.Height = OMBRE_LATO;
		t.MipLevels = t.ArraySize = 1;
		t.Format = DXGI_FORMAT_R32_TYPELESS;
		t.SampleDesc.Count = 1;
		t.Usage = D3D11_USAGE_DEFAULT;
		t.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
		if (SUCCEEDED(g.dev->CreateTexture2D(&t, nullptr, &tex))) {
			D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
			dv.Format = DXGI_FORMAT_D32_FLOAT;
			dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
			g.dev->CreateDepthStencilView(tex, &dv, &dsv);
			D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
			sv.Format = DXGI_FORMAT_R32_FLOAT;
			sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			sv.Texture2D.MipLevels = 1;
			g.dev->CreateShaderResourceView(tex, &sv, &srv);
		}
	};
	mappa(r.tex_ombra, r.dsv_ombra, r.srv_ombra);
	mappa(r.tex_ombra2, r.dsv_ombra2, r.srv_ombra2);
	d.ByteWidth = r.vb_sprite_dim;
	g.dev->CreateBuffer(&d, nullptr, &r.vb_sprite);
	D3D11_SAMPLER_DESC s = {};
	s.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
	s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
	s.BorderColor[0] = s.BorderColor[1] = s.BorderColor[2] = s.BorderColor[3] = 1.0f;
	s.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
	s.MaxLOD = D3D11_FLOAT32_MAX;
	g.dev->CreateSamplerState(&s, &r.cmp_ombra);
	D3D11_RASTERIZER_DESC rd = {};
	rd.FillMode = D3D11_FILL_SOLID;
	rd.CullMode = D3D11_CULL_NONE;
	rd.DepthClipEnable = TRUE;
	rd.DepthBias = 0;
	rd.SlopeScaledDepthBias = 1.5f;
	g.dev->CreateRasterizerState(&rd, &r.raster_ombra);
	bool ok = r.vs_ombra && r.ps_ombra && r.lay_ombra && r.vb_ombra && r.cb_ombra && r.dsv_ombra && r.srv_ombra &&
		r.cmp_ombra && r.raster_ombra && r.dsv_ombra2 && r.srv_ombra2 && r.vb_sprite;
	pnt_log("luci: ombre del sole %s", ok ? "pronte" : "NON disponibili (risorse non create)");
	if (!ok) {
		r.vs_ombra = nullptr;
		return;
	}
	// ombre dei fuochi (fase 4d)
	g.dev->CreateVertexShader(SHADER_VS_OMBRA_PUNTO, sizeof(SHADER_VS_OMBRA_PUNTO), nullptr, &r.vs_ombra_punto);
	g.dev->CreatePixelShader(SHADER_PS_OMBRA_PUNTO, sizeof(SHADER_PS_OMBRA_PUNTO), nullptr, &r.ps_ombra_punto);
	D3D11_TEXTURE2D_DESC t = {};
	t.Width = t.Height = PUNTI_LATO;
	t.MipLevels = 1;
	t.ArraySize = 6 * PUNTI_MAX;
	t.Format = DXGI_FORMAT_R32_TYPELESS;
	t.SampleDesc.Count = 1;
	t.Usage = D3D11_USAGE_DEFAULT;
	t.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
	auto cubi = [&](ID3D11Texture2D*& tex, ID3D11DepthStencilView** dsv, ID3D11ShaderResourceView*& srv) {
		bool ok = SUCCEEDED(g.dev->CreateTexture2D(&t, nullptr, &tex));
		for (UINT i = 0; ok && i < 6 * PUNTI_MAX; ++i) {
			D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
			dv.Format = DXGI_FORMAT_D32_FLOAT;
			dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
			dv.Texture2DArray.FirstArraySlice = i;
			dv.Texture2DArray.ArraySize = 1;
			ok = SUCCEEDED(g.dev->CreateDepthStencilView(tex, &dv, &dsv[i]));
		}
		if (ok) {
			D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
			sv.Format = DXGI_FORMAT_R32_FLOAT;
			sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
			sv.Texture2DArray.MipLevels = 1;
			sv.Texture2DArray.ArraySize = 6 * PUNTI_MAX;
			ok = SUCCEEDED(g.dev->CreateShaderResourceView(tex, &sv, &srv));
		}
		return ok;
	};
	bool ok2 = r.vs_ombra_punto && r.ps_ombra_punto && cubi(r.tex_punti, r.dsv_punti, r.srv_punti) &&
		cubi(r.tex_punti2, r.dsv_punti2, r.srv_punti2);
	d.ByteWidth = r.vb_sprite_dim;
	ok2 = ok2 && SUCCEEDED(g.dev->CreateBuffer(&d, nullptr, &r.vb_sprite_punti));
	dc.ByteWidth = 32;
	ok2 = ok2 && SUCCEEDED(g.dev->CreateBuffer(&dc, nullptr, &r.cb_faccia));
	dc.ByteWidth = sizeof(PuntiCb);
	ok2 = ok2 && SUCCEEDED(g.dev->CreateBuffer(&dc, nullptr, &r.cb_punti));
	s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	ok2 = ok2 && SUCCEEDED(g.dev->CreateSamplerState(&s, &r.cmp_punti));
	pnt_log("luci: ombre dei fuochi %s", ok2 ? "pronte" : "NON disponibili (risorse non create)");
	if (!ok2)
		r.vs_ombra_punto = nullptr;
}

bool risorse_avvia()
{
	g.dev->CreateVertexShader(SHADER_VS_STRATO, sizeof(SHADER_VS_STRATO), nullptr, &r.vs_strato);
	g.dev->CreatePixelShader(SHADER_PS_STRATO, sizeof(SHADER_PS_STRATO), nullptr, &r.ps_strato);
	g.dev->CreateVertexShader(SHADER_VS, sizeof(SHADER_VS), nullptr, &r.vs);
	g.dev->CreatePixelShader(SHADER_PS, sizeof(SHADER_PS), nullptr, &r.ps);
	g.dev->CreatePixelShader(SHADER_PS_PIATTO, sizeof(SHADER_PS_PIATTO), nullptr, &r.ps_piatto);
	g.dev->CreatePixelShader(SHADER_PS_LUCI, sizeof(SHADER_PS_LUCI), nullptr, &r.ps_luci);
	ombre_avvia();
	r.vs_codice.assign(reinterpret_cast<const char*>(SHADER_VS), sizeof(SHADER_VS));

	D3D11_BUFFER_DESC d = {};
	d.ByteWidth = r.vb_dim;
	d.Usage = D3D11_USAGE_DYNAMIC;
	d.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	g.dev->CreateBuffer(&d, nullptr, &r.vb);

	const uint32_t mancanti[4] = { 0xFFFFFFFFu, 0, 0, 0 }; // diffuse bianco, specular nero, coordinate 0
	D3D11_BUFFER_DESC dm = {};
	dm.ByteWidth = sizeof(mancanti);
	dm.Usage = D3D11_USAGE_IMMUTABLE;
	dm.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	D3D11_SUBRESOURCE_DATA sm = { mancanti, 0, 0 };
	g.dev->CreateBuffer(&dm, &sm, &r.mancanti);

	D3D11_BUFFER_DESC dc = {};
	dc.ByteWidth = sizeof(Parametri);
	dc.Usage = D3D11_USAGE_DEFAULT;
	dc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	g.dev->CreateBuffer(&dc, nullptr, &r.cb);
	Mondo vuoto = {};
	D3D11_BUFFER_DESC dmo = {};
	dmo.ByteWidth = sizeof(Mondo);
	dmo.Usage = D3D11_USAGE_DEFAULT;
	dmo.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	D3D11_SUBRESOURCE_DATA smo = { &vuoto, 0, 0 };
	g.dev->CreateBuffer(&dmo, &smo, &r.mondo);
	if (!r.vs || !r.ps || !r.ps_piatto || !r.vs_strato || !r.ps_strato || !r.ps_luci || !r.vb || !r.mancanti || !r.cb ||
		!r.mondo) {
		pnt_log("motore: risorse di Direct3D 11 non create, resta DirectDraw");
		return false;
	}
	return true;
}

namespace {

// --- Oggetti di stato ricordati -------------------------------------------------------------------------------------

std::pair<ID3D11InputLayout*, UINT> layout_per(DWORD fvf)
{
	auto it = r.layout.find(fvf);
	if (it != r.layout.end())
		return it->second;
	std::pair<ID3D11InputLayout*, UINT> esito = { nullptr, 0 };
	if ((fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW) {
		log_una_volta(("fvf" + std::to_string(fvf)).c_str(), "formato dei vertici %lX non gestito (non XYZRHW)", fvf);
		r.layout[fvf] = esito;
		return esito;
	}
	UINT o = 16;
	int od = -1, os = -1, ot[2] = { -1, -1 };
	if (fvf & D3DFVF_NORMAL) o += 12;
	if (fvf & D3DFVF_RESERVED1) o += 4;
	if (fvf & D3DFVF_DIFFUSE) { od = o; o += 4; }
	if (fvf & D3DFVF_SPECULAR) { os = o; o += 4; }
	int n = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
	for (int i = 0; i < n; ++i) {
		DWORD f = (fvf >> (16 + 2 * i)) & 3;
		UINT dim = f == 0 ? 8 : f == 1 ? 12 : f == 2 ? 16 : 4;
		if (i < 2 && dim >= 8)
			ot[i] = static_cast<int>(o);
		o += dim;
	}
	auto el = [](const char* nome, UINT indice, DXGI_FORMAT formato, int offset, UINT da_mancanti) {
		D3D11_INPUT_ELEMENT_DESC e = {};
		e.SemanticName = nome;
		e.SemanticIndex = indice;
		e.Format = formato;
		e.InputSlot = offset >= 0 ? 0 : 1;
		e.AlignedByteOffset = offset >= 0 ? static_cast<UINT>(offset) : da_mancanti;
		e.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
		return e;
	};
	D3D11_INPUT_ELEMENT_DESC el_desc[5] = {
		el("POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0),
		el("COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, od, 0),
		el("COLOR", 1, DXGI_FORMAT_B8G8R8A8_UNORM, os, 4),
		el("TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, ot[0], 8),
		el("TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, ot[1] >= 0 ? ot[1] : ot[0], 8),
	};
	HRESULT hr = g.dev->CreateInputLayout(el_desc, 5, r.vs_codice.data(), r.vs_codice.size(), &esito.first);
	if (FAILED(hr))
		log_una_volta(("lay" + std::to_string(fvf)).c_str(), "input layout per %lX non creato (0x%08lX)", fvf, hr);
	esito.second = o;
	r.layout[fvf] = esito;
	return esito;
}

D3D11_BLEND fattore_blend(DWORD v, bool alfa)
{
	if (v < 1 || v > 11)
		return D3D11_BLEND_ONE;
	if (alfa) { // i fattori di colore non valgono per l'alfa in Direct3D 11
		if (v == 3) v = 5;
		else if (v == 4) v = 6;
		else if (v == 9) v = 7;
		else if (v == 10) v = 8;
	}
	return static_cast<D3D11_BLEND>(v);
}

// strato degli effetti (vedi SecondaImmagine): blend che ci si possono rifare (normale, somma, opaco)
bool blend_da_strato(bool acceso, DWORD src, DWORD dst)
{
	if (!acceso)
		return true;
	bool copre = dst == D3DBLEND_INVSRCALPHA && (src == D3DBLEND_SRCALPHA || src == D3DBLEND_ONE);
	bool somma = (dst == D3DBLEND_ONE || dst == D3DBLEND_DESTALPHA) &&
		(src == D3DBLEND_SRCALPHA || src == D3DBLEND_ONE || src == D3DBLEND_SRCCOLOR || src == D3DBLEND_INVDESTCOLOR);
	return copre || somma || (src == D3DBLEND_ONE && dst == D3DBLEND_ZERO);
}

// effetto = il disegno va solo nello strato degli effetti (niente nella scena e nella seconda immagine)
ID3D11BlendState* stato_blend(bool acceso, DWORD src, DWORD dst, UINT8 maschera, bool effetto = false)
{
	if (src == 12) { src = 5; dst = 6; }      // D3DBLEND_BOTHSRCALPHA
	else if (src == 13) { src = 6; dst = 5; } // D3DBLEND_BOTHINVSRCALPHA
	uint32_t chiave = (acceso ? 1u : 0u) | ((src & 31) << 1) | ((dst & 31) << 6) | (static_cast<uint32_t>(maschera) << 11) | (effetto ? 1u << 19 : 0u);
	auto it = r.blend.find(chiave);
	if (it != r.blend.end())
		return it->second;
	D3D11_BLEND_DESC d = {};
	auto& t = d.RenderTarget[0];
	t.BlendEnable = acceso;
	t.SrcBlend = fattore_blend(src, false);
	t.DestBlend = fattore_blend(dst, false);
	t.BlendOp = D3D11_BLEND_OP_ADD;
	t.SrcBlendAlpha = fattore_blend(src, true);
	t.DestBlendAlpha = fattore_blend(dst, true);
	t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
	t.RenderTargetWriteMask = maschera;
	// seconda immagine delle luci (profondita' e tipo del pixel): lo shader manda alfa 0 (lascia) o 1 (sovrascrivi)
	d.IndependentBlendEnable = TRUE;
	auto& t1 = d.RenderTarget[1];
	t1.BlendEnable = TRUE;
	t1.SrcBlend = t1.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
	t1.DestBlend = t1.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	t1.BlendOp = t1.BlendOpAlpha = D3D11_BLEND_OP_ADD;
	t1.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	// strato degli effetti: rgb = luce dell'effetto, alfa = quanto copre la scena. Un disegno normale toglie gli effetti
	// che copre (alfa dello shader)
	auto& t2 = d.RenderTarget[2];
	t2.BlendEnable = TRUE;
	t2.BlendOp = t2.BlendOpAlpha = D3D11_BLEND_OP_ADD;
	t2.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	t2.SrcBlend = t2.SrcBlendAlpha = D3D11_BLEND_ZERO;
	t2.DestBlend = t2.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	if (effetto) {
		t.RenderTargetWriteMask = t1.RenderTargetWriteMask = 0;
		bool copre = !acceso || dst == D3DBLEND_INVSRCALPHA || dst == D3DBLEND_ZERO;
		t2.SrcBlend = acceso ? fattore_blend(src, false) : D3D11_BLEND_ONE;
		t2.DestBlend = !acceso ? D3D11_BLEND_ZERO : dst == D3DBLEND_DESTALPHA ? D3D11_BLEND_ONE : fattore_blend(dst, false);
		t2.SrcBlendAlpha = copre ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
		t2.DestBlendAlpha = copre ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_ONE;
	}
	ID3D11BlendState* s = nullptr;
	g.dev->CreateBlendState(&d, &s);
	if (s)
		r.blend[chiave] = s;
	return s;
}

ID3D11DepthStencilState* stato_zeta(bool acceso, bool scrive, DWORD funzione)
{
	if (funzione < 1 || funzione > 8)
		funzione = 4;
	uint32_t chiave = (acceso ? 1u : 0u) | (scrive ? 2u : 0u) | (funzione << 2);
	auto it = r.zeta.find(chiave);
	if (it != r.zeta.end())
		return it->second;
	D3D11_DEPTH_STENCIL_DESC d = {};
	d.DepthEnable = acceso;
	d.DepthWriteMask = scrive ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
	d.DepthFunc = static_cast<D3D11_COMPARISON_FUNC>(funzione);
	ID3D11DepthStencilState* s = nullptr;
	g.dev->CreateDepthStencilState(&d, &s);
	if (s)
		r.zeta[chiave] = s;
	return s;
}

ID3D11RasterizerState* stato_raster(DWORD cull, DWORD riempimento)
{
	uint32_t chiave = (cull & 3) | ((riempimento & 3) << 2);
	auto it = r.raster.find(chiave);
	if (it != r.raster.end())
		return it->second;
	D3D11_RASTERIZER_DESC d = {};
	d.FillMode = riempimento == 2 ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
	// D3DCULL_CW toglie i triangoli in senso orario (in Direct3D 11, con FrontCounterClockwise = FALSE, quelli
	// "davanti"); D3DCULL_CCW quelli antiorari
	d.CullMode = cull == 2 ? D3D11_CULL_FRONT : cull == 3 ? D3D11_CULL_BACK : D3D11_CULL_NONE;
	d.FrontCounterClockwise = FALSE;
	d.DepthClipEnable = FALSE; // Direct3D 7 non taglia i vertici gia' proiettati fuori da 0..1
	d.ScissorEnable = TRUE;
	ID3D11RasterizerState* s = nullptr;
	g.dev->CreateRasterizerState(&d, &s);
	if (s)
		r.raster[chiave] = s;
	return s;
}

ID3D11SamplerState* stato_campionatore(DWORD u, DWORD v, DWORD mag, DWORD min)
{
	if (u < 1 || u > 4) u = 1;
	if (v < 1 || v > 4) v = 1;
	bool mag_lin = mag >= 2, min_lin = min >= 2;
	uint32_t chiave = u | (v << 3) | (mag_lin ? 64u : 0u) | (min_lin ? 128u : 0u);
	auto it = r.campionatori.find(chiave);
	if (it != r.campionatori.end())
		return it->second;
	D3D11_SAMPLER_DESC d = {};
	d.Filter = mag_lin && min_lin ? D3D11_FILTER_MIN_MAG_MIP_LINEAR
		: min_lin ? D3D11_FILTER_MIN_LINEAR_MAG_MIP_POINT
		: mag_lin ? D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_POINT;
	d.AddressU = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(u);
	d.AddressV = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(v);
	d.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	d.ComparisonFunc = D3D11_COMPARISON_NEVER;
	d.MaxLOD = FLT_MAX;
	ID3D11SamplerState* s = nullptr;
	g.dev->CreateSamplerState(&d, &s);
	if (s)
		r.campionatori[chiave] = s;
	return s;
}

void descrizione_dispositivo(D3DDEVICEDESC7& d, REFCLSID tipo)
{
	memset(&d, 0, sizeof(d));
	d.dwDevCaps = D3DDEVCAPS_FLOATTLVERTEX | D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY |
		D3DDEVCAPS_TEXTURESYSTEMMEMORY | D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX |
		D3DDEVCAPS_CANRENDERAFTERFLIP | D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX |
		D3DDEVCAPS_CANBLTSYSTONONLOCAL | D3DDEVCAPS_TLVERTEXVIDEOMEMORY;
	if (tipo != IID_RGB)
		d.dwDevCaps |= D3DDEVCAPS_HWRASTERIZATION;
	if (tipo == IID_TNL)
		d.dwDevCaps |= D3DDEVCAPS_HWTRANSFORMANDLIGHT;
	for (D3DPRIMCAPS* p : { &d.dpcLineCaps, &d.dpcTriCaps }) {
		p->dwSize = sizeof(D3DPRIMCAPS);
		p->dwMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW;
		p->dwRasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX |
			D3DPRASTERCAPS_SUBPIXEL;
		p->dwZCmpCaps = 0xFF;
		p->dwSrcBlendCaps = 0x1FFF;
		p->dwDestBlendCaps = 0x1FFF;
		p->dwAlphaCmpCaps = 0xFF;
		p->dwShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB |
			D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;
		p->dwTextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_TRANSPARENCY |
			D3DPTEXTURECAPS_BORDER;
		p->dwTextureFilterCaps = D3DPTFILTERCAPS_NEAREST | D3DPTFILTERCAPS_LINEAR | D3DPTFILTERCAPS_MIPNEAREST |
			D3DPTFILTERCAPS_MIPLINEAR | D3DPTFILTERCAPS_LINEARMIPNEAREST | D3DPTFILTERCAPS_LINEARMIPLINEAR |
			D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MIPFPOINT |
			D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
		p->dwTextureBlendCaps = 0xFF;
		p->dwTextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP |
			D3DPTADDRESSCAPS_BORDER | D3DPTADDRESSCAPS_INDEPENDENTUV;
	}
	d.dwDeviceRenderBitDepth = DDBD_16 | DDBD_32;
	d.dwDeviceZBufferBitDepth = DDBD_16 | DDBD_24 | DDBD_32;
	d.dwMinTextureWidth = d.dwMinTextureHeight = 1;
	d.dwMaxTextureWidth = d.dwMaxTextureHeight = 8192;
	d.dwMaxTextureRepeat = 8192;
	d.dwMaxTextureAspectRatio = 8192;
	d.dwMaxAnisotropy = 16;
	d.dvGuardBandLeft = -32768.0f;
	d.dvGuardBandTop = -32768.0f;
	d.dvGuardBandRight = 32767.0f;
	d.dvGuardBandBottom = 32767.0f;
	d.dwFVFCaps = 8;
	d.dwTextureOpCaps = 0x00FFFFFF;
	d.wMaxTextureBlendStages = 8;
	d.wMaxSimultaneousTextures = 8;
	d.dwMaxActiveLights = 8;
	d.dvMaxVertexW = 1e10f;
	d.deviceGUID = tipo;
	d.wMaxUserClipPlanes = 6;
	d.dwVertexProcessingCaps = D3DVTXPCAPS_TEXGEN | D3DVTXPCAPS_MATERIALSOURCE7 | D3DVTXPCAPS_VERTEXFOG |
		D3DVTXPCAPS_DIRECTIONALLIGHTS | D3DVTXPCAPS_POSITIONALLIGHTS | D3DVTXPCAPS_LOCALVIEWER;
}

} // namespace

// --- IDirect3DDevice7 ---------------------------------------------------------------------------------------------------

namespace { struct VoceCampo; }
class Dispositivo : public IDirect3DDevice7 {
public:
	Dispositivo(Direct3D* d3d, Superficie* bersaglio);
	const VoceCampo* disegna_campo(const VoceCampo*, const VoceCampo*);

	PNT_IUNKNOWN
	STDMETHOD(GetCaps)(LPD3DDEVICEDESC7) override;
	STDMETHOD(EnumTextureFormats)(LPD3DENUMPIXELFORMATSCALLBACK, LPVOID) override;
	STDMETHOD(BeginScene)() override;
	STDMETHOD(EndScene)() override;
	STDMETHOD(GetDirect3D)(LPDIRECT3D7*) override;
	STDMETHOD(SetRenderTarget)(LPDIRECTDRAWSURFACE7, DWORD) override;
	STDMETHOD(GetRenderTarget)(LPDIRECTDRAWSURFACE7*) override;
	STDMETHOD(Clear)(DWORD, LPD3DRECT, DWORD, D3DCOLOR, D3DVALUE, DWORD) override;
	STDMETHOD(SetTransform)(D3DTRANSFORMSTATETYPE, LPD3DMATRIX) override;
	STDMETHOD(GetTransform)(D3DTRANSFORMSTATETYPE, LPD3DMATRIX) override;
	STDMETHOD(SetViewport)(LPD3DVIEWPORT7) override;
	STDMETHOD(MultiplyTransform)(D3DTRANSFORMSTATETYPE, LPD3DMATRIX) override;
	STDMETHOD(GetViewport)(LPD3DVIEWPORT7) override;
	STDMETHOD(SetMaterial)(LPD3DMATERIAL7) override;
	STDMETHOD(GetMaterial)(LPD3DMATERIAL7) override;
	STDMETHOD(SetLight)(DWORD, LPD3DLIGHT7) override;
	STDMETHOD(GetLight)(DWORD, LPD3DLIGHT7) override;
	STDMETHOD(SetRenderState)(D3DRENDERSTATETYPE, DWORD) override;
	STDMETHOD(GetRenderState)(D3DRENDERSTATETYPE, LPDWORD) override;
	STDMETHOD(BeginStateBlock)() override;
	STDMETHOD(EndStateBlock)(LPDWORD) override;
	STDMETHOD(PreLoad)(LPDIRECTDRAWSURFACE7) override;
	STDMETHOD(DrawPrimitive)(D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, DWORD) override;
	STDMETHOD(DrawIndexedPrimitive)(D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, LPWORD, DWORD, DWORD) override;
	STDMETHOD(SetClipStatus)(LPD3DCLIPSTATUS) override;
	STDMETHOD(GetClipStatus)(LPD3DCLIPSTATUS) override;
	STDMETHOD(DrawPrimitiveStrided)(D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, DWORD) override;
	STDMETHOD(DrawIndexedPrimitiveStrided)(D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, LPWORD, DWORD, DWORD) override;
	STDMETHOD(DrawPrimitiveVB)(D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, DWORD) override;
	STDMETHOD(DrawIndexedPrimitiveVB)(D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, LPWORD, DWORD, DWORD) override;
	STDMETHOD(ComputeSphereVisibility)(LPD3DVECTOR, LPD3DVALUE, DWORD, DWORD, LPDWORD) override;
	STDMETHOD(GetTexture)(DWORD, LPDIRECTDRAWSURFACE7*) override;
	STDMETHOD(SetTexture)(DWORD, LPDIRECTDRAWSURFACE7) override;
	STDMETHOD(GetTextureStageState)(DWORD, D3DTEXTURESTAGESTATETYPE, LPDWORD) override;
	STDMETHOD(SetTextureStageState)(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) override;
	STDMETHOD(ValidateDevice)(LPDWORD) override;
	STDMETHOD(ApplyStateBlock)(DWORD) override;
	STDMETHOD(CaptureStateBlock)(DWORD) override;
	STDMETHOD(DeleteStateBlock)(DWORD) override;
	STDMETHOD(CreateStateBlock)(D3DSTATEBLOCKTYPE, LPDWORD) override;
	STDMETHOD(Load)(LPDIRECTDRAWSURFACE7, LPPOINT, LPDIRECTDRAWSURFACE7, LPRECT, DWORD) override;
	STDMETHOD(LightEnable)(DWORD, BOOL) override;
	STDMETHOD(GetLightEnable)(DWORD, BOOL*) override;
	STDMETHOD(SetClipPlane)(DWORD, D3DVALUE*) override;
	STDMETHOD(GetClipPlane)(DWORD, D3DVALUE*) override;
	STDMETHOD(GetInfo)(DWORD, LPVOID, DWORD) override;

private:
	volatile LONG rif = 1;
	Direct3D* d3d;
	Superficie* bersaglio;
	Superficie* texture[8] = {};
	Superficie* seconda_campo = nullptr;
	DWORD rs[256] = {};
	DWORD tss[8][32] = {};
	D3DVIEWPORT7 vista = {};

	// quello che e' gia' impostato nel contesto (per non ripeterlo)
	ID3D11RenderTargetView* a_rtv = nullptr;
	ID3D11RenderTargetView* a_rt1 = nullptr;
	DWORD tipo_ora = 0; // tipo di primitiva del disegno in corso
	DWORD n_ora = 0;    // vertici del disegno in corso
	int ritto_ora = 0;  // rettangolo rivolto alla telecamera (sprite): i 4 vertici alla stessa profondita'
	int alone_ora = 0;
	int luce_propria_ora = 0; // 1 = disegno di un effetto (fiamme, magie): non si illumina  // alone dei fuochi di Gravity: 0 = no, altrimenti 1 + percentuale della voce "Fire halo"
	DWORD fvf_ora = 0; // formato dei vertici del disegno in corso (DrawPrimitive) // seconda immagine delle luci legata (o nullptr)
	ID3D11DepthStencilView* a_dsv = nullptr;
	ID3D11BlendState* a_blend = nullptr;
	ID3D11DepthStencilState* a_zeta = nullptr;
	ID3D11RasterizerState* a_raster = nullptr;
	ID3D11SamplerState* a_camp[2] = {};
	ID3D11ShaderResourceView* a_srv[2] = {};
	ID3D11PixelShader* a_ps = nullptr;
	ID3D11InputLayout* a_layout = nullptr;
	D3D11_PRIMITIVE_TOPOLOGY a_topologia = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
	RECT a_forbice = { -1, -1, -1, -1 };
	Parametri a_par = {};
	bool par_valido = false;
	bool fissi = false; // shader dei vertici, buffer delle costanti, slot dei mancanti
	unsigned generazione = 0; // g.generazione quando gli stati qui sopra erano giusti

	void dimentica() // dopo che qualcun altro ha cambiato il contesto
	{
		a_rtv = nullptr; a_rt1 = nullptr; a_dsv = nullptr; a_blend = nullptr; a_zeta = nullptr; a_raster = nullptr;
		a_camp[0] = a_camp[1] = nullptr; a_srv[0] = a_srv[1] = nullptr; a_ps = nullptr; a_layout = nullptr;
		a_topologia = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED; a_forbice = { -1, -1, -1, -1 }; par_valido = false;
		fissi = false;
	}
	bool prepara_bersaglio();
	void diario_mondo(const void* v, DWORD n, UINT passo); // fase 3a, solo con luci_diario
	void diario_stesi(const void* v, DWORD n, UINT passo); // luci_diario = 2
	void forbice(const RECT& f);
	bool prepara_disegno();
	bool invia_primitiva(D3DPRIMITIVETYPE tipo, DWORD fvf, LPVOID v, DWORD n);
	bool carica_vertici(const void* dati, UINT byte, UINT& offset);
};

// --- Misura dei tempi ([motore] luci_diario = 5 in projectnt_diagnosi.ini) ------------------------------------------------
// Ogni 5 s nel log: CPU (fotogramma, dentro DrawPrimitive, ombre, passata delle luci) e GPU (scena del client, mappe
// delle ombre, passata delle luci + strato), con le query di D3D11 (4 fotogrammi di ritardo, niente attese).
struct Misura {
	bool attiva = false;
	double freq = 0;
	double draw = 0, ombre = 0, luci = 0, fot = 0, t_prima = 0;
	double componi = 0, present = 0, t0 = 0, t1 = 0; // presenta_su: dall'inizio a Present, dentro Present
	unsigned n_fot = 0, n_draw = 0;
	static const int N = 4;
	ID3D11Query* disj[N] = {};
	ID3D11Query* ts[N][4] = {}; // 0 inizio fotogramma, 1 prima delle ombre, 2 dopo le ombre, 3 prima di Present
	bool usata[N] = {}, segnato[N][4] = {};
	int cur = 0;
	double g_scena = 0, g_ombre = 0, g_luci = 0, g_fot = 0;
	unsigned g_n = 0;
	DWORD log = 0;
} g_mis;

double ora_s()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<double>(t.QuadPart) / g_mis.freq;
}

struct Cronometro {
	double* acc;
	double t0;
	explicit Cronometro(double* a) : acc(g_mis.attiva ? a : nullptr), t0(acc ? ora_s() : 0) {}
	~Cronometro() { if (acc) *acc += ora_s() - t0; }
};

void mis_ts(int k)
{
	if (g_mis.attiva && g_mis.ts[g_mis.cur][k]) {
		g.ctx->End(g_mis.ts[g_mis.cur][k]);
		g_mis.segnato[g_mis.cur][k] = true;
	}
}

void misura_punto(int k)
{
	if (!g_mis.attiva)
		return;
	double t = ora_s();
	if (k == 0)
		g_mis.t0 = t;
	else if (g_mis.t1 > 0) {
		g_mis.present += t - g_mis.t1;
		g_mis.t1 = 0;
	}
}

void misura_presenta()
{
	Misura& m = g_mis;
	bool vuole = motore_luci_diario_livello() == 5;
	if (vuole && !m.attiva) {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		m = Misura();
		m.freq = static_cast<double>(f.QuadPart);
		D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
		bool ok = true;
		for (int i = 0; i < Misura::N; ++i) {
			ok = ok && SUCCEEDED(g.dev->CreateQuery(&qd, &m.disj[i]));
			D3D11_QUERY_DESC qt = { D3D11_QUERY_TIMESTAMP, 0 };
			for (int k = 0; k < 4; ++k)
				ok = ok && SUCCEEDED(g.dev->CreateQuery(&qt, &m.ts[i][k]));
		}
		m.attiva = true;
		m.t_prima = ora_s();
		m.log = GetTickCount();
		g.ctx->Begin(m.disj[0]);
		mis_ts(0);
		pnt_log("misura: accesa (query %s)", ok ? "ok" : "non create");
		return;
	}
	if (!m.attiva)
		return;
	if (!vuole) {
		for (int i = 0; i < Misura::N; ++i) {
			if (m.disj[i]) m.disj[i]->Release();
			for (int k = 0; k < 4; ++k)
				if (m.ts[i][k]) m.ts[i][k]->Release();
		}
		m = Misura();
		pnt_log("misura: spenta");
		return;
	}
	mis_ts(3);
	m.t1 = ora_s();
	if (m.t0 > 0) m.componi += m.t1 - m.t0;
	g.ctx->End(m.disj[m.cur]);
	m.usata[m.cur] = true;
	double t = ora_s();
	m.fot += t - m.t_prima;
	m.t_prima = t;
	++m.n_fot;
	// risultati del fotogramma piu' vecchio
	int vecchio = (m.cur + 1) % Misura::N;
	if (m.usata[vecchio]) {
		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
		UINT64 v[4];
		bool pronti = g.ctx->GetData(m.disj[vecchio], &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
		for (int k = 0; k < 4 && pronti; ++k)
			pronti = m.segnato[vecchio][k] &&
				g.ctx->GetData(m.ts[vecchio][k], &v[k], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
		if (pronti && !dj.Disjoint && dj.Frequency) {
			double f = 1000.0 / static_cast<double>(dj.Frequency);
			m.g_scena += (v[1] - v[0]) * f;
			m.g_ombre += (v[2] - v[1]) * f;
			m.g_luci += (v[3] - v[2]) * f;
			m.g_fot += (v[3] - v[0]) * f;
			++m.g_n;
		}
		m.usata[vecchio] = false;
	}
	m.cur = vecchio;
	for (int k = 0; k < 4; ++k)
		m.segnato[m.cur][k] = false;
	g.ctx->Begin(m.disj[m.cur]);
	mis_ts(0);
	if (GetTickCount() - m.log >= 5000 && m.n_fot) {
		double n = m.n_fot, gn = m.g_n ? m.g_n : 1;
		pnt_log("misura: %.0f FPS | CPU ms per fotogramma: totale %.2f, DrawPrimitive %.2f (%u disegni), ombre %.2f, "
			"luci %.2f, composizione %.2f, dentro Present %.2f, resto (client) %.2f | GPU ms: scena %.2f, ombre %.2f, "
			"luci e strato %.2f, totale %.2f (vsync %d)",
			n / m.fot, m.fot * 1000 / n, m.draw * 1000 / n, static_cast<unsigned>(m.n_draw / n), m.ombre * 1000 / n,
			m.luci * 1000 / n, m.componi * 1000 / n, m.present * 1000 / n,
			(m.fot - m.draw - m.componi - m.present) * 1000 / n, m.g_scena / gn, m.g_ombre / gn, m.g_luci / gn,
			m.g_fot / gn, g.vsync);
		m.draw = m.ombre = m.luci = m.fot = m.componi = m.present = 0;
		m.n_fot = m.n_draw = 0;
		m.g_scena = m.g_ombre = m.g_luci = m.g_fot = 0;
		m.g_n = 0;
		m.log = GetTickCount();
	}
}

// Lo strato delle cose nostre sopra il fotogramma, nella catena di presentazione (motore_strato.cpp)
void disegna_strato(ID3D11RenderTargetView* rtv, UINT w, UINT h, ID3D11ShaderResourceView* srv, const RECT& forbice)
{
	++g.generazione;
	g.ctx->OMSetRenderTargets(1, &rtv, nullptr);
	D3D11_VIEWPORT v = { 0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1 };
	g.ctx->RSSetViewports(1, &v);
	D3D11_RECT f = forbice;
	g.ctx->RSSetScissorRects(1, &f);
	g.ctx->RSSetState(stato_raster(D3DCULL_NONE, D3DFILL_SOLID));
	float zero[4] = {};
	g.ctx->OMSetBlendState(stato_blend(true, D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, D3D11_COLOR_WRITE_ENABLE_ALL), zero,
		0xFFFFFFFF);
	g.ctx->OMSetDepthStencilState(stato_zeta(false, false, D3DCMP_ALWAYS), 0);
	g.ctx->IASetInputLayout(nullptr);
	g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	g.ctx->VSSetShader(r.vs_strato, nullptr, 0);
	g.ctx->PSSetShader(r.ps_strato, nullptr, 0);
	g.ctx->PSSetShaderResources(2, 1, &srv);
	g.ctx->Draw(3, 0);
	ID3D11ShaderResourceView* niente = nullptr;
	g.ctx->PSSetShaderResources(2, 1, &niente);
	g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
}

// --- Passata finale delle luci (fase 1 del motore di luci, tools/projectnt/client/note_luci.md) ------------------------
// Mentre il client disegna, accanto al colore il motore scrive per ogni pixel la profondita' dalla telecamera e il tipo
// (0 = niente luce: interfaccia, effetti, cielo; 1 = terreno; 2 = modelli e sprite) in una seconda immagine (R32G32).
// Alla presentazione un solo shader (ps_luci) ricava la posizione nel mondo di ogni pixel e ci mette le luci vicine.
// I pixel scritti senza Direct3D (copie, memoria) diventano tipo 0 (luci_segna_2d).
struct SecondaImmagine {
	ID3D11Texture2D* tex = nullptr;
	ID3D11RenderTargetView* rtv = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
	// strato degli effetti (magie, fiamme): la passata delle luci li mette sopra la scena gia' illuminata
	ID3D11Texture2D* tex_eff = nullptr;
	ID3D11RenderTargetView* rtv_eff = nullptr;
	ID3D11ShaderResourceView* srv_eff = nullptr;
	UINT w = 0, h = 0;
	Superficie* bersaglio = nullptr; // il fotogramma del gioco (bersaglio con lo z-buffer)
	bool scritta = false;            // qualcosa e' stato disegnato con la seconda immagine in questo fotogramma
};
SecondaImmagine si2;
unsigned g_diag_fot = 0; // disegni con la seconda immagine nel fotogramma in corso
unsigned g_diag_2d = 0, g_diag_2d_px = 0, g_diag_disegni = 0, g_diag_clear = 0; // diario della passata
bool g_passata = false; // luci accese e telecamera letta in questo fotogramma (BeginScene)

void si2_libera()
{
	if (si2.srv) si2.srv->Release();
	if (si2.rtv) si2.rtv->Release();
	if (si2.tex) si2.tex->Release();
	if (si2.srv_eff) si2.srv_eff->Release();
	if (si2.rtv_eff) si2.rtv_eff->Release();
	if (si2.tex_eff) si2.tex_eff->Release();
	si2 = SecondaImmagine();
}

void si2_svuota()
{
	float zero[4] = {};
	g.ctx->ClearRenderTargetView(si2.rtv, zero);
	g.ctx->ClearRenderTargetView(si2.rtv_eff, zero);
}

ID3D11RenderTargetView* si2_per(Superficie* b)
{
	if (si2.tex == nullptr || si2.w != b->larghezza || si2.h != b->altezza) {
		si2_libera();
		D3D11_TEXTURE2D_DESC d = {};
		d.Width = b->larghezza;
		d.Height = b->altezza;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = DXGI_FORMAT_R32G32_FLOAT;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_DEFAULT;
		d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		if (FAILED(g.dev->CreateTexture2D(&d, nullptr, &si2.tex))) {
			log_una_volta("si2", "seconda immagine delle luci non creata");
			si2_libera();
			return nullptr;
		}
		g.dev->CreateRenderTargetView(si2.tex, nullptr, &si2.rtv);
		g.dev->CreateShaderResourceView(si2.tex, nullptr, &si2.srv);
		d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		if (SUCCEEDED(g.dev->CreateTexture2D(&d, nullptr, &si2.tex_eff))) {
			g.dev->CreateRenderTargetView(si2.tex_eff, nullptr, &si2.rtv_eff);
			g.dev->CreateShaderResourceView(si2.tex_eff, nullptr, &si2.srv_eff);
		}
		if (!si2.rtv || !si2.srv || !si2.rtv_eff || !si2.srv_eff) {
			si2_libera();
			return nullptr;
		}
		si2_svuota();
		si2.w = b->larghezza;
		si2.h = b->altezza;
		pnt_log("luci: seconda immagine %ux%u", si2.w, si2.h);
	}
	si2.bersaglio = b;
	return si2.rtv;
}

// Fase 2: la passata si fa appena finisce il mondo, al primo disegno dell'interfaccia (rhw fuori dal mondo) o al primo
// pezzo 2D piccolo, cosi' le finestre e la chat restano come sono e sotto quelle trasparenti si vede il mondo gia'
// illuminato (o notturno). Se il fotogramma non ha interfaccia, la passata resta alla presentazione (luci_passata).
bool g_fatta = false;      // passata gia' fatta in questo fotogramma
bool g_mondo_visto = false; // disegnato almeno un pezzo del mondo in questo fotogramma
Mondo g_mondo;             // caricato in BeginScene
unsigned g_diag_prima = 0, g_diag_dopo = 0; // passate prima dell'interfaccia; disegni del mondo arrivati dopo
struct CopiaFotogramma {
	ID3D11Texture2D* tex = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
	D3D11_TEXTURE2D_DESC d = {};
} g_copia;

// Ombre del sole: i modelli del mondo (opachi, liste di triangoli) si ricordano nel mondo per tutta la mappa. Il client
// disegna solo quelli inquadrati: un edificio appena fuori dallo schermo deve far ombra lo stesso (Simone, 09/12/2026:
// le ombre sparivano girando la telecamera). Ogni 6 fotogrammi i triangoli dei modelli si riportano nel mondo (CPU) e
// quelli nuovi (chiave = vertici arrotondati a mezza unita') si aggiungono, divisi per texture (alpha test).
struct VOmbra { float x, y, z, u, v; float o = -1.0f; }; // o: oggetto dell'RSW (ombre_modelli.hpp), -1 = altro
static_assert(sizeof(VOmbra) == OMBRE_FLOAT * sizeof(float), "VOmbra come i vertici di ombre_modelli");
struct GruppoOmbra {
	ID3D11ShaderResourceView* srv = nullptr;
	ID3D11SamplerState* camp = nullptr;
	float rif = 0;
	std::vector<VOmbra> v;
	UINT inizio = 0; // nel buffer della GPU
	bool solo_fuochi = false; // terreno: fa ombra solo alle luci dei fuochi (il sole lo scurisce gia' Gravity)
};
std::map<std::tuple<void*, void*, float>, GruppoOmbra> g_ombra_gruppi;
std::unordered_set<uint64_t> g_ombra_visti;
size_t g_ombra_totale = 0;
bool g_ombra_sporco = false;
int g_ombra_mappa = -1;
unsigned g_ombra_fot = 0;     // fotogrammi (ogni 6 si raccoglie)
bool g_ombra_raccogli = false; // si raccoglie in questo fotogramma
unsigned g_diag_ombra_v = 0, g_diag_ombra_lotti = 0, g_diag_ombra_fot = 0;
const size_t OMBRE_MAX_V = (16u << 20) / sizeof(VOmbra);

void ombre_dimentica()
{
	for (auto& [k, gr] : g_ombra_gruppi)
		if (gr.srv) gr.srv->Release();
	g_ombra_gruppi.clear();
	g_ombra_visti.clear();
	g_ombra_totale = 0;
	g_ombra_sporco = true;
}

// [motore] luci_diario = 4: ogni 20 s i triangoli dei modelli raccolti in projectnt_ombre_visti.bin nel client
// (float x, y, z, u, v per vertice), per confrontarli con i modelli letti dall'RSW (fase 4c, studio)
void ombre_scarica()
{
	static DWORD ultimo = 0;
	if (motore_luci_diario_livello() != 4 || GetTickCount() - ultimo < 20000)
		return;
	ultimo = GetTickCount();
	FILE* f = nullptr;
	if (fopen_s(&f, "projectnt_ombre_visti.bin", "wb") != 0 || !f)
		return;
	uint32_t n = 0;
	for (auto& [k, gr] : g_ombra_gruppi)
		n += static_cast<uint32_t>(gr.v.size());
	fwrite(&n, 4, 1, f);
	for (auto& [k, gr] : g_ombra_gruppi)
		fwrite(gr.v.data(), sizeof(VOmbra), gr.v.size(), f);
	fclose(f);
	pnt_log("ombre: %u vertici dei modelli scritti in projectnt_ombre_visti.bin", n);
}

// Fase 4c: modelli di tutta la mappa letti dall'RSW e dai file .rsm (ombre_modelli.cpp) all'apertura della mappa.
// Se la mappa non si legge (RSW non 2.1, modelli RSM 2.x) resta la raccolta dei modelli inquadrati (4a).
std::mutex g_om_mutex;
OmbreModelli g_om_nuovi;
int g_om_nuovi_mappa = -1;
bool g_om_pronti = false;
bool g_ombra_rsw = false; // modelli di questa mappa dall'RSW: niente raccolta
ID3D11SamplerState* g_om_camp = nullptr;

// motore_luci.cpp, all'apertura dell'RSW (nel thread del gioco, durante il caricamento della mappa)
void motore_ombre_rsw(const void* dati, size_t n, int mappa)
{
	OmbreModelli m;
	DWORD t0 = GetTickCount();
	bool ok = ombre_modelli_da_rsw_sicuro(static_cast<const uint8_t*>(dati), n, m);
	size_t vert = m.opachi.size() / OMBRE_FLOAT, trasp = 0;
	for (auto& v : m.v)
		trasp += v.size() / OMBRE_FLOAT;
	pnt_log("ombre: modelli dall'RSW %s: %d modelli (%d non letti), %d istanze, %u vertici (%u con trasparenza), "
		"%u texture; terreno %d celle, %u vertici; %u ms", m.modelli_ok ? "letti" : "non letti", m.modelli,
		m.modelli_falliti, m.istanze, static_cast<unsigned>(vert + trasp), static_cast<unsigned>(trasp),
		static_cast<unsigned>(m.tex.size()), m.celle, static_cast<unsigned>(m.terreno.size() / OMBRE_FLOAT),
		static_cast<unsigned>(GetTickCount() - t0));
	std::lock_guard<std::mutex> l(g_om_mutex);
	g_om_nuovi_mappa = mappa;
	// modelli RSM 2.x (mappe piu' nuove) non ancora letti: quelli letti si usano lo stesso, gli altri si raccolgono
	// quando si vedono (4a)
	g_om_pronti = ok && (m.istanze > 0 || !m.terreno.empty());
	if (g_om_pronti)
		g_om_nuovi = std::move(m);
	else
		g_om_nuovi = OmbreModelli();
}

// gruppi delle ombre dai modelli letti (texture A8 con la sola trasparenza)
void ombre_da_rsw(OmbreModelli& m)
{
	if (!g_om_camp) {
		D3D11_SAMPLER_DESC sd = {};
		sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
		sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
		sd.MaxLOD = D3D11_FLOAT32_MAX;
		g.dev->CreateSamplerState(&sd, &g_om_camp);
	}
	auto aggiungi = [&](ID3D11ShaderResourceView* srv, ID3D11SamplerState* camp, float rif, const std::vector<float>& v) {
		size_t nv = (std::min)(v.size() / OMBRE_FLOAT, (OMBRE_MAX_V - g_ombra_totale) / 3 * 3);
		if (nv == 0) {
			if (srv) srv->Release();
			return;
		}
		auto& gr = g_ombra_gruppi[std::make_tuple(static_cast<void*>(srv), static_cast<void*>(camp), rif)];
		gr.srv = srv; // il riferimento della creazione: lo rilascia ombre_dimentica
		gr.camp = camp;
		gr.rif = rif;
		gr.v.resize(nv);
		memcpy(gr.v.data(), v.data(), nv * sizeof(VOmbra));
		g_ombra_totale += nv;
	};
	aggiungi(nullptr, nullptr, 0.0f, m.opachi);
	// terreno: gruppo a parte (chiave con rif -1, nessuna texture), solo per i fuochi
	if (!m.terreno.empty()) {
		aggiungi(nullptr, nullptr, -1.0f, m.terreno);
		auto it = g_ombra_gruppi.find(std::make_tuple(static_cast<void*>(nullptr), static_cast<void*>(nullptr), -1.0f));
		if (it != g_ombra_gruppi.end())
			it->second.solo_fuochi = true;
	}
	for (size_t i = 0; i < m.tex.size(); ++i) {
		const OmbreModelliTex& t = m.tex[i];
		if (t.alfa.empty() || m.v[i].empty() || !g_om_camp)
			continue;
		D3D11_TEXTURE2D_DESC td = {};
		td.Width = t.w;
		td.Height = t.h;
		td.MipLevels = td.ArraySize = 1;
		td.Format = DXGI_FORMAT_A8_UNORM;
		td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_IMMUTABLE;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA sd = { t.alfa.data(), static_cast<UINT>(t.w), 0 };
		ID3D11Texture2D* tex = nullptr;
		ID3D11ShaderResourceView* srv = nullptr;
		if (SUCCEEDED(g.dev->CreateTexture2D(&td, &sd, &tex))) {
			g.dev->CreateShaderResourceView(tex, nullptr, &srv);
			tex->Release();
		}
		if (srv)
			aggiungi(srv, g_om_camp, 128.0f, m.v[i]);
		else
			aggiungi(nullptr, nullptr, 0.0f, m.v[i]);
	}
	g_ombra_sporco = true;
	pnt_log("ombre: %u vertici dei modelli della mappa in %u gruppi", static_cast<unsigned>(g_ombra_totale),
		static_cast<unsigned>(g_ombra_gruppi.size()));
}

// inizio di un fotogramma: si raccoglie? (cambio di mappa: si ricomincia da zero)
void ombre_fotogramma()
{
	ombre_scarica();
	int mappa = motore_luci_mappa();
	if (mappa != g_ombra_mappa) {
		g_ombra_mappa = mappa;
		ombre_dimentica();
		g_ombra_rsw = false;
	}
	if (!g_ombra_rsw) {
		OmbreModelli m;
		bool prendi = false;
		{
			std::lock_guard<std::mutex> l(g_om_mutex);
			if (g_om_pronti && g_om_nuovi_mappa == mappa) {
				m = std::move(g_om_nuovi);
				g_om_nuovi = OmbreModelli();
				g_om_pronti = false;
				prendi = true;
			}
		}
		if (prendi) {
			ombre_dimentica();
			bool completi = m.modelli_ok && m.modelli_falliti == 0;
			ombre_da_rsw(m);
			g_ombra_rsw = completi;
			if (!completi) // la raccolta riparte senza buttare i modelli letti
				g_ombra_mappa = mappa;
		}
	}
	g_ombra_raccogli = !g_ombra_rsw && (g_ombra_fot++ % 6) == 0 && g_ombra_totale < OMBRE_MAX_V;
}

void ombre_registra(const uint8_t* dati, UINT quanti, UINT passo, UINT off_tex, ID3D11ShaderResourceView* srv,
	ID3D11SamplerState* camp, float rif)
{
	const Mondo& m = g_mondo;
	GruppoOmbra* gr = nullptr;
	for (UINT i = 0; i + 3 <= quanti; i += 3) {
		VOmbra t[3];
		int32_t q[9];
		bool ok = true;
		for (int k = 0; k < 3; ++k) {
			const uint8_t* d = dati + (i + k) * passo;
			const float* f = reinterpret_cast<const float*>(d);
			if (!(f[3] > 0.0f && f[3] < 0.05f)) { ok = false; break; }
			float cz = 1.0f / f[3];
			float c0 = (f[0] - m.proiez[2]) * cz / m.proiez[0] - m.trasl[0];
			float c1 = (f[1] - m.proiez[3]) * cz / m.proiez[1] - m.trasl[1];
			float c2 = cz - m.trasl[2];
			t[k].x = c0 * m.inv[0][0] + c1 * m.inv[1][0] + c2 * m.inv[2][0];
			t[k].y = c0 * m.inv[0][1] + c1 * m.inv[1][1] + c2 * m.inv[2][1];
			t[k].z = c0 * m.inv[0][2] + c1 * m.inv[1][2] + c2 * m.inv[2][2];
			if (off_tex) {
				const float* tc = reinterpret_cast<const float*>(d + off_tex);
				t[k].u = tc[0];
				t[k].v = tc[1];
			} else
				t[k].u = t[k].v = 0;
			q[k * 3] = static_cast<int32_t>(floorf(t[k].x * 2.0f));
			q[k * 3 + 1] = static_cast<int32_t>(floorf(t[k].y * 2.0f));
			q[k * 3 + 2] = static_cast<int32_t>(floorf(t[k].z * 2.0f));
		}
		if (!ok)
			continue;
		uint64_t h = 1469598103934665603ull;
		for (int k = 0; k < 9; ++k)
			h = (h ^ static_cast<uint32_t>(q[k])) * 1099511628211ull;
		if (!g_ombra_visti.insert(h).second)
			continue;
		if (g_ombra_totale + 3 > OMBRE_MAX_V)
			return;
		if (gr == nullptr) {
			auto chiave = std::make_tuple(static_cast<void*>(srv), static_cast<void*>(camp), rif);
			auto it = g_ombra_gruppi.find(chiave);
			if (it == g_ombra_gruppi.end()) {
				it = g_ombra_gruppi.emplace(chiave, GruppoOmbra()).first;
				it->second.srv = srv;
				it->second.camp = camp;
				it->second.rif = rif;
				if (srv) srv->AddRef();
			}
			gr = &it->second;
		}
		gr->v.insert(gr->v.end(), t, t + 3);
		g_ombra_totale += 3;
		g_ombra_sporco = true;
	}
}

// mappa delle ombre (dal sole) con i modelli raccolti; false = niente ombre in questo fotogramma
// Ombre di personaggi e mostri (fase 4b): ogni sprite (corpo, testa, cappello, arma: rettangoli con la trasparenza
// rivolti alla telecamera) si raccoglie a ogni fotogramma e diventa un cartoncino in piedi, girato verso il sole e
// imperniato sui piedi: i pezzi alla stessa distanza e sovrapposti sullo schermo sono lo stesso personaggio, i piedi
// sono il punto piu' basso del gruppo. Vanno in una seconda mappa, che gli sprite non leggono.
struct SpriteOmbra {
	float p[4][3];  // angoli nel mondo
	float uv[4][2];
	float su[3];      // verso l'alto lungo lo sprite (nel mondo)
	float cx, cz;     // centro in orizzontale nel mondo
	float x0, x1;     // x sullo schermo
	float fondo;      // y piu' in basso sullo schermo
	float sy[4];      // y degli angoli sullo schermo
	ID3D11ShaderResourceView* srv;
	ID3D11SamplerState* camp;
	int gruppo;
	uintptr_t attore; // dal client (ombre_attori.cpp): l'attore che l'ha disegnato, 0 = nessuno (anche gli effetti)
	bool attore_noto; // la tabella del client c'era (agganci funzionanti)
};
std::vector<SpriteOmbra> g_sprite;
// particelle (neve, scintille): sprite con il lato piu' lungo sotto questo (le celle sono di 5). Niente ombra, luce propria
const float PARTICELLA = 3.0f;
// ombre a disco di Gravity (rettangoli stesi a terra sotto ogni personaggio): il loro centro e' il punto vero dei
// piedi. Il cartoncino dello sprite il client lo mette un po' verso la telecamera (Simone, 09/12/2026: l'ombra partiva
// sotto i piedi e girando la telecamera si spostava).
struct DiscoOmbra { float w[3]; ID3D11ShaderResourceView* srv; };
std::vector<DiscoOmbra> g_dischi;
// texture delle ombre a disco: con le ombre del sole accese i dischi non si disegnano piu' (Simone, 09/12/2026:
// "danno fastidio"). Una texture e' "disco" se in uno stesso fotogramma compare stesa a terra sotto almeno due
// personaggi della lista del client e (quasi) mai altrove: il cursore verde (uno solo) e le celle delle skill ad area
// (molte, quasi tutte lontane dai personaggi) non lo diventano.
struct StatDisco { ID3D11ShaderResourceView* srv; unsigned buoni, cattivi, ora, ora_sotto; bool disco; };
std::vector<StatDisco> g_srv_disco;
StatDisco* stat_disco(ID3D11ShaderResourceView* srv, bool crea)
{
	for (auto& x : g_srv_disco)
		if (x.srv == srv) return &x;
	if (!crea || g_srv_disco.size() >= 64)
		return nullptr;
	srv->AddRef(); // tenuta finche' vive la DLL: il puntatore non puo' passare a un'altra texture
	g_srv_disco.push_back({ srv, 0, 0, 0, 0, false });
	return &g_srv_disco.back();
}
bool e_disco(ID3D11ShaderResourceView* srv)
{
	StatDisco* x = stat_disco(srv, false);
	return x && x->disco;
}
unsigned g_diag_disco_attore = 0, g_diag_disco_altro = 0; // rettangoli stesi: di un personaggio / di altro
unsigned g_diag_sprite = 0, g_diag_sp_cand = 0, g_diag_sp_rhw = 0, g_diag_sp_tex = 0, g_diag_sp_strip = 0;

void mondo_cpu(const Mondo& m, float x, float y, float rhw, float* w)
{
	float cz = 1.0f / rhw;
	float c0 = (x - m.proiez[2]) * cz / m.proiez[0] - m.trasl[0];
	float c1 = (y - m.proiez[3]) * cz / m.proiez[1] - m.trasl[1];
	float c2 = cz - m.trasl[2];
	for (int k = 0; k < 3; ++k)
		w[k] = c0 * m.inv[0][k] + c1 * m.inv[1][k] + c2 * m.inv[2][k];
}

} // namespace motore

// Spirito di Sight o Ruwach disegnato in questo fotogramma (effetti_opacita.cpp): dallo schermo al mondo, alla luce
bool pnt_schermo_mondo(float x, float y, float rhw, float* w)
{
	using namespace motore;
	if (g_mondo.proiez[0] == 0.0f || g_mondo.proiez[1] == 0.0f || !(rhw > 0.0f))
		return false;
	mondo_cpu(g_mondo, x, y, rhw, w);
	return true;
}

bool pnt_luci_accese()
{
	return motore_d3d11_acceso() && motore_luci_attive();
}

void pnt_luce_effetto(uint16_t skill, const void* effetto, const float* pos)
{
	motore::luci_effetto(skill, effetto, pos);
}

void pnt_spirito(int effetto, const void* attore, const float* piedi, float x, float y, float rhw)
{
	using namespace motore;
	if (g_mondo.proiez[0] == 0.0f || g_mondo.proiez[1] == 0.0f || !(rhw > 0.0f))
		return;
	float w[3];
	mondo_cpu(g_mondo, x, y, rhw, w);
	luci_spirito(effetto, attore, piedi, w);
}

namespace motore {
// Rettangolo (4 vertici a strisce, XYZRHW) ritto nel mondo: il lato da sotto a sopra sullo schermo va verso l'alto nel
// mondo per piu' di meta' della sua lunghezza (y verso il basso). Gli sprite si'; l'acqua (una cella per disegno), gli
// aloni e le ombre a disco sono stesi a terra e no.
bool rettangolo_ritto(const Mondo& m, const uint8_t* dati, UINT passo)
{
	if (m.proiez[0] == 0.0f || m.proiez[1] == 0.0f)
		return true; // vista non ancora nota: come prima
	float p[4][3], sy[4];
	for (int k = 0; k < 4; ++k) {
		const float* f = reinterpret_cast<const float*>(dati + k * passo);
		if (!(f[3] > 0.0f && f[3] < 0.05f))
			return true; // non e' il mondo (interfaccia): non conta
		mondo_cpu(m, f[0], f[1], f[3], p[k]);
		sy[k] = f[1];
	}
	int ord[4] = { 0, 1, 2, 3 };
	std::sort(ord, ord + 4, [&](int a, int b) { return sy[a] > sy[b]; });
	float su[3];
	for (int c = 0; c < 3; ++c)
		su[c] = (p[ord[2]][c] + p[ord[3]][c] - p[ord[0]][c] - p[ord[1]][c]) * 0.5f;
	float l = sqrtf(su[0] * su[0] + su[1] * su[1] + su[2] * su[2]);
	return l >= 1e-3f && su[1] <= -0.5f * l;
}

// Nel client 2022 gli sprite sono rettangoli ritti nel mondo (i 4 angoli hanno distanze diverse dalla telecamera:
// diario del 09/12/2026); quelli stesi a terra (ombre a disco, celle, effetti) si scartano guardando la forma nel mondo.
// true = e' un'ombra a disco di Gravity (da non disegnare)
bool ombre_sprite_registra(const uint8_t* dati, UINT passo, UINT off_tex, ID3D11ShaderResourceView* srv,
	ID3D11SamplerState* camp)
{
	SpriteOmbra s;
	float sy[4];
	s.x0 = 1e9f; s.x1 = -1e9f;
	for (int k = 0; k < 4; ++k) {
		const float* f = reinterpret_cast<const float*>(dati + k * passo);
		if (!(f[3] > 0.0f && f[3] < 0.05f))
			return false;
		mondo_cpu(g_mondo, f[0], f[1], f[3], s.p[k]);
		const float* t = reinterpret_cast<const float*>(dati + k * passo + off_tex);
		s.uv[k][0] = t[0];
		s.uv[k][1] = t[1];
		sy[k] = f[1];
		s.x0 = (std::min)(s.x0, f[0]);
		s.x1 = (std::max)(s.x1, f[0]);
	}
	// i due angoli piu' in basso sullo schermo sono il fondo
	int ord[4] = { 0, 1, 2, 3 };
	std::sort(ord, ord + 4, [&](int a, int b) { return sy[a] > sy[b]; });
	float su[3], cx = 0, cz = 0;
	for (int c = 0; c < 3; ++c)
		su[c] = (s.p[ord[2]][c] + s.p[ord[3]][c] - s.p[ord[0]][c] - s.p[ord[1]][c]) * 0.5f;
	// pezzo ruotato dal client (le antenne che dondolano): "su" e' quello del personaggio, non quello del pezzo, quindi
	// senza la parte di lato (destra della telecamera). Prima la sua ombra usciva piu' alta e storta, staccata dalla
	// testa (Simone, 10/12/2026)
	float tutto = sqrtf(su[0] * su[0] + su[1] * su[1] + su[2] * su[2]);
	{
		float rx = g_mondo.inv[0][0], rz = g_mondo.inv[0][2], lr = sqrtf(rx * rx + rz * rz);
		if (lr > 1e-6f) {
			rx /= lr; rz /= lr;
			float lato = su[0] * rx + su[2] * rz;
			su[0] -= lato * rx;
			su[2] -= lato * rz;
		}
	}
	float l = sqrtf(su[0] * su[0] + su[1] * su[1] + su[2] * su[2]);
	if (l < 1e-3f || su[1] > -0.5f * l || l < tutto * 0.3f) { // non ritto (y verso il basso: "su" ha la y negativa)
		++g_diag_sp_rhw;
		// steso a terra e piccolo: forse l'ombra a disco di un personaggio
		float ymin = s.p[0][1], ymax = s.p[0][1];
		for (int k = 1; k < 4; ++k) {
			ymin = (std::min)(ymin, s.p[k][1]);
			ymax = (std::max)(ymax, s.p[k][1]);
		}
		if (ymax - ymin < 1.0f) {
			DiscoOmbra d = {};
			for (int k = 0; k < 4; ++k)
				for (int c = 0; c < 3; ++c)
					d.w[c] += s.p[k][c] * 0.25f;
			d.srv = srv;
			// di chi e' (ombre_attori.cpp): steso a terra e disegnato dal Render di un personaggio = il suo dischetto.
			// Il cursore verde e le celle delle skill non sono di un personaggio (le skill sono effetti). La statistica
			// sulla texture (e_disco) resta solo se gli agganci del client non ci sono: da sola cambiava idea ogni
			// tanto e il dischetto tornava (Simone, 09/12/2026). Col motore nuovo il dischetto non si disegna mai, neanche
			// al buio (Simone: al buio e' giusto che non ci sia niente; provata un'ombra di contatto morbida al suo
			// posto: sembrava sporcizia sotto il personaggio, tolta)
			const float* f0 = reinterpret_cast<const float*>(dati);
			bool noto = false;
			uintptr_t chi = ombre_attore_di(f0[0], f0[1], &noto);
			bool disco;
			if (noto) {
				disco = chi != 0 && chi != PNT_PEZZO_EFFETTO;
				++(disco ? g_diag_disco_attore : g_diag_disco_altro);
			} else {
				if (g_dischi.size() < 2000)
					g_dischi.push_back(d); // per la statistica della texture
				disco = e_disco(srv);
			}
			return disco;
		}
		return false;
	}
	if (g_sprite.size() >= 2000)
		return false; // troppi sprite (i dischetti sopra si guardano comunque)
	s.fondo = sy[ord[0]];
	for (int k = 0; k < 4; ++k)
		s.sy[k] = sy[k];
	for (int c = 0; c < 3; ++c)
		s.su[c] = su[c] / l;
	for (int k = 0; k < 4; ++k) {
		cx += s.p[k][0] * 0.25f;
		cz += s.p[k][2] * 0.25f;
	}
	s.cx = cx;
	s.cz = cz;
	s.srv = srv;
	s.camp = camp;
	s.gruppo = -1;
	{
		const float* f0 = reinterpret_cast<const float*>(dati);
		s.attore = ombre_attore_di(f0[0], f0[1], &s.attore_noto);
		if (s.attore == PNT_PEZZO_EFFETTO)
			return false; // magie, fiamme: fanno luce, non ombra (Simone, 10/12/2026: quadrati scuri a terra a Comodo)
	}
	srv->AddRef();
	g_sprite.push_back(s);
	return false;
}

// gruppi del fotogramma (personaggi con i loro pezzi), calcolati una volta e usati dal sole e da ogni fuoco
bool g_sp_pronti = false;
std::vector<float> g_sp_terra, g_sp_perno, g_sp_piedi, g_sp_alza;
// per personaggio: piano del cartoncino (normale) e punto del piano che sullo schermo coincide con i piedi veri
std::vector<float> g_sp_nr, g_sp_anc;
// per personaggio: fattore che riporta il cartoncino alla grandezza vera (il client ingrandisce gli sprite nel mondo
// quando si zooma avanti: +25% da 393 a 225 unita' di distanza, Simone 09/12/2026). Grandezza vera = pixel della texture
// dello sprite * SPRITE_UNITA: la grandezza che il client da' agli sprite con la telecamera alla distanza solita (393,5
// unita', zoom tutto indietro: misurato 0,1727 unita' per pixel il 09/12/2026). Cosi' allo zoom solito le ombre restano
// quelle gia' approvate e con lo zoom non cambiano piu'
std::vector<float> g_sp_scala, g_sp_px;
std::vector<float> g_sp_basso; // per gruppo: da togliere all'altezza (drop: fondo dello sprite sotto i piedi, < 0)
const float SPRITE_UNITA = 0.1727f;
// altezza in pixel della texture di uno sprite (dalla descrizione della texture)
float sprite_texel_alto(const SpriteOmbra& s)
{
	ID3D11Resource* res = nullptr;
	s.srv->GetResource(&res);
	if (!res)
		return 0.0f;
	D3D11_RESOURCE_DIMENSION dim;
	res->GetType(&dim);
	float h = 0.0f;
	if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
		D3D11_TEXTURE2D_DESC d;
		static_cast<ID3D11Texture2D*>(res)->GetDesc(&d);
		float v0 = s.uv[0][1], v1 = v0;
		for (int k = 1; k < 4; ++k) { v0 = (std::min)(v0, s.uv[k][1]); v1 = (std::max)(v1, s.uv[k][1]); }
		h = (v1 - v0) * d.Height;
	}
	res->Release();
	return h;
}
float g_sp_occhio[3];
float g_sp_R[3];

void ombre_sprite_svuota()
{
	ombre_attori_svuota();
	g_sp_pronti = false;
	g_dischi.clear();
	for (auto& s : g_sprite)
		s.srv->Release();
	g_sprite.clear();
}

// Pezzi senza attore che non fanno ombra: la fiamma di un braciere o di una torcia e' una luce (Simone, 09/12/2026: a
// pay_dun00 l'ombra della fiamma girava con la telecamera e arrivava lontanissimo); particelle piccole in aria (fiocchi di
// neve, scintille): la loro ombra vera e' tutta penombra e non si vede, come ombre piene diventavano dischi scuri sul
// terreno illuminato dai lampioni (Simone, 09/12/2026, Lutie). Piccola = lato piu' lungo sotto PARTICELLA
bool pezzo_senza_ombra(const SpriteOmbra& s)
{
	for (int k = 0; k < g_mondo.info[1] && k < MAX_LUCI; ++k) {
		if (g_mondo.luci_col[k][3] <= 0.0f)
			continue;
		float dx = s.cx - g_mondo.luci_pos[k][0], dz = s.cz - g_mondo.luci_pos[k][2];
		if (dx * dx + dz * dz < 8.0f * 8.0f)
			return true;
	}
	float lato = 0.0f;
	for (int a = 0; a < 4; ++a)
		for (int b = a + 1; b < 4; ++b) {
			float dx = s.p[a][0] - s.p[b][0], dy = s.p[a][1] - s.p[b][1], dz = s.p[a][2] - s.p[b][2];
			lato = (std::max)(lato, dx * dx + dy * dy + dz * dz);
		}
	return lato < PARTICELLA * PARTICELLA;
}

// Personaggi, mostri e NPC del client: CGameMode ([0xe8e300 + 4] se [+0x58] == 1) -> [+0xcc] CWorld -> lista
// (std::list) a [+0x10]: nodo [+0] successivo, [+8] attore (vedi CWorld::GetActor 0x65c580); [+0x2c] il proprio
// personaggio. Posizione dei piedi nel mondo in [attore + 0x10/0x14/0x18], come per telecamera.cpp.
const int ATTORI_MAX = 400;
float g_attori[ATTORI_MAX][3];
uintptr_t g_attori_ptr[ATTORI_MAX];
int g_n_attori = 0;
const uint32_t VT_CITEM = 0xd34fb8; // oggetto a terra (drop)
unsigned g_diag_vetri = 0, g_diag_vetri_esclusi = 0; // diario 6: disegni con la texture di un vetro dei lampioni
bool g_attori_drop[ATTORI_MAX]; // l'attore e' un oggetto a terra (letto con la vtable in leggi_attori_seh)

bool pagina_ok(uintptr_t p)
{
	if (p < 0x10000)
		return false;
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQuery(reinterpret_cast<void*>(p), &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT)
		return false;
	return (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0;
}

// posizione dei piedi di un attore ([+0x10/0x14/0x18], come in leggi_attori_seh); false = non leggibile o strana
bool leggi_posizione_seh(uintptr_t a, float* out)
{
	__try {
		if (a < 0x10000)
			return false;
		const float* f = reinterpret_cast<const float*>(a + 0x10);
		if (!(f[0] == f[0] && f[1] == f[1] && f[2] == f[2] && fabsf(f[0]) < 1e5f && fabsf(f[2]) < 1e5f))
			return false;
		out[0] = f[0]; out[1] = f[1]; out[2] = f[2];
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

uint32_t leggi_vtable_seh(uintptr_t a)
{
	__try {
		return a >= 0x10000 ? *reinterpret_cast<const uint32_t*>(a) : 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

int leggi_attori_seh(float (*out)[3], uintptr_t* ptr, int max)
{
	int n = 0;
	__try {
		const uintptr_t MODALITA = 0xe8e300;
		if (*reinterpret_cast<int*>(MODALITA + 0x58) != 1)
			return 0;
		uintptr_t gioco = *reinterpret_cast<uintptr_t*>(MODALITA + 4);
		if (!pagina_ok(gioco) || *reinterpret_cast<uint32_t*>(gioco) != 0xd3246c) // CGameMode
			return 0;
		uintptr_t mondo = *reinterpret_cast<uintptr_t*>(gioco + 0xcc);
		if (!pagina_ok(mondo) || *reinterpret_cast<uint32_t*>(mondo) != 0xd29a04) // CWorld
			return 0;
		auto metti = [&](uintptr_t a) {
			if (n >= max || a < 0x10000)
				return;
			const float* f = reinterpret_cast<const float*>(a + 0x10);
			if (f[0] == f[0] && f[1] == f[1] && f[2] == f[2] && fabsf(f[0]) < 1e5f && fabsf(f[2]) < 1e5f) {
				out[n][0] = f[0]; out[n][1] = f[1]; out[n][2] = f[2];
				ptr[n] = a;
				++n;
			}
		};
		metti(*reinterpret_cast<uintptr_t*>(mondo + 0x2c));
		uintptr_t testa = *reinterpret_cast<uintptr_t*>(mondo + 0x10);
		if (!pagina_ok(testa))
			return n;
		uintptr_t nodo = *reinterpret_cast<uintptr_t*>(testa);
		for (int i = 0; i < 1000 && nodo != testa && nodo >= 0x10000; ++i) {
			metti(*reinterpret_cast<uintptr_t*>(nodo + 8));
			nodo = *reinterpret_cast<uintptr_t*>(nodo);
		}
		// oggetti a terra (CItem, vtable 0xd34fb8): lista a CWorld + 0x18, riempita da 0x7c0d4c insieme a quella di
		// tutti gli oggetti (+8). Senza, i pezzi di un drop non avevano un attore e la loro ombra era il rettangolo
		// com'e' nel mondo, spostato verso la telecamera: staccata dall'oggetto (Simone, 13/12/2026, jellopy)
		uintptr_t oggetti = *reinterpret_cast<uintptr_t*>(mondo + 0x18);
		if (pagina_ok(oggetti)) {
			nodo = *reinterpret_cast<uintptr_t*>(oggetti);
			for (int i = 0; i < 1000 && nodo != oggetti && nodo >= 0x10000; ++i) {
				uintptr_t a = *reinterpret_cast<uintptr_t*>(nodo + 8);
				if (a >= 0x10000 && *reinterpret_cast<uint32_t*>(a) == VT_CITEM)
					metti(a);
				nodo = *reinterpret_cast<uintptr_t*>(nodo);
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		// lista che cambia proprio ora: si tiene quello letto
	}
	return n;
}

// [motore] luci_diario = 3: ogni 5 s i personaggi sullo schermo e la loro ombra (piedi, disco, alzata)
bool diario_ombre()
{
	static DWORD ultimo = 0;
	static bool ora = false;
	static unsigned fot = 0;
	if (motore_luci_diario_livello() != 3)
		return false;
	if (fot++ % 30 == 0) {
		ora = GetTickCount() - ultimo > 5000;
		if (ora) ultimo = GetTickCount();
	} else
		ora = false;
	return ora;
}

void diario_gruppi(int ngr, const std::vector<float>& terra, const std::vector<float>& piedi,
	const std::vector<float>& alza, const std::vector<float>& perno, const float* S)
{
	pnt_log("ombre: %d personaggi/sprite, %u sprite, %u rettangoli a terra; destra del cartoncino (%.2f, %.2f)", ngr,
		static_cast<unsigned>(g_sprite.size()), static_cast<unsigned>(g_dischi.size()), S[0], S[2]);
	for (int gi = 0; gi < ngr && gi < 60; ++gi) {
		float x0 = 1e9f, x1 = -1e9f, fondo = -1e9f, cima = 1e9f;
		int ns = 0;
		for (auto& s : g_sprite) {
			if (s.gruppo != gi) continue;
			++ns;
			x0 = (std::min)(x0, s.x0); x1 = (std::max)(x1, s.x1); fondo = (std::max)(fondo, s.fondo);
			for (int k = 0; k < 4; ++k) cima = (std::min)(cima, s.sy[k]);
		}
		if (ns == 0)
			continue;
		if (gi * 3 + 2 < static_cast<int>(g_sp_anc.size())) { // altezza del cartoncino sopra i piedi e distanza dall'occhio
			const float* nr = &g_sp_nr[gi * 3];
			const float* anc = &g_sp_anc[gi * 3];
			const float* oc = g_sp_occhio;
			float pn = 0, dist = 0, hmax = -1e9f, hmin = 1e9f, amin = 1e9f, amax = -1e9f;
			for (int c = 0; c < 3; ++c) {
				pn += (anc[c] - oc[c]) * nr[c];
				dist += (anc[c] - oc[c]) * (anc[c] - oc[c]);
			}
			for (auto& s : g_sprite) {
				if (s.gruppo != gi) continue;
				for (int k = 0; k < 4; ++k) {
					float e[3], en = 0;
					for (int c = 0; c < 3; ++c) { e[c] = s.p[k][c] - oc[c]; en += e[c] * nr[c]; }
					float t = fabsf(en) > 1e-6f ? pn / en : 1.0f;
					float b = (oc[1] + t * e[1] - anc[1]) / s.su[1];
					hmax = (std::max)(hmax, b); hmin = (std::min)(hmin, b);
					// larghezza (stesso conto di sul_cartoncino), per lo zoom: Simone 12/12/2026, al sole l'ombra si snelliva
					float dd0 = oc[0] + t * e[0] - anc[0], dd2 = oc[2] + t * e[2] - anc[2];
					float a = (dd0 - b * s.su[0]) * g_sp_R[0] + (dd2 - b * s.su[2]) * g_sp_R[2];
					amin = (std::min)(amin, a); amax = (std::max)(amax, a);
				}
			}
			pnt_log("ombre:   %d: cartoncino da %.1f a %.1f sopra i piedi, largo da %.1f a %.1f, su (%.2f, %.2f, %.2f), occhio a %.1f, "
				"pezzo piu' alto %.0f px, scala %.3f",
				gi, hmin, hmax, amin, amax, g_sprite.empty() ? 0.0f : g_sprite[0].su[0], g_sprite.empty() ? 0.0f : g_sprite[0].su[1],
				g_sprite.empty() ? 0.0f : g_sprite[0].su[2], sqrtf(dist), gi < static_cast<int>(g_sp_px.size()) ? g_sp_px[gi] : 0.0f,
				gi < static_cast<int>(g_sp_scala.size()) ? g_sp_scala[gi] : 0.0f);
		}
		pnt_log("ombre:   %d: %d pezzi, schermo x %.0f-%.0f y %.0f-%.0f; fondo nel mondo y %.1f, perno (%.1f, %.1f, %.1f), "
			"piedi (%.1f, %.1f, %.1f), alzata %.1f", gi, ns, x0, x1, cima, fondo, terra[gi], perno[gi * 3], perno[gi * 3 + 1],
			perno[gi * 3 + 2], piedi[gi * 3], piedi[gi * 3 + 1], piedi[gi * 3 + 2], alza[gi]);
	}
}

// Ombra dei personaggi verso un fuoco (Simone, 10/12/2026, bancarelle di Rachel): una lampada all'altezza della testa
// (13 unita' da terra, un personaggio e' alto ~15) farebbe un'ombra lunga fino in fondo alla luce. Alzare la luce non
// serve: finisce sopra il tetto della bancarella, che la copre. Allora il fuoco resta al suo posto e il cartoncino che
// fa l'ombra (non quello disegnato) si abbassa quanto basta perche' l'ombra non superi OMBRA_LUNGA volte l'altezza.
const float OMBRA_LUNGA = 1.5f;
std::vector<float> g_sp_alto; // per personaggio: altezza del cartoncino sopra i piedi

// cartoncini in piedi (2 triangoli per sprite) nel buffer; quanti vertici. luce = nullptr: girati per il sole; se no
// (fase 4d) ognuno girato verso quel fuoco (x, y, z). Sempre 6 vertici per sprite (anche vuoti), nell'ordine di g_sprite.
UINT ombre_sprite_costruisci(VOmbra* out, UINT max, const float* luce)
{
	const Mondo& m = g_mondo;
	// destra della telecamera in orizzontale
	float R[3] = { m.inv[0][0], 0.0f, m.inv[0][2] };
	float lr = sqrtf(R[0] * R[0] + R[2] * R[2]);
	if (lr < 1e-6f)
		return 0;
	R[0] /= lr; R[2] /= lr;
	memcpy(g_sp_R, R, sizeof(g_sp_R)); // per diario_gruppi
	std::vector<float>& terra = g_sp_terra;
	std::vector<float>& perno = g_sp_perno;
	std::vector<float>& piedi = g_sp_piedi;
	std::vector<float>& alza = g_sp_alza;
	// destra del cartoncino: orizzontale, perpendicolare al sole, dalla stessa parte della destra della telecamera
	const float* L = m.sole[4];
	float S[3] = { -L[2], 0.0f, L[0] };
	float lsun = sqrtf(S[0] * S[0] + S[2] * S[2]);
	if (lsun < 1e-6f) { S[0] = R[0]; S[2] = R[2]; lsun = 1; }
	S[0] /= lsun; S[2] /= lsun;
	if (S[0] * R[0] + S[2] * R[2] < 0) { S[0] = -S[0]; S[2] = -S[2]; }
	bool gruppi_nuovi = !g_sp_pronti;
	if (!g_sp_pronti) {
	g_sp_pronti = true;
	// ogni pezzo va al personaggio della lista del client piu' vicino in orizzontale (il cartoncino il client lo mette
	// qualche unita' verso la telecamera); i pezzi senza personaggio (fumo, effetti) restano dove sono
	g_n_attori = leggi_attori_seh(g_attori, g_attori_ptr, ATTORI_MAX);
	ombre_attori_classi(g_attori_ptr, g_n_attori);
	// attori che il client disegna ma che non stanno nelle liste lette (Simone, 13/12/2026: mostri morti che svaniscono,
	// tolti dalla lista dei personaggi ma ancora disegnati): i loro pezzi restavano senza gruppo e l'ombra era il
	// rettangolo com'e' nel mondo, staccata (sembrava quella dei drop appena caduti). Il Render agganciato dice di chi
	// sono: diventano un gruppo, con i piedi nella posizione dell'attore
	for (auto& s : g_sprite) {
		if (!s.attore_noto || s.attore == 0 || s.attore == PNT_PEZZO_EFFETTO || g_n_attori >= ATTORI_MAX)
			continue;
		bool c_e = false;
		for (int i = 0; i < g_n_attori && !c_e; ++i)
			c_e = g_attori_ptr[i] == s.attore;
		if (!c_e && leggi_posizione_seh(s.attore, g_attori[g_n_attori])) {
			g_attori_ptr[g_n_attori] = s.attore;
			++g_n_attori;
		}
	}
	// Pezzi che nessun Render di un attore ha disegnato (attore 0 con la tabella del client attiva): i mostri che muoiono
	// e svaniscono (Simone, 13/12/2026, diario 6: 40-50 pezzi cosi' per qualche secondo dopo ogni uccisione, mentre i
	// drop erano tutti al loro posto). Restavano rettangoli com'erano nel mondo, con l'ombra staccata. Si raggruppano per
	// vicinanza (centri entro RAGGIO_PEZZI) e ogni gruppo ha i piedi a meta' del fondo del suo pezzo piu' basso sullo
	// schermo. Fuori le fiamme dei fuochi e le particelle (stesse regole di ombre_sprite_costruisci).
	{
		const float RAGGIO_PEZZI = 6.0f;
		struct Mucchio { float cx, cz; const SpriteOmbra* basso; };
		std::vector<Mucchio> mucchi;
		std::vector<int> di_chi(g_sprite.size(), -1);
		for (size_t k = 0; k < g_sprite.size(); ++k) {
			const SpriteOmbra& s = g_sprite[k];
			if (!s.attore_noto || s.attore != 0 || pezzo_senza_ombra(s))
				continue;
			int scelto = -1;
			for (size_t j = 0; j < mucchi.size() && scelto < 0; ++j) {
				float dx = s.cx - mucchi[j].cx, dz = s.cz - mucchi[j].cz;
				if (dx * dx + dz * dz < RAGGIO_PEZZI * RAGGIO_PEZZI)
					scelto = static_cast<int>(j);
			}
			if (scelto < 0) {
				mucchi.push_back({ s.cx, s.cz, &s });
				scelto = static_cast<int>(mucchi.size()) - 1;
			} else if (s.fondo > mucchi[scelto].basso->fondo)
				mucchi[scelto].basso = &s;
			di_chi[k] = scelto;
		}
		for (size_t j = 0; j < mucchi.size() && g_n_attori < ATTORI_MAX; ++j) {
			const SpriteOmbra& b = *mucchi[j].basso;
			int ord[4] = { 0, 1, 2, 3 };
			std::sort(ord, ord + 4, [&](int x, int y) { return b.sy[x] > b.sy[y]; });
			for (int c = 0; c < 3; ++c)
				g_attori[g_n_attori][c] = (b.p[ord[0]][c] + b.p[ord[1]][c]) * 0.5f;
			const uintptr_t finto = 1 + j; // sotto 0x10000: nessun attore vero
			g_attori_ptr[g_n_attori] = finto;
			for (size_t k = 0; k < g_sprite.size(); ++k)
				if (di_chi[k] == static_cast<int>(j))
					g_sprite[k].attore = finto;
			++g_n_attori;
		}
	}
	for (int i = 0; i < g_n_attori; ++i)
		g_attori_drop[i] = leggi_vtable_seh(g_attori_ptr[i]) == VT_CITEM;
	const int ngr = g_n_attori;
	// il cartoncino sta ~4,4 unita' verso la telecamera rispetto al personaggio: si confronta con quel punto
	// (Simone, 09/12/2026: passando sopra un NPC i suoi pezzi andavano al personaggio davanti e la sua ombra spariva)
	float occhio0[3];
	for (int k = 0; k < 3; ++k)
		occhio0[k] = -(m.trasl[0] * m.inv[0][k] + m.trasl[1] * m.inv[1][k] + m.trasl[2] * m.inv[2][k]);
	unsigned dal_client = 0, senza = 0;
	for (auto& s : g_sprite) {
		float dmin = 10.0f * 10.0f;
		s.gruppo = -1;
		if (s.attore_noto) {
			// il client ci ha detto chi l'ha disegnato: niente stime (Simone, 09/12/2026: passando sopra un altro
			// personaggio le ali andavano a lui per qualche fotogramma)
			for (int i = 0; i < ngr; ++i)
				if (g_attori_ptr[i] == s.attore) { s.gruppo = i; break; }
			if (s.gruppo >= 0) ++dal_client; else ++senza;
			continue;
		}
		for (int i = 0; i < ngr; ++i) {
			float vx = occhio0[0] - g_attori[i][0], vz = occhio0[2] - g_attori[i][2];
			float lv = sqrtf(vx * vx + vz * vz);
			float ax = g_attori[i][0], az = g_attori[i][2];
			if (lv > 1e-3f) {
				ax += vx / lv * 4.4f;
				az += vz / lv * 4.4f;
			}
			float dx = s.cx - ax, dz = s.cz - az;
			float d = dx * dx + dz * dz;
			if (d < dmin) { dmin = d; s.gruppo = i; }
		}
	}
	terra.assign(ngr, -1e30f);
	perno.assign(static_cast<size_t>(ngr) * 3, 0.0f);
	std::vector<int> conta(ngr, 0);
	for (auto& s : g_sprite)
		if (s.gruppo >= 0)
			for (int k = 0; k < 4; ++k)
				terra[s.gruppo] = (std::max)(terra[s.gruppo], s.p[k][1]); // y verso il basso: il punto piu' basso
	// perno: media dei punti riportati a terra lungo l'asse "su"
	for (auto& s : g_sprite)
		if (s.gruppo >= 0)
			for (int k = 0; k < 4; ++k) {
				float b = (s.p[k][1] - terra[s.gruppo]) / s.su[1];
				for (int c = 0; c < 3; ++c)
					perno[s.gruppo * 3 + c] += s.p[k][c] - b * s.su[c];
				++conta[s.gruppo];
			}
	for (int gi = 0; gi < ngr; ++gi)
		for (int c = 0; c < 3; ++c)
			perno[gi * 3 + c] /= (std::max)(1, conta[gi]);
	// piedi = posizione del personaggio; alzata = a che altezza del cartoncino si vedono i piedi (pixel trasparenti
	// sotto): dove il raggio dalla telecamera ai piedi attraversa il cartoncino
	piedi.assign(static_cast<size_t>(ngr) * 3, 0.0f);
	alza.assign(ngr, 0.0f);
	g_sp_nr.assign(static_cast<size_t>(ngr) * 3, 0.0f);
	g_sp_anc.assign(static_cast<size_t>(ngr) * 3, 0.0f);
	float* occhio = g_sp_occhio;
	for (int k = 0; k < 3; ++k)
		occhio[k] = -(m.trasl[0] * m.inv[0][k] + m.trasl[1] * m.inv[1][k] + m.trasl[2] * m.inv[2][k]);
	for (int gi = 0; gi < ngr; ++gi) {
		for (int c = 0; c < 3; ++c)
			piedi[gi * 3 + c] = g_attori[gi][c];
		if (conta[gi] == 0)
			continue;
		++g_diag_sp_tex; // (contatore riusato: personaggi con sprite)
		const SpriteOmbra* uno = nullptr;
		for (auto& s : g_sprite)
			if (s.gruppo == gi) { uno = &s; break; }
		// normale del cartoncino = su x destra della telecamera
		float nr[3] = { uno->su[1] * R[2] - uno->su[2] * R[1], uno->su[2] * R[0] - uno->su[0] * R[2],
			uno->su[0] * R[1] - uno->su[1] * R[0] };
		const float* pv = &perno[gi * 3];
		float dir[3], den = 0, num = 0;
		for (int c = 0; c < 3; ++c) {
			dir[c] = piedi[gi * 3 + c] - occhio[c];
			den += dir[c] * nr[c];
			num += (pv[c] - occhio[c]) * nr[c];
		}
		{ // ancora: dove il raggio occhio -> piedi taglia il piano del cartoncino (passante per un angolo di uno sprite)
			float dn = 0, nn = 0;
			for (int c = 0; c < 3; ++c) {
				dn += dir[c] * nr[c];
				nn += (uno->p[0][c] - occhio[c]) * nr[c];
			}
			float t = fabsf(dn) > 1e-6f ? nn / dn : 1.0f;
			for (int c = 0; c < 3; ++c) {
				g_sp_nr[gi * 3 + c] = nr[c];
				g_sp_anc[gi * 3 + c] = occhio[c] + t * dir[c];
			}
		}
		if (fabsf(den) > 1e-6f) {
			float t = num / den, py = occhio[1] + t * dir[1];
			float b = (py - terra[gi]) / uno->su[1];
			if (b > 0.0f && b < 15.0f)
				alza[gi] = b;
		}
	}
	// grandezza vera: quante unita' del mondo vale ora un pixel degli sprite; tutto il cartoncino si riporta a SPRITE_UNITA
	// per pixel, intorno ai piedi. Lo zoom della telecamera e' lo stesso per tutti: si prende la mediana su tutti i pezzi
	// di tutti i personaggi. Prima era il pezzo piu' alto di ogni personaggio, ma alcuni pezzi hanno una scala propria
	// nell'ACT (ali animate come le Flapping Angel Wings): quando diventavano il pezzo piu' alto l'ombra si ingrandiva e
	// rimpiccioliva a ogni battito (Simone, 12/12/2026). Baby, mostri piccoli e grandi restano della loro grandezza
	g_sp_scala.assign(ngr, 1.0f);
	g_sp_px.assign(ngr, 0.0f);
	{
		static std::vector<float> fattori;
		fattori.clear();
		for (auto& s : g_sprite) {
			if (s.gruppo < 0)
				continue;
			float px = sprite_texel_alto(s);
			if (px < 8.0f)
				continue;
			// altezza del pezzo sul piano del cartoncino (stesso conto dei vertici)
			const float* nr = &g_sp_nr[s.gruppo * 3];
			const float* anc = &g_sp_anc[s.gruppo * 3];
			float pn = 0, b0 = 1e9f, b1 = -1e9f;
			for (int c = 0; c < 3; ++c)
				pn += (anc[c] - occhio[c]) * nr[c];
			for (int k = 0; k < 4; ++k) {
				float e[3], en = 0;
				for (int c = 0; c < 3; ++c) { e[c] = s.p[k][c] - occhio[c]; en += e[c] * nr[c]; }
				float t = fabsf(en) > 1e-6f ? pn / en : 1.0f;
				float b = (occhio[1] + t * e[1] - anc[1]) / s.su[1];
				b0 = (std::min)(b0, b); b1 = (std::max)(b1, b);
			}
			if (b1 - b0 < 1e-3f)
				continue;
			fattori.push_back(SPRITE_UNITA * px / (b1 - b0));
			g_sp_px[s.gruppo] = (std::max)(g_sp_px[s.gruppo], px);
		}
		if (!fattori.empty()) {
			auto meta = fattori.begin() + fattori.size() / 2;
			std::nth_element(fattori.begin(), meta, fattori.end());
			g_sp_scala.assign(ngr, (std::min)(3.0f, (std::max)(0.3f, *meta)));
		}
	}
	// ombre a disco: stese a terra entro 3 unita' da un personaggio
	for (auto& x : g_srv_disco)
		x.ora = x.ora_sotto = 0;
	for (auto& d : g_dischi) {
		bool sotto = false;
		for (int i = 0; i < ngr && !sotto; ++i) {
			float dx = d.w[0] - g_attori[i][0], dz = d.w[2] - g_attori[i][2];
			sotto = dx * dx + dz * dz < 9.0f && fabsf(d.w[1] - g_attori[i][1]) < 5.0f;
		}
		StatDisco* x = stat_disco(d.srv, sotto);
		if (!x)
			continue;
		++x->ora;
		if (sotto) ++x->ora_sotto;
	}
	{
		static DWORD t = GetTickCount();
		static int righe = 0;
		if (righe < 20 && GetTickCount() - t > 10000 && (g_diag_disco_attore || g_diag_disco_altro)) {
			t = GetTickCount();
			++righe;
			pnt_log("ombre: rettangoli stesi negli ultimi 10 s: %u di un personaggio (dischetti, non disegnati), %u di altro",
				g_diag_disco_attore, g_diag_disco_altro);
			g_diag_disco_attore = g_diag_disco_altro = 0;
		}
	}
	for (auto& x : g_srv_disco) {
		if (x.ora < 2)
			continue; // un solo rettangolo (il cursore sotto i piedi, o un personaggio da solo): non dice niente
		bool prima = x.disco;
		if (x.ora_sotto * 10 >= x.ora * 9 && x.ora_sotto >= 2) ++x.buoni; else ++x.cattivi;
		if (x.buoni + x.cattivi > 1000) { x.buoni /= 2; x.cattivi /= 2; }
		x.disco = x.buoni >= 5 && x.buoni >= x.cattivi * 9;
		if (x.disco != prima)
			pnt_log("ombre: texture %p a terra -> %s (%u fotogrammi si', %u no)", x.srv,
				x.disco ? "ombra a disco, non si disegna" : "non e' un'ombra a disco", x.buoni, x.cattivi);
	}
	// [motore] luci_diario = 6 (13/12/2026, ombre dei drop staccate appena caduti): ogni 2 s quanti drop, quanti pezzi
	// sono di un drop e, per i pezzi senza gruppo, chi li ha disegnati (vtable dell'attore, 0 = nessuno)
	if (motore_luci_diario_livello() == 6) {
		static DWORD t_drop = 0;
		static int righe_drop = 0;
		if (GetTickCount() - t_drop > 2000 && righe_drop < 200) {
			t_drop = GetTickCount();
			++righe_drop;
			int drop = 0, pezzi_drop = 0, liberi = 0;
			for (int i = 0; i < ngr; ++i)
				drop += g_attori_drop[i] ? 1 : 0;
			std::map<uint32_t, int> chi;
			for (auto& s : g_sprite) {
				if (s.gruppo >= 0) {
					pezzi_drop += g_attori_drop[s.gruppo] ? 1 : 0;
					continue;
				}
				++liberi;
				++chi[s.attore ? leggi_vtable_seh(s.attore) : 0];
			}
			char testo[256] = "";
			size_t l = 0;
			for (auto& [vt, q] : chi)
				if (l < sizeof(testo) - 24)
					l += snprintf(testo + l, sizeof(testo) - l, " %08x:%d", static_cast<unsigned>(vt), q);
			pnt_log("ombre drop: %d drop, %d pezzi di drop, %d pezzi senza gruppo (vtable:quanti)%s; tabella %s", drop,
				pezzi_drop, liberi, testo, g_sprite.empty() || g_sprite[0].attore_noto ? "si'" : "no");
			pnt_log("vetri: %u disegni col vetro (%u esclusi), %d lampade accese allo shader (prima %.1f %.1f %.1f forza %.2f), "
				"forza voce %d", g_diag_vetri, g_diag_vetri_esclusi, g_mondo.info2[0], g_mondo.vetri[0][0], g_mondo.vetri[0][1],
				g_mondo.vetri[0][2], g_mondo.vetri[0][3], g_mondo.info2[1]);
			g_diag_vetri = g_diag_vetri_esclusi = 0;
		}
	}
	if (diario_ombre()) {
		pnt_log("ombre: pezzi dal client %u, del client senza attore %u, a stima %u", dal_client, senza,
			static_cast<unsigned>(g_sprite.size()) - dal_client - senza);
		diario_gruppi(ngr, terra, piedi, alza, perno, S);
	}
	} // fine della preparazione dei gruppi
	// angolo k di uno sprite sul piano del cartoncino del suo personaggio, rispetto ai piedi: b in alto, a di lato.
	// Ogni angolo si porta sul piano lungo il raggio dalla telecamera (stesso punto sullo schermo: i pezzi di elmi, ali e
	// cavalcature il client li mette un po' avanti o indietro). Come lo vede il giocatore, senza stime dal fondo dei
	// pezzi (che cambiava con l'animazione e lo zoom: l'ombra vibrava e si staccava, Simone 09/12/2026)
	auto sul_cartoncino = [&](const SpriteOmbra& s, int k, float& a, float& b) {
		const float* nr = &g_sp_nr[s.gruppo * 3];
		const float* anc = &g_sp_anc[s.gruppo * 3];
		const float* oc = g_sp_occhio;
		float pn = 0, en = 0, e[3], dd[3];
		for (int c = 0; c < 3; ++c) {
			pn += (anc[c] - oc[c]) * nr[c];
			e[c] = s.p[k][c] - oc[c];
			en += e[c] * nr[c];
		}
		float t = fabsf(en) > 1e-6f ? pn / en : 1.0f;
		for (int c = 0; c < 3; ++c)
			dd[c] = oc[c] + t * e[c] - anc[c];
		b = dd[1] / s.su[1]; // altezza sopra i piedi
		a = (dd[0] - b * s.su[0]) * R[0] + (dd[2] - b * s.su[2]) * R[2];
		// solo l'altezza: con lo zoom il client allunga gli sprite in verticale, la larghezza nel mondo resta la stessa
		// (misurato il 12/12/2026: zoom avanti altezza +24%, larghezza uguale; scalando anche la larghezza l'ombra del
		// sole si snelliva, Simone)
		b *= g_sp_scala[s.gruppo];
		b -= g_sp_basso[s.gruppo];
	};
	if (gruppi_nuovi) {
		// Drop (Simone, 13/12/2026: ombra minuscola, si vedeva solo il collo della Empty Bottle): lo sprite di un
		// oggetto a terra ha il centro sulla cella, non i piedi, quindi meta' stava "sotto terra" e la sua ombra finiva
		// sotto il terreno. Per gli oggetti l'altezza parte dal punto piu' basso dello sprite
		g_sp_basso.assign(g_sp_scala.size(), 0.0f);
		{
			std::vector<float> basso(g_sp_scala.size(), 1e30f);
			for (auto& s : g_sprite)
				// anche i mucchi di pezzi senza attore (mostri che svaniscono): i piedi stimati dal pezzo piu' basso sullo
				// schermo possono stare sopra altri pezzi, che finivano "sotto terra" con l'ombra girata verso il sole
				// (Simone, 13/12/2026: ombre che impazziscono alla morte dei mostri)
				if (s.gruppo >= 0 && s.gruppo < g_n_attori && (g_attori_drop[s.gruppo] || g_attori_ptr[s.gruppo] < 0x10000))
					for (int k = 0; k < 4; ++k) {
						float a, b;
						sul_cartoncino(s, k, a, b);
						if (std::isfinite(b))
							basso[s.gruppo] = (std::min)(basso[s.gruppo], b);
					}
			for (size_t gi = 0; gi < basso.size(); ++gi)
				if (basso[gi] < 0.0f)
					g_sp_basso[gi] = basso[gi];
		}
		g_sp_alto.assign(g_sp_scala.size(), 0.0f);
		for (auto& s : g_sprite)
			for (int k = 0; k < 4 && s.gruppo >= 0; ++k) {
				float a, b;
				sul_cartoncino(s, k, a, b);
				if (std::isfinite(b))
					g_sp_alto[s.gruppo] = (std::max)(g_sp_alto[s.gruppo], b);
			}
		// Altezza stabile di ogni personaggio (Simone, 12/12/2026): l'altezza dei pezzi cambia di qualche pixel a ogni
		// fotogramma dell'animazione (respiro, braccia, capelli) e con una luce bassa (aree a terra) l'ombra si gonfiava
		// e sgonfiava (anche con le ali animate). Si tiene il massimo dell'ultimo ciclo dell'animazione: il massimo di due
		// finestre di ALTO_FINESTRA ms (questa e la precedente), cosi' un battito d'ali non lo cambia; un cambio vero
		// (equipaggiamento tolto) arriva al piu' in due finestre
		const ULONGLONG ALTO_FINESTRA = 1000;
		struct AltoStabile { float prima, questa; ULONGLONG inizio, visto; };
		static std::unordered_map<uintptr_t, AltoStabile> stabili;
		ULONGLONG ora = GetTickCount64();
		for (int i = 0; i < static_cast<int>(g_sp_alto.size()) && i < g_n_attori; ++i) {
			if (g_attori_ptr[i] < 0x10000) // mucchio di pezzi senza attore: cambia numero a ogni fotogramma
				continue;
			auto it = stabili.find(g_attori_ptr[i]);
			if (it == stabili.end()) {
				stabili[g_attori_ptr[i]] = { g_sp_alto[i], g_sp_alto[i], ora, ora };
				continue;
			}
			AltoStabile& st = it->second;
			if (ora - st.inizio >= ALTO_FINESTRA) { // finestra nuova
				st.prima = st.questa;
				st.questa = 0.0f;
				st.inizio = ora;
			}
			st.questa = (std::max)(st.questa, g_sp_alto[i]);
			st.visto = ora;
			g_sp_alto[i] = (std::max)(st.prima, st.questa);
		}
		for (auto it = stabili.begin(); it != stabili.end();) // personaggi spariti da 5 s
			it = ora - it->second.visto > 5000 ? stabili.erase(it) : std::next(it);
	}
	UINT n = 0;
	for (auto& s : g_sprite) {
		if (n + 6 > max)
			break;
		VOmbra q[4];
		if (s.gruppo < 0) {
			if (pezzo_senza_ombra(s)) { // (anche le particelle) // 6 vertici uguali: niente triangoli, ma l'ordine resta quello di g_sprite
				for (int k = 0; k < 6; ++k)
					out[n++] = { s.p[0][0], s.p[0][1], s.p[0][2], 0.0f, 0.0f };
				continue;
			}
			// senza disco (fumo, effetti in aria): il rettangolo resta dov'e' nel mondo (Simone, 09/12/2026: l'ombra
			// del fumo saltava, i pezzi venivano raggruppati e girati intorno a un perno)
			for (int k = 0; k < 4; ++k)
				q[k] = { s.p[k][0], s.p[k][1], s.p[k][2], s.uv[k][0], s.uv[k][1] };
			out[n++] = q[0]; out[n++] = q[1]; out[n++] = q[2];
			out[n++] = q[2]; out[n++] = q[1]; out[n++] = q[3];
			continue;
		}
		const float* pv = &perno[s.gruppo * 3];
		const float* pd = &piedi[s.gruppo * 3];
		float Sg[3] = { S[0], 0.0f, S[2] };
		float schiaccia = 1.0f; // altezza del cartoncino per questo fuoco (vedi OMBRA_LUNGA)
		if (luce) { // verso il fuoco: destra del cartoncino perpendicolare alla direzione fuoco -> piedi
			float dx = pd[0] - luce[0], dz = pd[2] - luce[2], l = sqrtf(dx * dx + dz * dz);
			if (l > 1e-3f) {
				Sg[0] = -dz / l;
				Sg[2] = dx / l;
				if (Sg[0] * R[0] + Sg[2] * R[2] < 0) { Sg[0] = -Sg[0]; Sg[2] = -Sg[2]; }
			}
			// un cartoncino alto A, con il fuoco a quota h e distanza l, fa un'ombra lunga A * l / (h - A)
			float h = pd[1] - luce[1], alto = g_sp_alto[s.gruppo], lunga = OMBRA_LUNGA * alto; // y in giu'
			if (h > 0.0f && alto > 0.0f)
				schiaccia = (std::min)(1.0f, h * lunga / ((l + lunga) * alto));
		}
		(void)pv; (void)terra; (void)alza;
		for (int k = 0; k < 4; ++k) {
			float a, b;
			sul_cartoncino(s, k, a, b);
			b *= schiaccia;
			q[k].x = pd[0] + a * Sg[0];
			q[k].y = pd[1] - b;
			q[k].z = pd[2] + a * Sg[2];
			q[k].u = s.uv[k][0];
			q[k].v = s.uv[k][1];
		}
		out[n++] = q[0]; out[n++] = q[1]; out[n++] = q[2];
		out[n++] = q[2]; out[n++] = q[1]; out[n++] = q[3];
	}
	return n;
}

// modelli nuovi: si ricarica il buffer dei vertici delle ombre (solo quando se ne vedono di nuovi o cambia mappa)
unsigned g_ombra_versione = 0; // cresce a ogni ricarica: le mappe dei fuochi vanno rifatte
void ombre_carica_vb()
{
	if (!g_ombra_sporco || !g_ombra_totale)
		return;
	D3D11_MAPPED_SUBRESOURCE m;
	if (SUCCEEDED(g.ctx->Map(r.vb_ombra, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
		UINT pos = 0;
		for (auto& [k, gr] : g_ombra_gruppi) {
			gr.inizio = pos;
			memcpy(static_cast<VOmbra*>(m.pData) + pos, gr.v.data(), gr.v.size() * sizeof(VOmbra));
			pos += static_cast<UINT>(gr.v.size());
		}
		g.ctx->Unmap(r.vb_ombra, 0);
		g_ombra_sporco = false;
		++g_ombra_versione;
	}
}

// disegna tutti i modelli raccolti (gruppi per texture con l'alpha test) nel bersaglio di profondita' gia' impostato
void ombre_disegna_modelli(float& rif_ora, bool punto = false)
{
	UINT passo = sizeof(VOmbra), zero = 0;
	g.ctx->IASetVertexBuffers(0, 1, &r.vb_ombra, &passo, &zero);
	for (auto& [k, l] : g_ombra_gruppi) {
		if (l.v.empty() || (l.solo_fuochi && !punto))
			continue;
		if (punto) { // fuochi: sempre il pixel shader (salta i pezzi vicini al fuoco); senza texture niente alpha test
			float rif = l.srv ? l.rif : -1.0f;
			if (rif != rif_ora) {
				float c[4] = { l.rif, l.srv ? 0.0f : 1.0f, 0, 0 };
				g.ctx->UpdateSubresource(r.cb_ombra, 0, nullptr, c, 0, 0);
				rif_ora = rif;
			}
			g.ctx->PSSetShader(r.ps_ombra_punto, nullptr, 0);
			if (l.srv) {
				g.ctx->PSSetShaderResources(0, 1, &l.srv);
				g.ctx->PSSetSamplers(0, 1, &l.camp);
			}
		} else if (l.srv) {
			if (l.rif != rif_ora) {
				float c[4] = { l.rif, 0, 0, 0 };
				g.ctx->UpdateSubresource(r.cb_ombra, 0, nullptr, c, 0, 0);
				rif_ora = l.rif;
			}
			g.ctx->PSSetShader(r.ps_ombra, nullptr, 0);
			g.ctx->PSSetShaderResources(0, 1, &l.srv);
			g.ctx->PSSetSamplers(0, 1, &l.camp);
		} else
			g.ctx->PSSetShader(nullptr, nullptr, 0);
		g.ctx->Draw(static_cast<UINT>(l.v.size()), l.inizio);
	}
}

// --- Ombre dei fuochi (fase 4d, note_luci.md) ---------------------------------------------------------------------------
// Fra le luci mandate allo shader (gia' in ordine di distanza dal punto guardato) i primi PUNTI_MAX fuochi e lampioni
// accesi hanno un "posto": 6 mappe delle profondita' (facce del cubo) con i modelli della mappa visti dal fuoco.
// Fuochi ed edifici sono fermi: un posto si ridisegna solo quando riceve un fuoco nuovo o cambiano i modelli
// (g_ombra_versione), al massimo 2 posti per fotogramma.
struct PostoPunto {
	float p[4] = {};      // x, y, z, raggio da cui parte l'ombra
	float luce[4] = {};   // la luce com'e' mandata allo shader (per riconoscerla): diversa da p solo per le luci di Gravity
	bool valido = false;  // ha un fuoco
	bool pronto = false;  // mappe disegnate
	unsigned versione = 0;
	ULONGLONG usato = 0;
	float forza = 0.0f;   // luce del fuoco che compare (0 -> 1 in OMBRA_COMPARE secondi da quando l'ombra e' pronta) o sparisce
	bool piccola = false; // luce piccola (candela, lampada al muro): solo l'ombra dei personaggi
	int oggetto = -1;     // modello della lampada (oggetto dell'RSW): non fa ombra con la sua luce
};
const float OMBRA_COMPARE = 0.4f;
PostoPunto g_posti[PUNTI_MAX];
bool g_punti_ora = false; // nell'ultimo fotogramma c'erano fuochi con l'ombra (servono gli sprite anche senza sole)
unsigned g_punti_disegnati = 0; // per il diario

void disegna_posto(UINT p)
{
	const PostoPunto& P = g_posti[p];
	ID3D11ShaderResourceView* niente = nullptr;
	g.ctx->PSSetShaderResources(7, 1, &niente);
	D3D11_VIEWPORT v = { 0, 0, static_cast<float>(PUNTI_LATO), static_cast<float>(PUNTI_LATO), 0, 1 };
	g.ctx->RSSetViewports(1, &v);
	g.ctx->RSSetState(r.raster_ombra);
	g.ctx->OMSetDepthStencilState(stato_zeta(true, true, D3DCMP_LESS), 0);
	g.ctx->IASetInputLayout(r.lay_ombra);
	g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	g.ctx->VSSetShader(r.vs_ombra_punto, nullptr, 0);
	g.ctx->VSSetConstantBuffers(3, 1, &r.cb_faccia);
	g.ctx->PSSetConstantBuffers(2, 1, &r.cb_ombra);
	float rif_ora = -2.0f; // -1 = gruppo senza texture
	for (int f = 0; f < 6; ++f) {
		struct { float luce[4]; int faccia[4]; } c = { { P.p[0], P.p[1], P.p[2], P.p[3] }, { f, P.oggetto, 0, 0 } };
		g.ctx->UpdateSubresource(r.cb_faccia, 0, nullptr, &c, 0, 0);
		ID3D11DepthStencilView* dsv = r.dsv_punti[p * 6 + f];
		g.ctx->OMSetRenderTargets(0, nullptr, dsv);
		g.ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
		if (!P.piccola)
			ombre_disegna_modelli(rif_ora, true);
	}
	g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
	ID3D11ShaderResourceView* n0 = nullptr;
	g.ctx->PSSetShaderResources(0, 1, &n0);
	if (++g_punti_disegnati <= 40)
		pnt_log("ombre dei fuochi: posto %u disegnato, luce (%.1f, %.1f, %.1f) raggio %.1f", p, P.p[0], P.p[1], P.p[2], P.p[3]);
}

// voce Shadow quality (Low, Medium, High): quanti fuochi, i piu' vicini, fanno l'ombra di personaggi e mostri
int qualita_ombre()
{
	int q = pnt_impostazione("luci_qualita");
	return q < 0 ? 0 : (q > 2 ? 2 : q);
}
const int SPRITE_POSTI[3] = { 2, 4, static_cast<int>(PUNTI_MAX) };

// facce del cubo che un rettangolo (6 vertici) puo' toccare: fuori dai 4 lati della piramide della faccia non si vede.
// Uno sprite ne tocca quasi sempre 1 o 2 su 6: si risparmiano i disegni delle altre
unsigned facce_toccate(const VOmbra* v, const float* luce)
{
	unsigned fuori[6] = { 31, 31, 31, 31, 31, 31 }; // per faccia: lati (e dietro) da cui stanno fuori tutti i vertici
	for (int k = 0; k < 6; ++k) {
		float d[3] = { v[k].x - luce[0], v[k].y - luce[1], v[k].z - luce[2] };
		for (int f = 0; f < 6; ++f) {
			float ma = (f & 1) ? -d[f / 2] : d[f / 2], a = d[(f / 2 + 1) % 3], b = d[(f / 2 + 2) % 3];
			fuori[f] &= (ma <= 0.0f ? 1u : 0u) | (a > ma ? 2u : 0u) | (a < -ma ? 4u : 0u) | (b > ma ? 8u : 0u) |
				(b < -ma ? 16u : 0u);
		}
	}
	unsigned facce = 0;
	for (int f = 0; f < 6; ++f)
		if (!fuori[f])
			facce |= 1u << f;
	return facce;
}

// personaggi e mostri visti da ogni fuoco con un posto (passo 2): cartoncini girati verso il fuoco, a ogni fotogramma
void disegna_sprite_punti(const int* posti, int n)
{
	static bool vuota[PUNTI_MAX]; // la mappa del posto e' gia' vuota
	int tutti = n;
	n = (std::min)(n, SPRITE_POSTI[qualita_ombre()]);
	// si costruiscono in memoria normale: quella del buffer non si puo' rileggere
	static std::vector<VOmbra> vv;
	UINT max = r.vb_sprite_dim / sizeof(VOmbra), pos = 0;
	UINT inizio[PUNTI_MAX], quanti[PUNTI_MAX];
	if (vv.size() < max)
		vv.resize(max);
	for (int i = 0; i < n; ++i) {
		inizio[i] = pos;
		quanti[i] = ombre_sprite_costruisci(vv.data() + pos, max - pos, g_posti[posti[i]].p);
		pos += quanti[i];
	}
	if (pos) {
		D3D11_MAPPED_SUBRESOURCE m;
		if (FAILED(g.ctx->Map(r.vb_sprite_punti, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
			return;
		memcpy(m.pData, vv.data(), pos * sizeof(VOmbra));
		g.ctx->Unmap(r.vb_sprite_punti, 0);
	}
	ID3D11ShaderResourceView* niente = nullptr;
	g.ctx->PSSetShaderResources(8, 1, &niente);
	D3D11_VIEWPORT v = { 0, 0, static_cast<float>(PUNTI_LATO), static_cast<float>(PUNTI_LATO), 0, 1 };
	g.ctx->RSSetViewports(1, &v);
	g.ctx->RSSetState(r.raster_ombra);
	g.ctx->OMSetDepthStencilState(stato_zeta(true, true, D3DCMP_LESS), 0);
	g.ctx->IASetInputLayout(r.lay_ombra);
	g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	g.ctx->VSSetShader(r.vs_ombra_punto, nullptr, 0);
	g.ctx->VSSetConstantBuffers(3, 1, &r.cb_faccia);
	g.ctx->PSSetConstantBuffers(2, 1, &r.cb_ombra);
	g.ctx->PSSetShader(r.ps_ombra, nullptr, 0);
	float c[4] = { 100.0f, 0, 0, 0 }; // come per il sole: ombra dove il disegno e' abbastanza pieno
	g.ctx->UpdateSubresource(r.cb_ombra, 0, nullptr, c, 0, 0);
	UINT passo = sizeof(VOmbra), zero = 0;
	g.ctx->IASetVertexBuffers(0, 1, &r.vb_sprite_punti, &passo, &zero);
	static std::vector<unsigned char> facce;
	for (int i = 0; i < tutti; ++i) {
		UINT p = posti[i];
		UINT quad = i < n ? quanti[i] / 6 : 0;
		if (quad || !vuota[p])
			for (int f = 0; f < 6; ++f)
				g.ctx->ClearDepthStencilView(r.dsv_punti2[p * 6 + f], D3D11_CLEAR_DEPTH, 1.0f, 0);
		vuota[p] = quad == 0;
		if (!quad)
			continue;
		const PostoPunto& P = g_posti[p];
		facce.resize(quad);
		for (UINT k = 0; k < quad; ++k)
			facce[k] = static_cast<unsigned char>(facce_toccate(vv.data() + inizio[i] + k * 6, P.p));
		for (int f = 0; f < 6; ++f) {
			bool pronta = false;
			UINT k = 0;
			while (k < quad) { // un disegno per texture (6 vertici per sprite, nell'ordine di g_sprite)
				if (!(facce[k] >> f & 1)) {
					++k;
					continue;
				}
				UINT j = k + 1;
				while (j < quad && (facce[j] >> f & 1) && g_sprite[j].srv == g_sprite[k].srv && g_sprite[j].camp == g_sprite[k].camp)
					++j;
				if (!pronta) {
					pronta = true;
					struct { float luce[4]; int faccia[4]; } cf = { { P.p[0], P.p[1], P.p[2], P.p[3] }, { f, -1, 0, 0 } };
					g.ctx->UpdateSubresource(r.cb_faccia, 0, nullptr, &cf, 0, 0);
					g.ctx->OMSetRenderTargets(0, nullptr, r.dsv_punti2[p * 6 + f]);
				}
				g.ctx->PSSetShaderResources(0, 1, &g_sprite[k].srv);
				g.ctx->PSSetSamplers(0, 1, &g_sprite[k].camp);
				g.ctx->Draw((j - k) * 6, inizio[i] + k * 6);
				k = j;
			}
		}
	}
	g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
	g.ctx->PSSetShaderResources(0, 1, &niente);
}

// prepara il cbuffer b4 di ps_luci; true = almeno un fuoco con l'ombra
bool ombre_punti()
{
	if (!r.vs_ombra_punto)
		return false;
	PuntiCb cb;
	memset(&cb, 0, sizeof(cb));
	for (int& s : cb.slot)
		s = -1;
	float forza = pnt_impostazione("luci_ombre_fuochi") / 100.0f;
	int usati = 0;
	int attivi[PUNTI_MAX];
	if (forza > 0.0f && g_ombra_totale && g_mondo.info[0] == 2) {
		ombre_carica_vb();
		++g.generazione;
		// Un fuoco nostro (non di Gravity, acceso, non minuscolo) illumina SOLO con la sua ombra pronta: senza, la sua luce
		// passava attraverso i muri (fuochi oltre i PUNTI_MAX piu' vicini, e per qualche fotogramma ogni fuoco che
		// riceveva un posto nuovo: lampi, Simone 09/12/2026). A comparire e sparire piano (OMBRA_COMPARE) e' la luce del
		// fuoco, non la sua ombra; un posto passa a un altro fuoco solo quando la luce del suo si e' spenta del tutto.
		// slot: -1 = luce senza ombra (di Gravity, minuscola), -2 = fuoco senza ombra pronta (non illumina)
		int n = (std::min)(g_mondo.info[1], static_cast<int>(MAX_LUCI));
		auto stesso = [](const float* a, const float* b) {
			return fabsf(a[0] - b[0]) < 0.5f && fabsf(a[1] - b[1]) < 0.5f && fabsf(a[2] - b[2]) < 0.5f && fabsf(a[3] - b[3]) < 0.5f;
		};
		int fuochi[MAX_LUCI], nf = 0;   // luci con l'ombra, in ordine di distanza dal punto guardato
		int posto_di[MAX_LUCI];         // per ogni fuoco il suo posto (-1 = nessuno)
		bool dei_fuochi[PUNTI_MAX] = {}; // il posto appartiene a un fuoco ancora mandato allo shader
		// Le luci piccole (candele, lampade al muro: illuminano sempre) prendono i posti che i fuochi lasciano liberi e
		// fanno la sola ombra di personaggi e mostri: niente ombre dei mobili, niente luci spente (Simone, 10/12/2026:
		// nel castello di Prontera e nella torre di Geffen il personaggio non aveva ombra)
		// Le luci delle aree a terra (Fire Wall, Sanctuary...: luci piccole) vengono prima di tutto (giro 0, al massimo
		// AREE_POSTI): sono dove si combatte, e dopo i fuochi in pay_dun00 restavano senza posto o senza ombre degli
		// sprite (SPRITE_POSTI), Simone 12/12/2026. Poi i fuochi (giro 1), poi le altre luci piccole (giro 2).
		const int AREE_POSTI = 2;
		int aree = 0;
		bool presa[MAX_LUCI] = {};
		for (int giro = 0; giro < 3; ++giro)
		for (int k = 0; k < n; ++k) {
			const float* c = g_mondo.luci_col[k];
			int classe = g_luci_area[k] ? 0 : g_luci_senza_ombra[k] ? 2 : 1;
			if (presa[k] || g_luci_mobile[k])
				continue; // luci che si muovono a ogni fotogramma (spiriti): niente ombra, la mappa andrebbe rifatta sempre
			if (classe == 0 && giro == 2)
				classe = 2; // aree oltre AREE_POSTI: come le altre luci piccole
			if ((c[3] < 0.0f && !(g_ombre_gravita && giro == 2)) || c[0] + c[1] + c[2] < 0.05f || g_mondo.luci_pos[k][3] < 4.0f || classe != giro ||
				(giro == 0 && aree >= AREE_POSTI))
				continue; // luci di Gravity (gia' nella lightmap), lampioni spenti, luci minuscole: senza ombra
			if (giro == 0)
				++aree;
			presa[k] = true;
			// l'ombra parte dal punto della luce: per i fuochi il centro della fiamma (projectnt_luci.txt)
			posto_di[nf] = -1;
			for (UINT p = 0; p < PUNTI_MAX; ++p)
				if (!dei_fuochi[p] && g_posti[p].valido && stesso(g_posti[p].luce, g_mondo.luci_pos[k])) {
					posto_di[nf] = static_cast<int>(p);
					dei_fuochi[p] = true;
					break;
				}
			cb.slot[k] = giro == 1 ? -2 : -1; // un fuoco senza posto non illumina; le luci piccole si'
			fuochi[nf++] = k;
		}
		ULONGLONG ora = GetTickCount64();
		static ULONGLONG prima = 0;
		float dt = prima ? (std::min)(0.1f, (ora - prima) / 1000.0f) : 0.0f;
		prima = ora;
		// i primi PUNTI_MAX fuochi vogliono un posto: prima uno vuoto o di una luce non piu' mandata, poi uno di un fuoco
		// piu' lontano gia' spento del tutto
		for (int i = 0; i < nf && i < static_cast<int>(PUNTI_MAX); ++i) {
			if (posto_di[i] >= 0)
				continue;
			int libero = -1;
			for (UINT p = 0; p < PUNTI_MAX; ++p)
				if (!dei_fuochi[p] && (libero < 0 || g_posti[p].usato < g_posti[libero].usato))
					libero = static_cast<int>(p);
			if (libero < 0)
				for (int j = nf - 1; j >= static_cast<int>(PUNTI_MAX); --j)
					if (posto_di[j] >= 0 && g_posti[posto_di[j]].forza <= 0.0f) {
						libero = posto_di[j];
						posto_di[j] = -1;
						break;
					}
			if (libero < 0)
				continue; // si liberera' quando un fuoco lontano si sara' spento
			dei_fuochi[libero] = true;
			posto_di[i] = libero;
			PostoPunto& P = g_posti[libero];
			memcpy(P.luce, g_mondo.luci_pos[fuochi[i]], sizeof(P.luce));
			memcpy(P.p, P.luce, sizeof(P.p));
			// luci di Gravity (mappe di ombre_dipinte): l'ombra parte piu' in alto, sopra le teste (vedi g_luci_ombra_y)
			float oy = g_luci_ombra_y[fuochi[i]];
			if (std::isfinite(oy) && oy < P.p[1]) {
				P.p[3] += P.p[1] - oy;
				P.p[1] = oy;
			}
			P.oggetto = g_luci_oggetto[fuochi[i]];
			P.piccola = g_luci_senza_ombra[fuochi[i]];
			P.valido = true;
			P.pronto = false;
			P.forza = 0.0f;
		}
		int disegnati = 0;
		for (int i = 0; i < nf; ++i) {
			if (posto_di[i] < 0)
				continue;
			PostoPunto& P = g_posti[posto_di[i]];
			if (P.piccola ? !P.pronto : !P.pronto || P.versione != g_ombra_versione) {
				if (!P.piccola && disegnati >= 2) {
					if (!P.pronto)
						continue; // al prossimo fotogramma: intanto il fuoco non illumina
					// mappe vecchie (cambiati i modelli): si usano ancora finche' non tocca a lui
				} else {
					disegna_posto(static_cast<UINT>(posto_di[i]));
					disegnati += P.piccola ? 0 : 1; // (senza modelli: solo svuotata)
					P.pronto = true;
					P.versione = g_ombra_versione;
				}
			}
			bool voluto = i < static_cast<int>(PUNTI_MAX);
			P.usato = ora;
			P.forza = voluto ? (std::min)(1.0f, P.forza + dt / OMBRA_COMPARE) : (std::max)(0.0f, P.forza - dt / OMBRA_COMPARE);
			if (P.forza <= 0.0f)
				continue;
			cb.forza[posto_di[i]] = P.piccola ? -P.forza : P.forza;
			cb.slot[fuochi[i]] = posto_di[i];
			memcpy(cb.pos[posto_di[i]], P.p, sizeof(P.p));
			attivi[usati++] = posto_di[i];
		}
		if (usati) // anche senza sprite: svuota le mappe del fotogramma prima
			disegna_sprite_punti(attivi, usati);
	}
	g_punti_ora = usati > 0;
	cb.par[0] = forza;
	cb.par[1] = 0.5f; // spostamento lungo la normale (unita' del mondo)
	cb.par[2] = 0.7f; // quanto le ombre dei fuochi scuriscono anche la luce della mappa vicino al fuoco (0,5 -> 0,7:
	                  // Simone, 09/12/2026, ombre piu' scure come in Legends of Old Prontera)
	cb.par[3] = qualita_ombre() < 2 ? 1.0f : 0.0f; // Low e Medium: bordi piu' netti
	g.ctx->UpdateSubresource(r.cb_punti, 0, nullptr, &cb, 0, 0);
	return usati > 0;
}

// mappe delle ombre (dal sole): bit 1 = modelli, bit 2 = personaggi e mostri
int ombre_disegna()
{
	if (!r.vs_ombra || g_mondo.sole[3][0] <= 0.0f)
		return 0; // gli sprite li svuota disegna_luci (servono anche ai fuochi)
	int fatte = 0;
	ombre_carica_vb();
	UINT n_sprite = 0;
	if (!g_sprite.empty()) {
		D3D11_MAPPED_SUBRESOURCE m;
		if (SUCCEEDED(g.ctx->Map(r.vb_sprite, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
			n_sprite = ombre_sprite_costruisci(static_cast<VOmbra*>(m.pData), r.vb_sprite_dim / sizeof(VOmbra), nullptr);
			g.ctx->Unmap(r.vb_sprite, 0);
		}
	}
	++g.generazione;
	ID3D11ShaderResourceView* niente[2] = {};
	g.ctx->PSSetShaderResources(5, 2, niente);
	D3D11_VIEWPORT v = { 0, 0, static_cast<float>(OMBRE_LATO), static_cast<float>(OMBRE_LATO), 0, 1 };
	g.ctx->RSSetViewports(1, &v);
	g.ctx->RSSetState(r.raster_ombra);
	g.ctx->OMSetDepthStencilState(stato_zeta(true, true, D3DCMP_LESS), 0);
	g.ctx->IASetInputLayout(r.lay_ombra);
	g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	UINT passo = sizeof(VOmbra), zero = 0;
	g.ctx->VSSetShader(r.vs_ombra, nullptr, 0);
	g.ctx->VSSetConstantBuffers(1, 1, &r.mondo);
	g.ctx->PSSetConstantBuffers(2, 1, &r.cb_ombra);
	g.ctx->UpdateSubresource(r.mondo, 0, nullptr, &g_mondo, 0, 0);
	float rif_ora = -1.0f;
	auto rif = [&](float x) {
		if (x != rif_ora) {
			float c[4] = { x, 0, 0, 0 };
			g.ctx->UpdateSubresource(r.cb_ombra, 0, nullptr, c, 0, 0);
			rif_ora = x;
		}
	};
	if (g_ombra_totale) {
		// a telecamera ferma l'ombra degli edifici non cambia: si tiene la mappa del fotogramma prima
		static float sole_prima[3][4];
		static unsigned versione_prima = 0;
		if (versione_prima != g_ombra_versione || memcmp(sole_prima, g_mondo.sole, sizeof(sole_prima)) != 0) {
			g.ctx->OMSetRenderTargets(0, nullptr, r.dsv_ombra);
			g.ctx->ClearDepthStencilView(r.dsv_ombra, D3D11_CLEAR_DEPTH, 1.0f, 0);
			ombre_disegna_modelli(rif_ora);
			versione_prima = g_ombra_versione;
			memcpy(sole_prima, g_mondo.sole, sizeof(sole_prima));
		}
		fatte |= 1;
	}
	if (n_sprite) {
		g.ctx->OMSetRenderTargets(0, nullptr, r.dsv_ombra2);
		g.ctx->ClearDepthStencilView(r.dsv_ombra2, D3D11_CLEAR_DEPTH, 1.0f, 0);
		g.ctx->IASetVertexBuffers(0, 1, &r.vb_sprite, &passo, &zero);
		g.ctx->PSSetShader(r.ps_ombra, nullptr, 0);
		rif(100.0f); // sprite: ombra dove il disegno e' abbastanza pieno
		UINT i = 0;
		while (i < n_sprite) { // un disegno per texture (sprite di fila con la stessa texture insieme)
			size_t si = i / 6;
			UINT j = i + 6;
			while (j < n_sprite && g_sprite[j / 6].srv == g_sprite[si].srv && g_sprite[j / 6].camp == g_sprite[si].camp)
				j += 6;
			g.ctx->PSSetShaderResources(0, 1, &g_sprite[si].srv);
			g.ctx->PSSetSamplers(0, 1, &g_sprite[si].camp);
			g.ctx->Draw(j - i, i);
			i = j;
		}
		fatte |= 2;
	}
	g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
	ID3D11ShaderResourceView* n0 = nullptr;
	g.ctx->PSSetShaderResources(0, 1, &n0);
	g_diag_ombra_v += static_cast<unsigned>(g_ombra_totale);
	g_diag_ombra_lotti += static_cast<unsigned>(g_ombra_gruppi.size());
	g_diag_sprite += static_cast<unsigned>(g_sprite.size());
	++g_diag_ombra_fot;
	return fatte;
}

// shader delle luci su tutto il bersaglio: legge "colore" (t3) e la seconda immagine (t4), poi la svuota
void disegna_luci(ID3D11ShaderResourceView* colore, ID3D11RenderTargetView* rtv, UINT w, UINT h)
{
	++g.generazione; // il dispositivo dimentica gli stati: li rimette al prossimo disegno
	Cronometro cl(&g_mis.luci);
	mis_ts(1);
	int ombre;
	{
		Cronometro co(&g_mis.ombre);
		ombre = ombre_disegna();
		ombre_punti();
		ombre_sprite_svuota();
	}
	mis_ts(2);
	g_mondo.sole[3][3] = static_cast<float>(ombre);
	g.ctx->UpdateSubresource(r.mondo, 0, nullptr, &g_mondo, 0, 0);
	g.ctx->OMSetRenderTargets(1, &rtv, nullptr);
	D3D11_VIEWPORT v = { 0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1 };
	g.ctx->RSSetViewports(1, &v);
	D3D11_RECT f = { 0, 0, static_cast<LONG>(w), static_cast<LONG>(h) };
	g.ctx->RSSetScissorRects(1, &f);
	g.ctx->RSSetState(stato_raster(D3DCULL_NONE, D3DFILL_SOLID));
	float zero[4] = {};
	g.ctx->OMSetBlendState(stato_blend(false, D3DBLEND_ONE, D3DBLEND_ZERO, D3D11_COLOR_WRITE_ENABLE_ALL), zero, 0xFFFFFFFF);
	g.ctx->OMSetDepthStencilState(stato_zeta(false, false, D3DCMP_ALWAYS), 0);
	g.ctx->IASetInputLayout(nullptr);
	g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	g.ctx->VSSetShader(r.vs_strato, nullptr, 0);
	g.ctx->PSSetShader(r.ps_luci, nullptr, 0);
	g.ctx->PSSetConstantBuffers(1, 1, &r.mondo);
	ID3D11ShaderResourceView* srv[7] = { colore, si2.srv, (ombre & 1) ? r.srv_ombra : nullptr,
		(ombre & 2) ? r.srv_ombra2 : nullptr, r.srv_punti, r.srv_punti2, si2.srv_eff };
	g.ctx->PSSetShaderResources(3, 7, srv);
	g.ctx->PSSetSamplers(2, 1, &r.cmp_ombra);
	g.ctx->PSSetSamplers(3, 1, &r.cmp_punti);
	g.ctx->PSSetConstantBuffers(4, 1, &r.cb_punti);
	g.ctx->Draw(3, 0);
	ID3D11ShaderResourceView* niente[7] = {};
	g.ctx->PSSetShaderResources(3, 7, niente);
	g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
	si2_svuota();
	si2.scritta = false;
}

// copia del fotogramma da leggere mentre lo shader scrive sul fotogramma stesso
ID3D11ShaderResourceView* copia_di(Superficie* b)
{
	D3D11_TEXTURE2D_DESC d;
	b->tex->GetDesc(&d);
	if (g_copia.tex == nullptr || g_copia.d.Width != d.Width || g_copia.d.Height != d.Height ||
		g_copia.d.Format != d.Format || g_copia.d.MipLevels != d.MipLevels) {
		if (g_copia.srv) g_copia.srv->Release();
		if (g_copia.tex) g_copia.tex->Release();
		g_copia = CopiaFotogramma();
		D3D11_TEXTURE2D_DESC c = d;
		c.Usage = D3D11_USAGE_DEFAULT;
		c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		c.CPUAccessFlags = 0;
		c.MiscFlags = 0;
		D3D11_SHADER_RESOURCE_VIEW_DESC sd;
		b->srv->GetDesc(&sd);
		if (FAILED(g.dev->CreateTexture2D(&c, nullptr, &g_copia.tex)) ||
			FAILED(g.dev->CreateShaderResourceView(g_copia.tex, &sd, &g_copia.srv))) {
			log_una_volta("copia_luci", "copia del fotogramma per le luci non creata");
			if (g_copia.tex) g_copia.tex->Release();
			g_copia = CopiaFotogramma();
			return nullptr;
		}
		g_copia.d = d;
	}
	g.ctx->CopyResource(g_copia.tex, b->tex);
	return g_copia.srv;
}

void luci_prima_interfaccia(Superficie* b)
{
	if (!g_passata || g_fatta || !g_mondo_visto || !si2.scritta || b == nullptr || b != si2.bersaglio || !b->tex ||
		!b->rtv || !b->srv || !r.ps_luci || !si2.srv)
		return;
	ID3D11ShaderResourceView* srv = copia_di(b);
	if (srv == nullptr)
		return;
	g_mondo.info[3] = 1; // qui non c'e' ancora interfaccia: la notte scurisce anche il cielo e i pixel senza tipo
	g.ctx->UpdateSubresource(r.mondo, 0, nullptr, &g_mondo, 0, 0);
	disegna_luci(srv, b->rtv, b->larghezza, b->altezza);
	g_mondo.info[3] = 0;
	g_fatta = true;
	++g_diag_prima;
	b->gpu_nuova = true;
}

class Direct3D : public IDirect3D7 {
public:
	explicit Direct3D(DirectDraw* dd_) : dd(dd_) {}
	PNT_IUNKNOWN
	STDMETHOD(EnumDevices)(LPD3DENUMDEVICESCALLBACK7, LPVOID) override;
	STDMETHOD(CreateDevice)(REFCLSID, LPDIRECTDRAWSURFACE7, LPDIRECT3DDEVICE7*) override;
	STDMETHOD(CreateVertexBuffer)(LPD3DVERTEXBUFFERDESC, LPDIRECT3DVERTEXBUFFER7*, DWORD) override;
	STDMETHOD(EnumZBufferFormats)(REFCLSID, LPD3DENUMPIXELFORMATSCALLBACK, LPVOID) override;
	STDMETHOD(EvictManagedTextures)() override;

	volatile LONG rif = 1;
	DirectDraw* dd;
};

Direct3D* crea_direct3d(DirectDraw* dd)
{
	auto d = new Direct3D(dd);
	d->rif = 0; // il primo AddRef lo fa QueryInterface
	return d;
}

HRESULT Direct3D::QueryInterface(REFIID i, LPVOID* out)
{
	if (out == nullptr)
		return E_POINTER;
	if (i == IID_D3D7 || i == IID_UNK) {
		AddRef();
		*out = static_cast<IDirect3D7*>(this);
		return S_OK;
	}
	return dd->QueryInterface(i, out);
}
ULONG Direct3D::AddRef() { return InterlockedIncrement(&rif); }
ULONG Direct3D::Release()
{
	LONG n = InterlockedDecrement(&rif);
	return n > 0 ? static_cast<ULONG>(n) : 0; // resta: lo tiene DirectDraw
}

HRESULT Direct3D::EnumDevices(LPD3DENUMDEVICESCALLBACK7 cb, LPVOID ctx)
{
	if (cb == nullptr)
		return DDERR_INVALIDPARAMS;
	struct { const GUID* tipo; const char* descrizione; const char* nome; } elenco[] = {
		{ &IID_RGB, "Microsoft Direct3D RGB Software Emulation", "RGB Emulation" },
		{ &IID_HAL, "Microsoft Direct3D Hardware acceleration through Direct3D HAL", "Direct3D HAL" },
		{ &IID_TNL, "Microsoft Direct3D Hardware Transform and Lighting acceleration capable device", "Direct3D T&L HAL" },
	};
	for (auto& e : elenco) {
		D3DDEVICEDESC7 d;
		descrizione_dispositivo(d, *e.tipo);
		if (cb(const_cast<char*>(e.descrizione), const_cast<char*>(e.nome), &d, ctx) == D3DENUMRET_CANCEL)
			break;
	}
	return D3D_OK;
}

// La coda a +0xd0 e' gia' ordinata per profondita'. Invece di separare pietre e ghiaccio
// (cambierebbe la trasparenza), porta sul vertice quale delle due texture usare.
namespace {
// Formato 0x1c4 e pacchetti letti dal ciclo del client a 0x4e85c1.
struct VerticeCampo {
	float x, y, z, rhw;
	DWORD colore, speculare;
	float u, v;
};
struct FacciaCampo {
	const VerticeCampo* vertici;
	int n;
	struct Trama { DWORD dati[3]; Superficie* superficie; } *trama;
	void* indici;
	int n_indici;
	DWORD stato[4];
	DWORD tipo;
};
struct VoceCampo {
	float z; const FacciaCampo* faccia;
	Superficie* superficie() const { return faccia->trama->superficie; }
};
struct VerticeDoppio { VerticeCampo vertice; float seconda, zero; };
static_assert(sizeof(VerticeCampo) == 32 && sizeof(VerticeDoppio) == 40 && sizeof(VoceCampo) == 8);
static_assert(offsetof(FacciaCampo, tipo) == 0x24 && offsetof(FacciaCampo::Trama, superficie) == 12);
Dispositivo* dispositivo_campo = nullptr;

// Solo i quattro indirizzi di ogni particella 0x75 vista nel fotogramma.
// Una serie di collisioni lascia il disegno al client. Nessun puntatore conservato tra fotogrammi.
const void* facce_campo[8192];
bool campo_attivo = false;
bool campo_abilitato = false;

const void** posto_campo(const void* v)
{
	unsigned posto = (reinterpret_cast<uintptr_t>(v) * 2654435769u) >> 19;
	for (unsigned i = 0; i < 12; ++i) {
		auto& p = facce_campo[(posto + i) & 8191];
		if (!p || p == v)
			return &p;
	}
	return nullptr;
}

bool nel_campo(const FacciaCampo& f)
{
	if (f.n != 3 || f.n_indici || f.tipo != D3DPT_TRIANGLELIST || !f.vertici ||
	    !f.trama)
		return false;
	auto posto = posto_campo(f.vertici);
	if (!posto || *posto != f.vertici || !f.trama->superficie)
		return false;
	bool noto;
	return ombre_attore_di(f.vertici->x, f.vertici->y, &noto) == PNT_PEZZO_EFFETTO;
}
}

const VoceCampo* Dispositivo::disegna_campo(const VoceCampo* inizio, const VoceCampo* fine)
{
	if (tss[1][D3DTSS_COLOROP] != D3DTOP_DISABLE || rs[D3DRENDERSTATE_FILLMODE] != D3DFILL_SOLID ||
	    !rs[D3DRENDERSTATE_ALPHABLENDENABLE] || !nel_campo(*inizio->faccia))
		return nullptr;

	BloccoGpu blocco;
	// Se manca una risorsa, evita di ricopiare il resto della coda a ogni triangolo.
	auto rinuncia = []() -> const VoceCampo* {
		fine_campo();
		return nullptr;
	};
	auto pronta = [this](Superficie* t) { return t != bersaglio && t->usa_gpu() && t->srv; };
	const DWORD formato = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX2;
	auto prima = inizio->superficie();
	if (!layout_per(formato).first || !pronta(prima))
		return rinuncia();
	Superficie* seconda = nullptr;
	constexpr unsigned MAX_VERTICI = 3 * 2048;
	static VerticeDoppio dati[MAX_VERTICI];
	auto it = inizio;
	unsigned n = 0;
	while (it != fine && n < MAX_VERTICI) {
		const auto& f = *it->faccia;
		if (it != inizio && !nel_campo(f))
			break;
		auto t = it->superficie();
		if (t != prima && !seconda) {
			if (!pronta(t))
				return rinuncia();
			seconda = t;
		}
		if (t != prima && t != seconda)
			break;
		for (int i = 0; i < 3; ++i)
			dati[n++] = { f.vertici[i], t == prima ? 0.f : 1.f, 0.f };
		++it;
	}
	if (n < 6)
		return nullptr;
	// La fase 1 e' disabilitata. Prendiamo in prestito solo la risorsa dello
	// shader, senza toccare lo stato della seconda fase del client.
	auto precedente = texture[0];
	if (precedente) precedente->AddRef();
	SetTexture(0, prima);
	seconda_campo = seconda ? seconda : prima;
	bool inviato = invia_primitiva(D3DPT_TRIANGLELIST, formato, dati, n);
	seconda_campo = nullptr;
	// Il client ricorda ancora la trama precedente. Ripristinala prima di ripetere il disegno.
	if (!inviato)
		SetTexture(0, precedente);
	if (precedente) precedente->Release();
	if (!inviato)
		return rinuncia();
	// Come nel ciclo originale, lascia impostata l'ultima texture disegnata.
	auto ultima = (it - 1)->superficie();
	if (ultima != prima)
		SetTexture(0, ultima);
	return it - 1;
}

namespace {
const VoceCampo* __fastcall gruppo_campo(char* renderer, const VoceCampo* it)
{
	if (!dispositivo_campo || *reinterpret_cast<IDirect3DDevice7**>(renderer + 0x84) != dispositivo_campo)
		return nullptr;
	auto fine = *reinterpret_cast<const VoceCampo**>(renderer + 0xd4);
	auto ultima = dispositivo_campo->disegna_campo(it, fine);
	if (ultima)
		*reinterpret_cast<FacciaCampo::Trama**>(renderer + 0x54) = ultima->faccia->trama;
	return ultima;
}

// EDI = renderer, ESI = voce corrente. Il client incrementa ESI a 0x4e863a.
// Se il gruppo non e' compatibile ripeti le due istruzioni sostituite.
__declspec(naked) void prossimo_campo()
{
	__asm {
		cmp byte ptr [campo_attivo], 0
		je normale
		mov ecx, edi
		mov edx, esi
		call gruppo_campo
		test eax, eax
		jz normale
		mov esi, eax
		mov eax, 0x4e863a
		jmp eax
	normale:
		mov ebx, [esi + 4]
		mov ecx, [ebx + 8]
		mov eax, 0x4e85c7
		jmp eax
	}
}
}

void avvio_campo()
{
	const uint8_t inizio[] = { 0x8b, 0x5e, 4, 0x8b, 0x4b, 8 };
	const uint8_t fine[] = { 0x83, 0xc6, 8, 0x3b, 0xb7, 0xd4, 0, 0, 0, 0x0f, 0x85, 0x78, 0xff, 0xff, 0xff };
	const uint8_t tipo[] = { 0x8b, 0x87, 0xd0, 1, 0, 0 };
	const uint8_t disegno[] = { 0x50, 0xff, 0x33, 0x8b, 1, 0x68, 0xc4, 1, 0, 0, 0xff, 0x73, 0x24, 0x51, 0xff, 0x50, 0x64 };
	if (!pnt_byte_attesi(0x4e8621, disegno) ||
	    !pnt_byte_attesi(0x4e863a, fine) ||
	    !pnt_byte_attesi(0x6addf5, tipo)) {
		pnt_log("Gravitation Field: ciclo inatteso, resta il disegno originale");
		return;
	}
	campo_abilitato = pnt_aggancia(0x4e85c1, inizio, sizeof(inizio), reinterpret_cast<void*>(&prossimo_campo),
	                             "Gravitation Field (disegno)") != nullptr;
}

void fine_campo()
{
	if (campo_attivo)
		memset(facce_campo, 0, sizeof(facce_campo));
	campo_attivo = false;
}

void segna_campo(const char* prim)
{
	if (!campo_abilitato || !dispositivo_campo || *reinterpret_cast<const int*>(prim + 0x1d0) != 0x75)
		return;
	for (int i = 0; i < PNT_FACCE_GRAVITATION; ++i) {
		auto v = prim + 0x2210 + i * 0x6c;
		if (auto posto = posto_campo(v))
			*posto = v;
	}
	campo_attivo = true;
}


HRESULT Direct3D::CreateDevice(REFCLSID tipo, LPDIRECTDRAWSURFACE7 s, LPDIRECT3DDEVICE7* out)
{
	if (out == nullptr || s == nullptr)
		return DDERR_INVALIDPARAMS;
	auto b = static_cast<Superficie*>(s);
	*out = dispositivo_campo = new Dispositivo(this, b);
	pnt_log("motore: dispositivo %s creato su %lux%lu%s", tipo == IID_TNL ? "T&L HAL" : tipo == IID_HAL ? "HAL" : "RGB",
		b->larghezza, b->altezza, b->z ? " con z-buffer" : "");
	return D3D_OK;
}

HRESULT Direct3D::CreateVertexBuffer(LPD3DVERTEXBUFFERDESC, LPDIRECT3DVERTEXBUFFER7*, DWORD) { NON_FATTO("CreateVertexBuffer", DDERR_UNSUPPORTED); }

HRESULT Direct3D::EnumZBufferFormats(REFCLSID, LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx)
{
	if (cb == nullptr)
		return DDERR_INVALIDPARAMS;
	for (Formato f : { F_Z16, F_Z24, F_Z32 }) {
		DDPIXELFORMAT p;
		pixel_format(f, p);
		if (cb(&p, ctx) == D3DENUMRET_CANCEL)
			break;
	}
	return D3D_OK;
}

HRESULT Direct3D::EvictManagedTextures() { return D3D_OK; }

// --- Dispositivo -------------------------------------------------------------------------------------------------------

Dispositivo::Dispositivo(Direct3D* d3d_, Superficie* b) : d3d(d3d_), bersaglio(b)
{
	bersaglio->AddRef();
	rs[D3DRENDERSTATE_ZENABLE] = b->z ? D3DZB_TRUE : D3DZB_FALSE;
	rs[D3DRENDERSTATE_ZWRITEENABLE] = TRUE;
	rs[D3DRENDERSTATE_ZFUNC] = D3DCMP_LESSEQUAL;
	rs[D3DRENDERSTATE_SRCBLEND] = D3DBLEND_ONE;
	rs[D3DRENDERSTATE_DESTBLEND] = D3DBLEND_ZERO;
	rs[D3DRENDERSTATE_CULLMODE] = D3DCULL_CCW;
	rs[D3DRENDERSTATE_FILLMODE] = D3DFILL_SOLID;
	rs[D3DRENDERSTATE_SHADEMODE] = D3DSHADE_GOURAUD;
	rs[D3DRENDERSTATE_ALPHAFUNC] = D3DCMP_ALWAYS;
	rs[D3DRENDERSTATE_TEXTUREPERSPECTIVE] = TRUE;
	rs[D3DRENDERSTATE_LIGHTING] = TRUE;
	rs[D3DRENDERSTATE_TEXTUREFACTOR] = 0xFFFFFFFF;
	for (int s = 0; s < 8; ++s) {
		tss[s][D3DTSS_COLOROP] = s == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
		tss[s][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
		tss[s][D3DTSS_COLORARG2] = D3DTA_CURRENT;
		tss[s][D3DTSS_ALPHAOP] = s == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
		tss[s][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
		tss[s][D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
		tss[s][D3DTSS_TEXCOORDINDEX] = s;
		tss[s][D3DTSS_ADDRESS] = tss[s][D3DTSS_ADDRESSU] = tss[s][D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
		tss[s][D3DTSS_MAGFILTER] = D3DTFG_POINT;
		tss[s][D3DTSS_MINFILTER] = D3DTFN_POINT;
		tss[s][D3DTSS_MIPFILTER] = D3DTFP_NONE;
	}
	vista.dwWidth = b->larghezza;
	vista.dwHeight = b->altezza;
	vista.dvMaxZ = 1.0f;
}

HRESULT Dispositivo::QueryInterface(REFIID i, LPVOID* out)
{
	if (out == nullptr)
		return E_POINTER;
	if (i == IID_DEV7 || i == IID_UNK) {
		AddRef();
		*out = static_cast<IDirect3DDevice7*>(this);
		return S_OK;
	}
	*out = nullptr;
	log_una_volta("devqi", "dispositivo: QueryInterface non gestita");
	return E_NOINTERFACE;
}
ULONG Dispositivo::AddRef() { return InterlockedIncrement(&rif); }
ULONG Dispositivo::Release()
{
	LONG n = InterlockedDecrement(&rif);
	if (n == 0) {
		if (dispositivo_campo == this) dispositivo_campo = nullptr;
		for (auto& t : texture) {
			if (t) t->Release();
			t = nullptr;
		}
		if (bersaglio) bersaglio->Release();
		bersaglio = nullptr;
		BloccoGpu b;
		g.ctx->ClearState();
		delete this;
		return 0;
	}
	return n > 0 ? static_cast<ULONG>(n) : 0;
}

HRESULT Dispositivo::GetCaps(LPD3DDEVICEDESC7 d)
{
	if (d == nullptr)
		return DDERR_INVALIDPARAMS;
	descrizione_dispositivo(*d, IID_HAL);
	return D3D_OK;
}

HRESULT Dispositivo::EnumTextureFormats(LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx)
{
	if (cb == nullptr)
		return DDERR_INVALIDPARAMS;
	for (Formato f : { F_R5G6B5, F_X1R5G5B5, F_A1R5G5B5, F_A4R4G4B4, F_X8R8G8B8, F_A8R8G8B8 }) {
		DDPIXELFORMAT p;
		pixel_format(f, p);
		if (cb(&p, ctx) == D3DENUMRET_CANCEL)
			break;
	}
	return D3D_OK;
}

namespace {
bool luci_mondo_sicuro(Mondo& m)
{
	__try {
		return luci_mondo(m);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}
} // namespace

HRESULT Dispositivo::BeginScene()
{
	// luci delle mappe (motore_luci.cpp): telecamera e luci vicine, una volta per fotogramma
	// voce spenta: il buffer si svuota una volta (prima restava l'ultimo e le luci non si spegnevano)
	static bool accese = false;
	bool ora = motore_luci_servono(); // luci accese o notte (fase 2)
	if ((ora || accese) && r.mondo != nullptr) {
		Mondo& m = g_mondo;
		if (!ora || !luci_mondo_sicuro(m))
			memset(&m, 0, sizeof(m));
		g_passata = m.info[0] == 2;
		// Render degli attori agganciato anche dove nessuna ombra costruisce i cartoncini (dungeon senza fuochi con
		// l'ombra, come moc_pryd03): senza, il dischetto di Gravity non si riconosceva e tornava (Simone, 12/12/2026).
		// Ogni mezzo secondo basta: le classi nuove sono poche e una volta agganciate restano.
		if (g_passata) {
			static DWORD t_classi = 0;
			DWORD ora_t = GetTickCount();
			if (ora_t - t_classi > 500) {
				t_classi = ora_t;
				static float pos[ATTORI_MAX][3];
				static uintptr_t ptr[ATTORI_MAX];
				int n = leggi_attori_seh(pos, ptr, ATTORI_MAX);
				ombre_attori_classi(ptr, n);
			}
		}
		BloccoGpu b;
		g.ctx->UpdateSubresource(r.mondo, 0, nullptr, &m, 0, 0);
	}
	accese = ora;
	if (!ora)
		g_passata = false;
	return D3D_OK;
}
HRESULT Dispositivo::EndScene() { return D3D_OK; }
HRESULT Dispositivo::GetDirect3D(LPDIRECT3D7* out)
{
	if (out == nullptr)
		return DDERR_INVALIDPARAMS;
	d3d->AddRef();
	*out = d3d;
	return D3D_OK;
}

HRESULT Dispositivo::SetRenderTarget(LPDIRECTDRAWSURFACE7 s, DWORD)
{
	auto b = static_cast<Superficie*>(s);
	if (b == nullptr)
		return DDERR_INVALIDPARAMS;
	b->AddRef();
	if (bersaglio) bersaglio->Release();
	bersaglio = b;
	vista.dwX = vista.dwY = 0;
	vista.dwWidth = b->larghezza;
	vista.dwHeight = b->altezza;
	return D3D_OK;
}

HRESULT Dispositivo::GetRenderTarget(LPDIRECTDRAWSURFACE7* out)
{
	if (out == nullptr)
		return DDERR_INVALIDPARAMS;
	*out = bersaglio;
	if (bersaglio) bersaglio->AddRef();
	return D3D_OK;
}

bool Dispositivo::prepara_bersaglio()
{
	// prima usa_gpu: caricando pezzi dalla memoria puo' far partire la passata delle luci (luci_prima_2d), che cambia
	// il contesto
	if (bersaglio == nullptr || !bersaglio->usa_gpu() || bersaglio->rtv == nullptr)
		return false;
	if (generazione != g.generazione) { // lo strato (motore_strato.cpp) o le luci hanno cambiato il contesto
		dimentica();
		generazione = g.generazione;
	}
	ID3D11DepthStencilView* dsv = nullptr;
	Superficie* z = bersaglio->z;
	if (z && z->larghezza >= bersaglio->larghezza && z->altezza >= bersaglio->altezza && z->usa_gpu())
		dsv = z->dsv;
	if (!fissi) {
		g.ctx->VSSetShader(r.vs, nullptr, 0);
		ID3D11Buffer* cbs[2] = { r.cb, r.mondo };
		g.ctx->VSSetConstantBuffers(0, 2, cbs);
		g.ctx->PSSetConstantBuffers(0, 2, cbs);
		g.ctx->GSSetShader(nullptr, nullptr, 0);
		fissi = true;
	}
	// seconda immagine delle luci: solo sul fotogramma del gioco (quello con lo z-buffer)
	// (dopo la passata prima dell'interfaccia non serve piu')
	ID3D11RenderTargetView* rt1 = (g_passata && !g_fatta && dsv != nullptr) ? si2_per(bersaglio) : nullptr;
	if (bersaglio->rtv != a_rtv || dsv != a_dsv || rt1 != a_rt1) {
		// una texture che diventa bersaglio non puo' restare anche fra le texture lette
		ID3D11ShaderResourceView* niente[2] = {};
		g.ctx->PSSetShaderResources(0, 2, niente);
		a_srv[0] = a_srv[1] = nullptr;
		ID3D11RenderTargetView* rtv[3] = { bersaglio->rtv, rt1, rt1 ? si2.rtv_eff : nullptr };
		g.ctx->OMSetRenderTargets(rt1 ? 3 : 1, rtv, dsv);
		a_rt1 = rt1;
		D3D11_VIEWPORT v = { 0, 0, static_cast<float>(bersaglio->larghezza), static_cast<float>(bersaglio->altezza), 0, 1 };
		g.ctx->RSSetViewports(1, &v);
		a_rtv = bersaglio->rtv;
		a_dsv = dsv;
		par_valido = false;
	}
	if (rt1) {
		si2.scritta = true;
		++g_diag_disegni;
		++g_diag_fot;
	}
	return true;
}

void Dispositivo::forbice(const RECT& f)
{
	if (EqualRect(&f, &a_forbice))
		return;
	a_forbice = f;
	D3D11_RECT d = f;
	g.ctx->RSSetScissorRects(1, &d);
}

bool Dispositivo::prepara_disegno()
{
	if (!prepara_bersaglio())
		return false;
	bool x8 = bersaglio->formato == F_X8R8G8B8 || bersaglio->formato == F_R5G6B5 || bersaglio->formato == F_X1R5G5B5;
	// bersaglio senza alfa: l'alfa resta 1 (Direct3D 7 legge 1 come alfa della destinazione, DESTBLEND 7)
	UINT8 maschera = x8 ? (D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE)
	                    : D3D11_COLOR_WRITE_ENABLE_ALL;
	// effetto: nello strato degli effetti, se c'e' (a_rt1) e se il suo modo di fondersi si puo' rifare li'
	bool effetto = luce_propria_ora && a_rt1 != nullptr && blend_da_strato(rs[D3DRENDERSTATE_ALPHABLENDENABLE] != 0,
		rs[D3DRENDERSTATE_SRCBLEND], rs[D3DRENDERSTATE_DESTBLEND]);
	auto b = stato_blend(rs[D3DRENDERSTATE_ALPHABLENDENABLE] != 0, rs[D3DRENDERSTATE_SRCBLEND],
		rs[D3DRENDERSTATE_DESTBLEND], maschera, effetto);
	if (b != a_blend) {
		float zero[4] = {};
		g.ctx->OMSetBlendState(b, zero, 0xFFFFFFFF);
		a_blend = b;
	}
	auto zz = stato_zeta(rs[D3DRENDERSTATE_ZENABLE] != 0, rs[D3DRENDERSTATE_ZWRITEENABLE] != 0, rs[D3DRENDERSTATE_ZFUNC]);
	if (zz != a_zeta) {
		g.ctx->OMSetDepthStencilState(zz, 0);
		a_zeta = zz;
	}
	auto ra = stato_raster(rs[D3DRENDERSTATE_CULLMODE], rs[D3DRENDERSTATE_FILLMODE]);
	// Non consumare la coda con gli stati predefiniti. Il ciclo originale puo' riprovare.
	if (seconda_campo && (!b || !zz || !ra))
		return false;
	if (ra != a_raster) {
		g.ctx->RSSetState(ra);
		a_raster = ra;
	}
	RECT f = { static_cast<LONG>(vista.dwX), static_cast<LONG>(vista.dwY), static_cast<LONG>(vista.dwX + vista.dwWidth),
		static_cast<LONG>(vista.dwY + vista.dwHeight) };
	RECT t = bersaglio->tutta();
	IntersectRect(&f, &f, &t);
	forbice(f);
	if (a_ps != r.ps) {
		g.ctx->PSSetShader(r.ps, nullptr, 0);
		a_ps = r.ps;
	}

	Parametri p = {};
	p.scala[0] = 2.0f / bersaglio->larghezza;
	p.scala[1] = 2.0f / bersaglio->altezza;
	ID3D11ShaderResourceView* srv[2] = {};
	for (int s = 0; s < 2; ++s) {
		Superficie* tx = s == 1 && seconda_campo ? seconda_campo : texture[s];
		if (tx && tx != bersaglio && tx->usa_gpu())
			srv[s] = tx->srv;
		int* fa = s == 0 ? p.f0a : p.f1a;
		int* fb = s == 0 ? p.f0b : p.f1b;
		fa[0] = static_cast<int>(tss[s][D3DTSS_COLOROP]);
		fa[1] = static_cast<int>(tss[s][D3DTSS_COLORARG1]);
		fa[2] = static_cast<int>(tss[s][D3DTSS_COLORARG2]);
		fa[3] = static_cast<int>(tss[s][D3DTSS_ALPHAOP]);
		fb[0] = static_cast<int>(tss[s][D3DTSS_ALPHAARG1]);
		fb[1] = static_cast<int>(tss[s][D3DTSS_ALPHAARG2]);
		fb[2] = static_cast<int>(tss[s][D3DTSS_TEXCOORDINDEX] & 0xFFFF);
		fb[3] = srv[s] != nullptr ? 1 : 0;
		if (s == 0 && seconda_campo) {
			fb[2] = 0; // UV originali anche se il client usa il secondo indice (duplicato per TEX1)
			fb[3] = 2; // due trame nella prima fase, vedi fase() nello shader
		}
		auto c = stato_campionatore(tss[s][D3DTSS_ADDRESSU], tss[s][D3DTSS_ADDRESSV], tss[s][D3DTSS_MAGFILTER],
			tss[s][D3DTSS_MINFILTER]);
		// Le due trame del campo condividono il campionatore della prima fase.
		if (seconda_campo && (!srv[s] || (s == 0 && !c)))
			return false;
		if (c != a_camp[s]) {
			g.ctx->PSSetSamplers(s, 1, &c);
			a_camp[s] = c;
		}
	}
	if (tss[2][D3DTSS_COLOROP] != D3DTOP_DISABLE && tss[1][D3DTSS_COLOROP] != D3DTOP_DISABLE)
		log_una_volta("fase2", "usata la terza fase delle texture: non gestita");
	if (srv[0] != a_srv[0] || srv[1] != a_srv[1]) {
		g.ctx->PSSetShaderResources(0, 2, srv);
		a_srv[0] = srv[0];
		a_srv[1] = srv[1];
	}
	DWORD funzione = rs[D3DRENDERSTATE_ALPHAFUNC];
	p.alfa_test = (rs[D3DRENDERSTATE_ALPHATESTENABLE] && funzione != D3DCMP_ALWAYS) ? static_cast<int>(funzione) : 0;
	p.alfa_rif = static_cast<float>(rs[D3DRENDERSTATE_ALPHAREF] & 0xFF);
	DWORD tf = rs[D3DRENDERSTATE_TEXTUREFACTOR];
	p.fattore[0] = ((tf >> 16) & 255) / 255.0f;
	p.fattore[1] = ((tf >> 8) & 255) / 255.0f;
	p.fattore[2] = (tf & 255) / 255.0f;
	p.fattore[3] = (tf >> 24) / 255.0f;
	if (rs[D3DRENDERSTATE_FOGENABLE]) {
		if (rs[D3DRENDERSTATE_FOGTABLEMODE] != D3DFOG_NONE)
			log_una_volta("nebbia", "nebbia a tabella (%lu): non gestita, uso quella dei vertici",
				rs[D3DRENDERSTATE_FOGTABLEMODE]);
		DWORD nc = rs[D3DRENDERSTATE_FOGCOLOR];
		p.nebbia[0] = ((nc >> 16) & 255) / 255.0f;
		p.nebbia[1] = ((nc >> 8) & 255) / 255.0f;
		p.nebbia[2] = (nc & 255) / 255.0f;
		p.nebbia[3] = motore_nebbia() / 100.0f; // 0 = niente nebbia
	}
	p.varie[0] = rs[D3DRENDERSTATE_SPECULARENABLE] ? 1 : 0;
	// seconda immagine delle luci: la scrivono solo i disegni "normali" (senza blend o con la trasparenza solita);
	// gli effetti che si sommano (fuoco, magie) e le passate che moltiplicano (lightmap, ombre) lasciano quello che c'e'
	{
		DWORD sb = rs[D3DRENDERSTATE_SRCBLEND], db = rs[D3DRENDERSTATE_DESTBLEND];
		bool normale = !rs[D3DRENDERSTATE_ALPHABLENDENABLE] || (sb == D3DBLEND_SRCALPHA && db == D3DBLEND_INVSRCALPHA) ||
			(sb == D3DBLEND_ONE && db == D3DBLEND_ZERO);
		p.varie[1] = normale ? 1 : 0;
	}
	p.varie[2] = rs[D3DRENDERSTATE_ALPHABLENDENABLE] ? 1 : 0; // trasparenza: nella seconda immagine solo i pixel pieni
	// terreno: nel client 2022 e' l'unico disegno del mondo opaco a strisce di triangoli (i modelli sono liste di
	// triangoli, gli sprite strisce con la trasparenza; diario del 08/12/2026 in note_luci.md)
	p.varie[3] = (!rs[D3DRENDERSTATE_ALPHABLENDENABLE] && tipo_ora == D3DPT_TRIANGLESTRIP) ? 1 : 0;
	// sprite: un rettangolo (4 vertici a strisce) con la trasparenza; i vertici pari stanno da una parte, i dispari
	// dall'altra (fase 3c: lo sprite si illumina come un cilindro)
	p.varie2[0] = (rs[D3DRENDERSTATE_ALPHABLENDENABLE] && tipo_ora == D3DPT_TRIANGLESTRIP && n_ora == 4 && ritto_ora) ? 1 : 0;
	p.varie2[1] = alone_ora;
	p.varie2[2] = effetto ? 1 : 0;
	p.varie2[3] = motore_vetro(texture[0]) ? 1 : 0; // vetro di un lampione (si accende di notte)
	if (p.varie2[3]) {
		++g_diag_vetri;
		if (p.varie[3] || p.varie2[0] || p.varie2[2] || !p.f0b[3]) ++g_diag_vetri_esclusi;
	}
	if (!par_valido || memcmp(&p, &a_par, sizeof(p)) != 0) {
		g.ctx->UpdateSubresource(r.cb, 0, nullptr, &p, 0, 0);
		a_par = p;
		par_valido = true;
	}
	return true;
}

bool Dispositivo::carica_vertici(const void* dati, UINT byte, UINT& offset)
{
	if (byte == 0 || byte > r.vb_dim)
		return false;
	D3D11_MAP modo = D3D11_MAP_WRITE_NO_OVERWRITE;
	if (r.vb_nuovo || r.vb_pos + byte > r.vb_dim)
		modo = D3D11_MAP_WRITE_DISCARD;
	D3D11_MAPPED_SUBRESOURCE m;
	if (FAILED(g.ctx->Map(r.vb, 0, modo, 0, &m)))
		return false;
	// Solo un DISCARD riuscito libera l'inizio del buffer per il nuovo invio.
	if (modo == D3D11_MAP_WRITE_DISCARD) {
		r.vb_pos = 0;
		r.vb_nuovo = false;
	}
	memcpy(static_cast<uint8_t*>(m.pData) + r.vb_pos, dati, byte);
	g.ctx->Unmap(r.vb, 0);
	offset = r.vb_pos;
	r.vb_pos = (r.vb_pos + byte + 15) & ~15u;
	return true;
}

HRESULT Dispositivo::DrawPrimitive(D3DPRIMITIVETYPE tipo, DWORD fvf, LPVOID v, DWORD n, DWORD)
{
	invia_primitiva(tipo, fvf, v, n);
	return D3D_OK;
}

// DrawPrimitive conserva l'esito storico. Per saltare le voci della coda serve invece un Draw effettivo.
bool Dispositivo::invia_primitiva(D3DPRIMITIVETYPE tipo, DWORD fvf, LPVOID v, DWORD n)
{
	if (v == nullptr || n == 0)
		return false;
	Cronometro cd(&g_mis.draw);
	++g_mis.n_draw;
	BloccoGpu b;
	auto lay = layout_per(fvf);
	fvf_ora = fvf;
	tipo_ora = static_cast<DWORD>(tipo);
	n_ora = n;
	alone_ora = 0;
	// disegno di un effetto (fiamme, magie): luce propria, la passata delle luci non lo tocca (ombre_attori.cpp)
	luce_propria_ora = 0;
	if ((fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW && n >= 3) {
		const float* f0 = static_cast<const float*>(v);
		bool noto;
		uintptr_t chi = ombre_attore_di(f0[0], f0[1], &noto);
		luce_propria_ora = chi == PNT_PEZZO_EFFETTO ? 1 : 0;
		// particelle del meteo (fiocchi di neve di Lutie): non sono effetti ne' pezzi di un personaggio, ma piccole
		// (lato sotto PARTICELLA) e in aria. Come gli effetti hanno luce propria: la notte le scuriva in dischi blu scuri
		// sul terreno illuminato dai lampioni (Simone, 09/12/2026: di giorno bianche, di notte blu)
		if (!luce_propria_ora && chi == 0 && tipo == D3DPT_TRIANGLESTRIP && n == 4) {
			float w[4][3];
			bool ok = true;
			for (int k = 0; k < 4 && ok; ++k) {
				const float* f = reinterpret_cast<const float*>(static_cast<const uint8_t*>(v) + k * lay.second);
				ok = f[3] > 0.0f && f[3] < 0.05f;
				if (ok)
					mondo_cpu(g_mondo, f[0], f[1], f[3], w[k]);
			}
			float lato = 0.0f;
			for (int a2 = 0; ok && a2 < 4; ++a2)
				for (int b2 = a2 + 1; b2 < 4; ++b2) {
					float dx = w[a2][0] - w[b2][0], dy = w[a2][1] - w[b2][1], dz = w[a2][2] - w[b2][2];
					lato = (std::max)(lato, dx * dx + dy * dy + dz * dz);
				}
			if (ok && lato < PARTICELLA * PARTICELLA)
				luce_propria_ora = 1;
		}
	}
	// sprite (personaggi, mostri, oggetti a terra) = rettangolo ritto nel mondo. Un rettangolo steso (l'acqua, una cella
	// per disegno) e' una superficie: prima contava come sprite e l'acqua delle fogne prendeva la luce "a cilindro" cella
	// per cella, a strisce (Simone, 09/12/2026). Non con la profondita' uguale dei 4 angoli: gli sprite del client 2022
	// non sono girati verso la telecamera (provato: personaggi gialli e con il bordo bianco vicino ai fuochi)
	ritto_ora = 1;
	if (n == 4 && tipo == D3DPT_TRIANGLESTRIP && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW && lay.first != nullptr &&
			rs[D3DRENDERSTATE_ALPHABLENDENABLE])
		ritto_ora = rettangolo_ritto(g_mondo, static_cast<const uint8_t*>(v), lay.second) ? 1 : 0;
	// alone giallo dei fuochi (pay_dun00, diario del 09/12/2026): rettangolo trasparente steso sul terreno, texture
	// 64x64, colore FFF34D con alfa bassa che tremola (1E-23). Lo attenua la voce Display > Map lights > Fire halo.
	if (n == 4 && rs[D3DRENDERSTATE_ALPHABLENDENABLE] && rs[D3DRENDERSTATE_SRCBLEND] == D3DBLEND_SRCALPHA &&
		rs[D3DRENDERSTATE_DESTBLEND] == D3DBLEND_INVSRCALPHA && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW &&
		(fvf & D3DFVF_DIFFUSE) && texture[0] && texture[0]->larghezza == 64 && texture[0]->altezza == 64) {
		DWORD d = *reinterpret_cast<const DWORD*>(static_cast<const uint8_t*>(v) + 16);
		if ((d & 0xFFFFFF) == 0xFFF34D && (d >> 24) < 0x40)
			alone_ora = 1 + motore_alone_fuochi();
	}
	// mondo o interfaccia (rhw del primo vertice, come nello shader): finito il mondo, la passata delle luci
	if (g_passata && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW && bersaglio == si2.bersaglio) {
		float rhw = *reinterpret_cast<const float*>(static_cast<const uint8_t*>(v) + 12);
		// interfaccia = rhw fuori dal mondo (fisso 0,1) E z spento. Solo con l'rhw, un pezzo del mondo schiacciato da
		// Gravity contro il limite vicino alla telecamera (rhw 0,0999, z acceso, texture 256x256) faceva partire la passata
		// a meta' scena: l'acqua delle fogne disegnata dopo restava senza luci e le ali dei cappelli fuori dalle ombre
		// (lampi visti da Simone il 09/12/2026, trovati col diario qui sotto)
		bool mondo = (rhw > 0.0f && rhw < 0.05f) || rs[D3DRENDERSTATE_ZENABLE] != D3DZB_FALSE;
		// diario (Simone, 09/12/2026: a tratti l'acqua delle fogne perde la luce e le ali spariscono dall'ombra = passata
		// partita prima della fine del mondo?): cosa l'ha fatta partire e il primo disegno del mondo arrivato dopo
		struct Disegno { float rhw, x, y; DWORD fvf, n, tipo, ab, src, dst, zen, w, h; };
		static Disegno innesco{};
		static bool scritto = true; // gia' scritto per questa passata
		static int righe = 0;
		auto descrivi = [&](Disegno& d) {
			const float* f = static_cast<const float*>(v);
			d = { rhw, f[0], f[1], fvf, n, static_cast<DWORD>(tipo), rs[D3DRENDERSTATE_ALPHABLENDENABLE],
				rs[D3DRENDERSTATE_SRCBLEND], rs[D3DRENDERSTATE_DESTBLEND], rs[D3DRENDERSTATE_ZENABLE],
				texture[0] ? texture[0]->larghezza : 0, texture[0] ? texture[0]->altezza : 0 };
		};
		if (mondo) {
			g_mondo_visto = true;
			if (g_fatta) {
				++g_diag_dopo;
				if (righe < 30 && !scritto) {
					scritto = true;
					++righe;
					Disegno d;
					descrivi(d);
					pnt_log("luci: passata partita presto. Innesco: rhw %g xy %.0f,%.0f fvf %lX n %lu tipo %lu blend %lu %lu/%lu "
						"z %lu tex %lux%lu. Primo disegno del mondo dopo: rhw %g xy %.0f,%.0f fvf %lX n %lu tipo %lu blend %lu "
						"%lu/%lu z %lu tex %lux%lu", innesco.rhw, innesco.x, innesco.y, innesco.fvf, innesco.n, innesco.tipo,
						innesco.ab, innesco.src, innesco.dst, innesco.zen, innesco.w, innesco.h, d.rhw, d.x, d.y, d.fvf, d.n,
						d.tipo, d.ab, d.src, d.dst, d.zen, d.w, d.h);
				}
			}
		} else {
			bool prima = g_fatta;
			luci_prima_interfaccia(bersaglio);
			if (!prima && g_fatta) {
				descrivi(innesco);
				scritto = false;
			}
		}
	}
	if (lay.first == nullptr || !prepara_disegno())
		return false;
	UINT passo = lay.second;
	D3D11_PRIMITIVE_TOPOLOGY topo;
	const void* dati = v;
	UINT quanti = n;
	static std::vector<uint8_t> ventaglio; // solo con BloccoGpu
	switch (tipo) {
	case D3DPT_POINTLIST: topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; break;
	case D3DPT_LINELIST: topo = D3D11_PRIMITIVE_TOPOLOGY_LINELIST; break;
	case D3DPT_LINESTRIP: topo = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP; break;
	case D3DPT_TRIANGLELIST: topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; break;
	case D3DPT_TRIANGLESTRIP: topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP; break;
	case D3DPT_TRIANGLEFAN: {
		// Direct3D 11 non ha il ventaglio: diventa una lista di triangoli (0, i, i+1)
		if (n < 3)
			return false;
		topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		quanti = (n - 2) * 3;
		ventaglio.resize(static_cast<size_t>(quanti) * passo);
		const uint8_t* s = static_cast<const uint8_t*>(v);
		uint8_t* d = ventaglio.data();
		for (DWORD i = 1; i + 1 < n; ++i) {
			memcpy(d, s, passo); d += passo;
			memcpy(d, s + i * passo, passo); d += passo;
			memcpy(d, s + (i + 1) * passo, passo); d += passo;
		}
		dati = ventaglio.data();
		break;
	}
	default:
		return false;
	}
	// ombre del sole (fase 4): i modelli (opachi, liste di triangoli) si ricordano per la mappa delle ombre
	if (g_ombra_raccogli && g_passata && !g_fatta && g_mondo.sole[3][0] > 0.0f && topo == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST &&
		!rs[D3DRENDERSTATE_ALPHABLENDENABLE] && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW &&
		bersaglio == si2.bersaglio) {
		float rhw = *reinterpret_cast<const float*>(static_cast<const uint8_t*>(dati) + 12);
		if (rhw > 0.0f && rhw < 0.05f) {
			UINT off_tex = 0;
			if ((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT)
				off_tex = 16 + ((fvf & D3DFVF_DIFFUSE) ? 4 : 0) + ((fvf & D3DFVF_SPECULAR) ? 4 : 0);
			bool alfa = rs[D3DRENDERSTATE_ALPHATESTENABLE] && a_srv[0] != nullptr && off_tex;
			ombre_registra(static_cast<const uint8_t*>(dati), quanti, passo, off_tex, alfa ? a_srv[0] : nullptr,
				alfa ? a_camp[0] : nullptr, alfa ? static_cast<float>(rs[D3DRENDERSTATE_ALPHAREF] & 0xFF) : 0.0f);
		}
	}
	// ombre di personaggi e mostri (fase 4b): sprite = 4 vertici a strisce con la trasparenza solita e una texture
	if (g_passata && !g_fatta && tipo == D3DPT_TRIANGLESTRIP && n == 4 && rs[D3DRENDERSTATE_ALPHABLENDENABLE]) {
		++g_diag_sp_strip;
		if (rs[D3DRENDERSTATE_SRCBLEND] == D3DBLEND_SRCALPHA && rs[D3DRENDERSTATE_DESTBLEND] == D3DBLEND_INVSRCALPHA) {
			++g_diag_sp_cand;
		}
	}
	// sprite e dischetti si raccolgono sempre con le luci nuove accese (prima solo con sole o fuochi con l'ombra: nei
	// punti bui il dischetto di Gravity restava; Simone, 09/12/2026: col motore nuovo mai)
	if (g_passata && !g_fatta && tipo == D3DPT_TRIANGLESTRIP && n == 4 && !alone_ora &&
		rs[D3DRENDERSTATE_ALPHABLENDENABLE] && rs[D3DRENDERSTATE_SRCBLEND] == D3DBLEND_SRCALPHA &&
		rs[D3DRENDERSTATE_DESTBLEND] == D3DBLEND_INVSRCALPHA && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW &&
		((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT) && a_srv[0] != nullptr && bersaglio == si2.bersaglio) {
		float rhw = *reinterpret_cast<const float*>(static_cast<const uint8_t*>(dati) + 12);
		if (rhw > 0.0f && rhw < 0.05f && ombre_sprite_registra(static_cast<const uint8_t*>(dati), passo,
			16 + ((fvf & D3DFVF_DIFFUSE) ? 4 : 0) + ((fvf & D3DFVF_SPECULAR) ? 4 : 0), a_srv[0], a_camp[0]))
			return false; // dischetto di Gravity: col motore nuovo non si disegna
	}
	UINT offset = 0;
	if (!carica_vertici(dati, quanti * passo, offset))
		return false;
	ID3D11Buffer* buffer[2] = { r.vb, r.mancanti };
	UINT passi[2] = { passo, 0 };
	UINT offsets[2] = { offset, 0 };
	g.ctx->IASetVertexBuffers(0, 2, buffer, passi, offsets);
	if (lay.first != a_layout) {
		g.ctx->IASetInputLayout(lay.first);
		a_layout = lay.first;
	}
	if (topo != a_topologia) {
		g.ctx->IASetPrimitiveTopology(topo);
		a_topologia = topo;
	}
	g.ctx->Draw(quanti, 0);
	bersaglio->gpu_nuova = true;
	if (motore_luci_diario() && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW && bersaglio == si2.bersaglio)
		diario_mondo(v, n, passo);
	return true;
}

// luci_diario = 2: rettangoli trasparenti stesi sul terreno (i 4 vertici a distanze diverse dalla telecamera, mentre
// gli sprite le hanno uguali): aloni dei fuochi, ombre a disco, effetti a terra. Uno per texture, ogni 10 s.
void Dispositivo::diario_stesi(const void* v, DWORD n, UINT passo)
{
	if (n != 4 || !rs[D3DRENDERSTATE_ALPHABLENDENABLE])
		return;
	const uint8_t* b = static_cast<const uint8_t*>(v);
	float r[4], x[4], y[4];
	DWORD d[4];
	for (int k = 0; k < 4; ++k) {
		x[k] = *reinterpret_cast<const float*>(b + k * passo);
		y[k] = *reinterpret_cast<const float*>(b + k * passo + 4);
		r[k] = *reinterpret_cast<const float*>(b + k * passo + 12);
		d[k] = *reinterpret_cast<const DWORD*>(b + k * passo + 16);
	}
	float rmin = (std::min)((std::min)(r[0], r[1]), (std::min)(r[2], r[3]));
	float rmax = (std::max)((std::max)(r[0], r[1]), (std::max)(r[2], r[3]));
	if (rmax <= rmin * 1.002f)
		return; // rivolto alla telecamera: sprite
	struct Voce { unsigned volte = 0; DWORD src, dst, zw, w, h; DWORD d[4]; float larg, alt; };
	static std::map<const void*, Voce> voci;
	static DWORD inizio = GetTickCount();
	static int giri = 0;
	if (giri >= 8)
		return;
	Superficie* t = texture[0];
	Voce& e = voci[t];
	if (e.volte++ == 0) {
		e.src = rs[D3DRENDERSTATE_SRCBLEND];
		e.dst = rs[D3DRENDERSTATE_DESTBLEND];
		e.zw = rs[D3DRENDERSTATE_ZWRITEENABLE];
		e.w = t ? t->larghezza : 0;
		e.h = t ? t->altezza : 0;
		memcpy(e.d, d, sizeof(d));
		e.larg = (std::max)((std::max)(x[0], x[1]), (std::max)(x[2], x[3])) - (std::min)((std::min)(x[0], x[1]), (std::min)(x[2], x[3]));
		e.alt = (std::max)((std::max)(y[0], y[1]), (std::max)(y[2], y[3])) - (std::min)((std::min)(y[0], y[1]), (std::min)(y[2], y[3]));
	}
	if (GetTickCount() - inizio < 10000)
		return;
	++giri;
	pnt_log("luci stesi: rettangoli trasparenti stesi sul terreno negli ultimi 10 s (%d)", giri);
	for (auto& [k, e] : voci)
		pnt_log("luci stesi:   texture %p %lux%lu blend %lu/%lu zw %lu: %u disegni, diffuse %08lX %08lX %08lX %08lX, "
			"%.0fx%.0f pixel", k, e.w, e.h, e.src, e.dst, e.zw, e.volte, e.d[0], e.d[1], e.d[2], e.d[3], e.larg, e.alt);
	voci.clear();
	inizio = GetTickCount();
}

// Fase 3a (solo con [motore] luci_diario = 1): ogni 10 s il log elenca i tipi di disegno del mondo (blend, triangoli, z, misura
// della texture, colori diffuse/specular dei vertici), per capire dove il client 2022 mette la lightmap del terreno.
void Dispositivo::diario_mondo(const void* v, DWORD n, UINT passo)
{
	float rhw = *reinterpret_cast<const float*>(static_cast<const uint8_t*>(v) + 12);
	if (!(rhw > 0.0f && rhw < 0.05f) || passo < 24)
		return;
	if (motore_luci_diario_livello() == 2) {
		diario_stesi(v, n, passo);
		return;
	}
	struct Voce { unsigned disegni = 0, vertici = 0; DWORD dmin = 0xFFFFFFFF, dmax = 0, smin = 0xFFFFFFFF, smax = 0;
		unsigned con_tex1 = 0, t1w = 0, t1h = 0; };
	static std::map<uint64_t, Voce> voci;
	static DWORD inizio = GetTickCount();
	static int volte = 0;
	if (volte >= 20)
		return;
	Superficie* t = texture[0];
	uint64_t chiave = (rs[D3DRENDERSTATE_ALPHABLENDENABLE] ? 1ull : 0ull) | (uint64_t(rs[D3DRENDERSTATE_SRCBLEND] & 15) << 1) |
		(uint64_t(rs[D3DRENDERSTATE_DESTBLEND] & 15) << 5) | (uint64_t(tipo_ora & 7) << 9) |
		(uint64_t(rs[D3DRENDERSTATE_ZWRITEENABLE] ? 1 : 0) << 12) | (uint64_t(rs[D3DRENDERSTATE_ZFUNC] & 15) << 13) |
		(uint64_t(t ? t->larghezza & 0xFFF : 0) << 17) | (uint64_t(t ? t->altezza & 0xFFF : 0) << 29) |
		(uint64_t(rs[D3DRENDERSTATE_SPECULARENABLE] ? 1 : 0) << 41) | (uint64_t(rs[D3DRENDERSTATE_ALPHATESTENABLE] ? 1 : 0) << 42) |
		(uint64_t(tss[0][D3DTSS_COLOROP] & 31) << 43) | (uint64_t(tss[1][D3DTSS_COLOROP] & 31) << 48) |
		(uint64_t(tss[1][D3DTSS_COLORARG1] & 63) << 53) | (uint64_t(tss[1][D3DTSS_ALPHAOP] & 31) << 59);
	Voce& x = voci[chiave];
	++x.disegni;
	x.vertici += n;
	if (texture[1]) {
		++x.con_tex1;
		x.t1w = texture[1]->larghezza;
		x.t1h = texture[1]->altezza;
	}
	auto luma = [](DWORD c) { return ((c >> 16) & 255) * 3 + ((c >> 8) & 255) * 6 + (c & 255); }; // per min e max
	for (DWORD i = 0; i < n; i += (n > 64 ? n / 64 : 1)) {
		const uint8_t* q = static_cast<const uint8_t*>(v) + static_cast<size_t>(i) * passo;
		DWORD d = *reinterpret_cast<const DWORD*>(q + 16), sp = *reinterpret_cast<const DWORD*>(q + 20);
		if (x.dmin == 0xFFFFFFFF || luma(d) < luma(x.dmin)) x.dmin = d;
		if (luma(d) > luma(x.dmax)) x.dmax = d;
		if (x.smin == 0xFFFFFFFF || luma(sp) < luma(x.smin)) x.smin = sp;
		if (luma(sp) > luma(x.smax)) x.smax = sp;
	}
	if (GetTickCount() - inizio < 10000)
		return;
	++volte;
	pnt_log("luci 3a: tipi di disegno del mondo negli ultimi 10 s (%u), %s", volte,
		volte == 1 ? "blend on src/dst, triangoli (4 lista, 5 strisce), zwrite, zfunc, texture, spec, atest, op fase 0, "
		"op/arg1/alfa fase 1" : "");
	for (auto& [k, x] : voci)
		pnt_log("luci 3a:   blend %llu %llu/%llu tri %llu zw %llu zf %llu tex %llux%llu spec %llu atest %llu "
			"op0 %llu op1 %llu/%llu/%llu: %u disegni, %u vertici, tex1 %u (%ux%u), diffuse %08lX-%08lX, specular %08lX-%08lX",
			k & 1, (k >> 1) & 15, (k >> 5) & 15, (k >> 9) & 7, (k >> 12) & 1, (k >> 13) & 15, (k >> 17) & 0xFFF,
			(k >> 29) & 0xFFF, (k >> 41) & 1, (k >> 42) & 1, (k >> 43) & 31, (k >> 48) & 31, (k >> 53) & 63, (k >> 59) & 31,
			x.disegni, x.vertici, x.con_tex1, x.t1w, x.t1h, x.dmin, x.dmax, x.smin, x.smax);
	voci.clear();
	inizio = GetTickCount();
}

HRESULT Dispositivo::Clear(DWORD n, LPD3DRECT rett, DWORD flag, D3DCOLOR colore, D3DVALUE zv, DWORD)
{
	BloccoGpu b;
	if (!prepara_bersaglio())
		return D3D_OK;
	RECT t = bersaglio->tutta();
	RECT v = { static_cast<LONG>(vista.dwX), static_cast<LONG>(vista.dwY), static_cast<LONG>(vista.dwX + vista.dwWidth),
		static_cast<LONG>(vista.dwY + vista.dwHeight) };
	IntersectRect(&v, &v, &t);
	std::vector<RECT> parti;
	if (n == 0 || rett == nullptr) {
		parti.push_back(v);
	} else {
		for (DWORD i = 0; i < n; ++i) {
			RECT x = { rett[i].x1, rett[i].y1, rett[i].x2, rett[i].y2 };
			if (IntersectRect(&x, &x, &v))
				parti.push_back(x);
		}
	}
	bool x8 = bersaglio->formato == F_X8R8G8B8;
	float c[4] = { ((colore >> 16) & 255) / 255.0f, ((colore >> 8) & 255) / 255.0f, (colore & 255) / 255.0f,
		x8 ? 1.0f : (colore >> 24) / 255.0f };
	for (const RECT& p : parti) {
		if (EqualRect(&p, &t)) {
			if (flag & D3DCLEAR_TARGET)
				g.ctx->ClearRenderTargetView(bersaglio->rtv, c);
			if ((flag & D3DCLEAR_ZBUFFER) && a_dsv)
				g.ctx->ClearDepthStencilView(a_dsv, D3D11_CLEAR_DEPTH, zv, 0);
			continue;
		}
		// solo una parte: due triangoli con lo shader "piatto" (colore e z del Clear)
		struct V { float x, y, z, rhw; DWORD d, s; float u, v; };
		V q[4] = {
			{ static_cast<float>(p.left), static_cast<float>(p.top), zv, 1, colore, 0, 0, 0 },
			{ static_cast<float>(p.right), static_cast<float>(p.top), zv, 1, colore, 0, 0, 0 },
			{ static_cast<float>(p.left), static_cast<float>(p.bottom), zv, 1, colore, 0, 0, 0 },
			{ static_cast<float>(p.right), static_cast<float>(p.bottom), zv, 1, colore, 0, 0, 0 },
		};
		auto lay = layout_per(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX1);
		UINT offset = 0;
		if (lay.first == nullptr || !carica_vertici(q, sizeof(q), offset))
			continue;
		UINT8 maschera = (flag & D3DCLEAR_TARGET)
			? (x8 ? (D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE)
			      : D3D11_COLOR_WRITE_ENABLE_ALL)
			: 0;
		float zero[4] = {};
		g.ctx->OMSetBlendState(stato_blend(false, 2, 1, maschera), zero, 0xFFFFFFFF);
		g.ctx->OMSetDepthStencilState(stato_zeta((flag & D3DCLEAR_ZBUFFER) && a_dsv, true, D3DCMP_ALWAYS), 0);
		g.ctx->RSSetState(stato_raster(D3DCULL_NONE, D3DFILL_SOLID));
		g.ctx->PSSetShader(r.ps_piatto, nullptr, 0);
		ID3D11Buffer* buffer[2] = { r.vb, r.mancanti };
		UINT passi[2] = { lay.second, 0 };
		UINT offsets[2] = { offset, 0 };
		g.ctx->IASetVertexBuffers(0, 2, buffer, passi, offsets);
		g.ctx->IASetInputLayout(lay.first);
		g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
		forbice(t);
		if (!par_valido) {
			Parametri pp = {};
			pp.scala[0] = 2.0f / bersaglio->larghezza;
			pp.scala[1] = 2.0f / bersaglio->altezza;
			g.ctx->UpdateSubresource(r.cb, 0, nullptr, &pp, 0, 0);
			a_par = pp;
			par_valido = true;
		}
		g.ctx->Draw(4, 0);
		// stati cambiati alle spalle del prossimo disegno
		a_blend = nullptr; a_zeta = nullptr; a_raster = nullptr; a_ps = nullptr; a_layout = nullptr;
		a_topologia = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
	}
	bersaglio->gpu_nuova = true;
	return D3D_OK;
}

HRESULT Dispositivo::SetTransform(D3DTRANSFORMSTATETYPE, LPD3DMATRIX) { return D3D_OK; }
HRESULT Dispositivo::GetTransform(D3DTRANSFORMSTATETYPE, LPD3DMATRIX m)
{
	if (m) {
		memset(m, 0, sizeof(*m));
		m->_11 = m->_22 = m->_33 = m->_44 = 1.0f;
	}
	return D3D_OK;
}
HRESULT Dispositivo::SetViewport(LPD3DVIEWPORT7 v)
{
	if (v == nullptr)
		return DDERR_INVALIDPARAMS;
	vista = *v;
	return D3D_OK;
}
HRESULT Dispositivo::MultiplyTransform(D3DTRANSFORMSTATETYPE, LPD3DMATRIX) { return D3D_OK; }
HRESULT Dispositivo::GetViewport(LPD3DVIEWPORT7 v)
{
	if (v == nullptr)
		return DDERR_INVALIDPARAMS;
	*v = vista;
	return D3D_OK;
}
HRESULT Dispositivo::SetMaterial(LPD3DMATERIAL7) { return D3D_OK; }
HRESULT Dispositivo::GetMaterial(LPD3DMATERIAL7 m)
{
	if (m) memset(m, 0, sizeof(*m));
	return D3D_OK;
}
HRESULT Dispositivo::SetLight(DWORD, LPD3DLIGHT7) { return D3D_OK; } // vertici gia' illuminati dal client
HRESULT Dispositivo::GetLight(DWORD, LPD3DLIGHT7) { NON_FATTO("GetLight", DDERR_INVALIDPARAMS); }

HRESULT Dispositivo::SetRenderState(D3DRENDERSTATETYPE s, DWORD v)
{
	if (static_cast<unsigned>(s) < 256)
		rs[s] = v;
	return D3D_OK;
}
HRESULT Dispositivo::GetRenderState(D3DRENDERSTATETYPE s, LPDWORD v)
{
	if (v == nullptr)
		return DDERR_INVALIDPARAMS;
	*v = static_cast<unsigned>(s) < 256 ? rs[s] : 0;
	return D3D_OK;
}

HRESULT Dispositivo::BeginStateBlock() { NON_FATTO("BeginStateBlock", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::EndStateBlock(LPDWORD) { NON_FATTO("EndStateBlock", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::PreLoad(LPDIRECTDRAWSURFACE7) { return D3D_OK; }
HRESULT Dispositivo::DrawIndexedPrimitive(D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, LPWORD, DWORD, DWORD) { NON_FATTO("DrawIndexedPrimitive", D3D_OK); }
HRESULT Dispositivo::SetClipStatus(LPD3DCLIPSTATUS) { return D3D_OK; }
HRESULT Dispositivo::GetClipStatus(LPD3DCLIPSTATUS s)
{
	if (s) memset(s, 0, sizeof(*s));
	return D3D_OK;
}
HRESULT Dispositivo::DrawPrimitiveStrided(D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, DWORD) { NON_FATTO("DrawPrimitiveStrided", D3D_OK); }
HRESULT Dispositivo::DrawIndexedPrimitiveStrided(D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, LPWORD, DWORD, DWORD) { NON_FATTO("DrawIndexedPrimitiveStrided", D3D_OK); }
HRESULT Dispositivo::DrawPrimitiveVB(D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, DWORD) { NON_FATTO("DrawPrimitiveVB", D3D_OK); }
HRESULT Dispositivo::DrawIndexedPrimitiveVB(D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, LPWORD, DWORD, DWORD) { NON_FATTO("DrawIndexedPrimitiveVB", D3D_OK); }
HRESULT Dispositivo::ComputeSphereVisibility(LPD3DVECTOR, LPD3DVALUE, DWORD, DWORD, LPDWORD) { NON_FATTO("ComputeSphereVisibility", DDERR_UNSUPPORTED); }

HRESULT Dispositivo::GetTexture(DWORD fase, LPDIRECTDRAWSURFACE7* out)
{
	if (out == nullptr || fase >= 8)
		return DDERR_INVALIDPARAMS;
	*out = texture[fase];
	if (texture[fase]) texture[fase]->AddRef();
	return D3D_OK;
}
HRESULT Dispositivo::SetTexture(DWORD fase, LPDIRECTDRAWSURFACE7 t)
{
	if (fase >= 8)
		return DDERR_INVALIDPARAMS;
	auto s = static_cast<Superficie*>(t);
	if (s == texture[fase])
		return D3D_OK;
	if (s) s->AddRef();
	if (texture[fase]) texture[fase]->Release();
	texture[fase] = s;
	return D3D_OK;
}
HRESULT Dispositivo::GetTextureStageState(DWORD fase, D3DTEXTURESTAGESTATETYPE t, LPDWORD v)
{
	if (v == nullptr || fase >= 8 || static_cast<unsigned>(t) >= 32)
		return DDERR_INVALIDPARAMS;
	*v = tss[fase][t];
	return D3D_OK;
}
HRESULT Dispositivo::SetTextureStageState(DWORD fase, D3DTEXTURESTAGESTATETYPE t, DWORD v)
{
	if (fase >= 8 || static_cast<unsigned>(t) >= 32)
		return DDERR_INVALIDPARAMS;
	tss[fase][t] = v;
	if (t == D3DTSS_ADDRESS) // vale per U e V insieme
		tss[fase][D3DTSS_ADDRESSU] = tss[fase][D3DTSS_ADDRESSV] = v;
	return D3D_OK;
}
HRESULT Dispositivo::ValidateDevice(LPDWORD n)
{
	if (n) *n = 1;
	return D3D_OK;
}
HRESULT Dispositivo::ApplyStateBlock(DWORD) { NON_FATTO("ApplyStateBlock", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::CaptureStateBlock(DWORD) { NON_FATTO("CaptureStateBlock", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::DeleteStateBlock(DWORD) { NON_FATTO("DeleteStateBlock", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::CreateStateBlock(D3DSTATEBLOCKTYPE, LPDWORD) { NON_FATTO("CreateStateBlock", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::Load(LPDIRECTDRAWSURFACE7, LPPOINT, LPDIRECTDRAWSURFACE7, LPRECT, DWORD) { NON_FATTO("Load", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::LightEnable(DWORD, BOOL) { return D3D_OK; }
HRESULT Dispositivo::GetLightEnable(DWORD, BOOL* b)
{
	if (b) *b = FALSE;
	return D3D_OK;
}
HRESULT Dispositivo::SetClipPlane(DWORD, D3DVALUE*) { return D3D_OK; }
HRESULT Dispositivo::GetClipPlane(DWORD, D3DVALUE*) { NON_FATTO("GetClipPlane", DDERR_UNSUPPORTED); }
HRESULT Dispositivo::GetInfo(DWORD, LPVOID, DWORD) { return S_FALSE; }

} // namespace motore

namespace motore {

// presenta_su (motore_superfici.cpp): il fotogramma src con le luci, disegnato in retro. false = da copiare com'e'
bool luci_passata(Superficie* src, ID3D11Texture2D* retro)
{
	bool fatta = g_fatta; // gia' fatta prima dell'interfaccia (fase 2): qui solo la copia normale
	g_fatta = false;
	ombre_fotogramma(); // il prossimo fotogramma raccoglie i modelli? (ogni 6)
	g_mondo_visto = false;
	bool usa = !fatta && g_passata && si2.scritta && si2.bersaglio == src && si2.srv && src->srv && r.ps_luci;
	g_diag_fot = 0;
	static DWORD ultimo = 0;
	static unsigned si = 0, no = 0;
	++(usa ? si : no);
	if (motore_luci_debug() && GetTickCount() - ultimo > 5000) { // diario ogni 5 s (solo con luci_debug)
		ultimo = GetTickCount();
		pnt_log("luci: passata prima dell'interfaccia %u, alla presentazione %u, nessuna %u (accese %d, stesso bersaglio %d, "
			"%ux%u -> %lux%lu); disegni del mondo dopo la passata %u; disegni con la seconda immagine %u, pezzi 2D %u "
			"(%u kpx), clear %u; notte %.2f; info %d %d, colore %.2f ombre %.2f cerchi %.2f; sole: forza %.2f, "
			"mappe %u, vertici %u, lotti %u, sprite %u (strisce %u, 5/6 %u, gruppi coi piedi %u, non ritti %u)", g_diag_prima, si, no - g_diag_prima, g_passata ? 1 : 0,
			si2.bersaglio == src ? 1 : 0, si2.w, si2.h, src->larghezza, src->altezza, g_diag_dopo, g_diag_disegni,
			g_diag_2d, g_diag_2d_px / 1000, g_diag_clear, g_mondo.regola[3], g_mondo.info[0], g_mondo.info[2],
			g_mondo.regola2[0], g_mondo.regola2[1], g_mondo.regola2[2], g_mondo.sole[3][0], g_diag_ombra_fot,
			g_diag_ombra_fot ? g_diag_ombra_v / g_diag_ombra_fot : 0, g_diag_ombra_fot ? g_diag_ombra_lotti / g_diag_ombra_fot : 0,
			g_diag_ombra_fot ? g_diag_sprite / g_diag_ombra_fot : 0, g_diag_sp_strip, g_diag_sp_cand, g_diag_sp_tex, g_diag_sp_rhw);
		g_diag_sp_strip = g_diag_sp_cand = g_diag_sp_tex = g_diag_sp_rhw = 0;
		g_diag_ombra_v = g_diag_ombra_lotti = g_diag_ombra_fot = g_diag_sprite = 0;
		si = no = 0;
		g_diag_2d = g_diag_2d_px = g_diag_disegni = g_diag_clear = g_diag_prima = g_diag_dopo = 0;
	}
	if (!usa) {
		ombre_sprite_svuota();
		if (si2.scritta && si2.rtv) {
			si2_svuota();
			si2.scritta = false;
		}
		return false;
	}
	ID3D11RenderTargetView* rtv = nullptr;
	if (FAILED(g.dev->CreateRenderTargetView(retro, nullptr, &rtv)))
		return false;
	disegna_luci(src->srv, rtv, src->larghezza, src->altezza);
	rtv->Release();
	return true;
}

// pezzo 2D piccolo che sta per finire sul fotogramma (finestre copiate, scritte): e' interfaccia, il mondo e' finito
void luci_prima_2d(Superficie* s, const RECT& rr)
{
	if (s == nullptr || s != si2.bersaglio || g_fatta || !g_passata)
		return;
	LONG area = (rr.right - rr.left) * (rr.bottom - rr.top);
	if (area <= 0 || area >= static_cast<LONG>(si2.w * si2.h) * 9 / 10)
		return;
	luci_prima_interfaccia(s);
}

// pixel del fotogramma scritti senza Direct3D (copie fra superfici, memoria): niente luce li'
void luci_segna_2d(Superficie* s, const RECT& rr, int origine)
{
	static int volte = 0;
	if (s == si2.bersaglio && volte < 12 && motore_luci_debug()) {
		++volte;
		pnt_log("luci: pezzo 2D origine %d (%ld,%ld)-(%ld,%ld), dopo %u disegni del fotogramma", origine, rr.left, rr.top,
			rr.right, rr.bottom, g_diag_fot);
	}
	if (s == nullptr || s != si2.bersaglio || si2.rtv == nullptr || !si2.scritta || g.ctx1 == nullptr)
		return;
	// tutto lo schermo ogni fotogramma (le scritte del client con GetDC rimandano l'intera immagine): non e'
	// interfaccia, e cancellerebbe la seconda immagine; i pezzi piccoli si' (finestre copiate, icone)
	LONG area = (rr.right - rr.left) * (rr.bottom - rr.top);
	if (area >= static_cast<LONG>(si2.w * si2.h) * 9 / 10)
		return;
	D3D11_RECT d = rr;
	float zero[4] = {};
	g.ctx1->ClearView(si2.rtv, zero, &d, 1);
	g.ctx1->ClearView(si2.rtv_eff, zero, &d, 1);
	++g_diag_2d;
	g_diag_2d_px += static_cast<unsigned>((rr.right - rr.left) * (rr.bottom - rr.top));
}

} // namespace motore
