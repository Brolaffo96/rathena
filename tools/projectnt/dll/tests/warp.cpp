// Quattro triangoli traslucidi. Il terzo passaggio inverte l'ordine per verificare la sensibilita' del
// confronto.
#include <d3d11.h>
#include <cstdio>
#include <cassert>
#include <cstring>
#include "motore_shader.inc"
#pragma comment(lib, "d3d11.lib")
#define OK(x)                                                                                                  \
	do {                                                                                                       \
		HRESULT h = (x);                                                                                       \
		if (FAILED(h)) {                                                                                       \
			printf("failed %d %08lx\n", __LINE__, h);                                                          \
			return 1;                                                                                          \
		}                                                                                                      \
	} while (0)
struct Params {
	float scale[2];
	float ar;
	int at;
	int f0a[4], f0b[4], f1a[4], f1b[4];
	float factor[4], fog[4];
	int v[4], v2[4];
};
struct V {
	float x, y, z, w;
	UINT color, spec;
	float u, v, which, zero;
};
int main() {
	ID3D11Device *dev;
	ID3D11DeviceContext *ctx;
	OK(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev,
	                     nullptr, &ctx));
	ID3D11VertexShader *vs;
	ID3D11PixelShader *ps;
	OK(dev->CreateVertexShader(SHADER_VS, sizeof SHADER_VS, nullptr, &vs));
	OK(dev->CreatePixelShader(SHADER_PS, sizeof SHADER_PS, nullptr, &ps));
	ctx->VSSetShader(vs, nullptr, 0);
	ctx->PSSetShader(ps, nullptr, 0);
	const DXGI_FORMAT rgba = DXGI_FORMAT_R8G8B8A8_UNORM, uv = DXGI_FORMAT_R32G32_FLOAT;
	D3D11_INPUT_ELEMENT_DESC desc[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0},
	                                   {"COLOR", 0, rgba, 0, 16},
	                                   {"COLOR", 1, rgba, 0, 20},
	                                   {"TEXCOORD", 0, uv, 0, 24},
	                                   {"TEXCOORD", 1, uv, 0, 32}};
	ID3D11InputLayout *layout;
	OK(dev->CreateInputLayout(desc, 5, SHADER_VS, sizeof SHADER_VS, &layout));
	ctx->IASetInputLayout(layout);
	ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	D3D11_TEXTURE2D_DESC td = {32, 32, 1, 1, rgba, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
	ID3D11Texture2D *rt, *stage;
	OK(dev->CreateTexture2D(&td, nullptr, &rt));
	td.Usage = D3D11_USAGE_STAGING;
	td.BindFlags = 0;
	td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	OK(dev->CreateTexture2D(&td, nullptr, &stage));
	ID3D11RenderTargetView *target;
	OK(dev->CreateRenderTargetView(rt, nullptr, &target));
	D3D11_VIEWPORT vp = {0, 0, 32, 32, 0, 1};
	ctx->RSSetViewports(1, &vp);
	D3D11_RASTERIZER_DESC rd = {};
	rd.FillMode = D3D11_FILL_SOLID;
	rd.CullMode = D3D11_CULL_NONE;
	rd.DepthClipEnable = TRUE;
	ID3D11RasterizerState *raster;
	OK(dev->CreateRasterizerState(&rd, &raster));
	ctx->RSSetState(raster);
	D3D11_BLEND_DESC bd = {};
	bd.RenderTarget[0] = {TRUE,
	                      D3D11_BLEND_SRC_ALPHA,
	                      D3D11_BLEND_INV_SRC_ALPHA,
	                      D3D11_BLEND_OP_ADD,
	                      D3D11_BLEND_ONE,
	                      D3D11_BLEND_INV_SRC_ALPHA,
	                      D3D11_BLEND_OP_ADD,
	                      15};
	ID3D11BlendState *blend;
	OK(dev->CreateBlendState(&bd, &blend));
	D3D11_BLEND_DESC bd2 = bd;
	bd2.IndependentBlendEnable = TRUE;
	bd2.RenderTarget[0].RenderTargetWriteMask = 0;
	bd2.RenderTarget[1] = bd2.RenderTarget[0];
	bd2.RenderTarget[2] = bd.RenderTarget[0];
	ID3D11BlendState *blend2;
	OK(dev->CreateBlendState(&bd2, &blend2));
	ID3D11ShaderResourceView *textures[2];
	UINT pixels[][4] = {{0xc00000ff, 0x80ff00ff, 0x807700ff, 0xc0ff0077},
	                    {0x80ff0000, 0xc0ffff00, 0xc000ff00, 0x80808000}};
	td = {2, 2, 1, 1, rgba, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE};
	for (int i = 0; i < 2; i++) {
		ID3D11Texture2D *tx;
		D3D11_SUBRESOURCE_DATA data = {pixels[i], 8};
		OK(dev->CreateTexture2D(&td, &data, &tx));
		OK(dev->CreateShaderResourceView(tx, nullptr, &textures[i]));
	}
	D3D11_SAMPLER_DESC sd = {};
	sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
	ID3D11SamplerState *samp;
	OK(dev->CreateSamplerState(&sd, &samp));
	ctx->PSSetSamplers(0, 1, &samp);
	Params p = {{2.f / 32, 2.f / 32}, 0,           0, {4, 2, 0, 4}, {2, 0, 0, 1}, {1}, {}, {}, {},
	            {0, 1, 1, 0},         {0, 0, 1, 0}};
	D3D11_BUFFER_DESC cb = {sizeof(p), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
	ID3D11Buffer *params;
	OK(dev->CreateBuffer(&cb, nullptr, &params));
	ctx->VSSetConstantBuffers(0, 1, &params);
	ctx->PSSetConstantBuffers(0, 1, &params);
	V vertices[12];
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 3; j++) {
			float x = 1 + i * 3.f + (j == 1 ? 21.f : 0.f), y = 1 + i * 3.f + (j == 2 ? 21.f : 0.f);
			vertices[i * 3 + j] = {x, y, .5f, .02f, 0xbbffeefa, 0, float(j == 1), float(j == 2), float(i % 2),
			                       0};
		}
	D3D11_BUFFER_DESC vb = {sizeof(vertices), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER};
	ID3D11Buffer *buf;
	D3D11_SUBRESOURCE_DATA vd = {vertices};
	OK(dev->CreateBuffer(&vb, &vd, &buf));
	UINT stride = sizeof(V), off = 0;
	ctx->IASetVertexBuffers(0, 1, &buf, &stride, &off);
	UINT screen[2][3][1024];
	float black[4] = {};
	enum Modo { original = 0, batched = 1, reversed = 2 };
	constexpr Modo modi[] = {original, batched, reversed};
	auto render = [&](Modo mode, int effects, UINT *dst) {
		ctx->ClearRenderTargetView(target, black);
		// Con f0b.w = 2 il vertice seleziona una delle due trame.
		p.f0b[3] = (mode == batched ? 2 : 1);
		p.v2[2] = effects;
		ctx->UpdateSubresource(params, 0, nullptr, &p, 0, 0);
		ID3D11RenderTargetView *rtvs[3] = {};
		if (effects) {
			rtvs[2] = target;
			ctx->OMSetRenderTargets(3, rtvs, nullptr);
			ctx->OMSetBlendState(blend2, nullptr, ~0u);
		} else {
			ctx->OMSetRenderTargets(1, &target, nullptr);
			ctx->OMSetBlendState(blend, nullptr, ~0u);
		}
		if (mode == batched) {
			ctx->PSSetShaderResources(0, 2, textures);
			ctx->Draw(12, 0);
		} else
			for (int j = 0; j < 4; j++) {
				int i = mode == reversed ? 3 - j : j;
				ctx->PSSetShaderResources(0, 1, textures + i % 2);
				ctx->Draw(3, i * 3);
			}
		ctx->CopyResource(stage, rt);
		D3D11_MAPPED_SUBRESOURCE m;
		OK(ctx->Map(stage, 0, D3D11_MAP_READ, 0, &m));
		for (int y = 0; y < 32; y++)
			memcpy(dst + 32 * y, (char *)m.pData + y * m.RowPitch, 128);
		ctx->Unmap(stage, 0);
		return 0;
	};
	for (Modo mode : modi) {
		if (render(mode, 0, screen[0][mode]))
			return 1;
		if (render(mode, 1, screen[1][mode]))
			return 1;
	}
	auto check = [&](int pass, const char *tag) {
		int lit = 0, diff = 0, reverse = 0;
		for (int i = 0; i < 1024; i++) {
			lit += !!screen[pass][original][i];
			diff += screen[pass][original][i] != screen[pass][batched][i];
			reverse += screen[pass][original][i] != screen[pass][reversed][i];
		}
		printf("D3D11 WARP 32x32 %s, covered %d, ordered batch mismatches %d, reversed control mismatches %d\n",
		       tag, lit, diff, reverse);
		return diff || reverse == 0 || lit < 100;
	};
	return check(0, "target 0") | check(1, "SV_Target2");
}
