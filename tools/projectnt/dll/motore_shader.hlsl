// Project NT: shader del motore Direct3D 11 (motore_dispositivo.cpp).
// Non si compilano nel gioco (servirebbe d3dcompiler_47.dll, che su alcuni Windows manca): crea_shader.py li
// compila con fxc del Windows SDK in motore_shader.inc, che finisce dentro la DLL. Visual Studio rilancia
// crea_shader.py da solo quando questo file cambia (CustomBuild in projectnt_dll.vcxproj).

cbuffer Parametri : register(b0) {
	float2 scala; float alfa_rif; int alfa_test;
	int4 f0a; int4 f0b; int4 f1a; int4 f1b;
	float4 fattore; float4 nebbia; int4 varie;
};
// Mondo (motore_luci.cpp, struct Mondo in motore_d3d11.hpp): telecamera e luci, una volta per fotogramma
#define MAX_LUCI 64
cbuffer Mondo : register(b1) {
	float4 inv[3]; float4 trasl; float4 proiez; int4 info; float4 regola;
	float4 luci_pos[MAX_LUCI]; float4 luci_col[MAX_LUCI];
};
Texture2D tx0 : register(t0);
Texture2D tx1 : register(t1);
SamplerState sm0 : register(s0);
SamplerState sm1 : register(s1);

struct VI { float4 p : POSITION; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };
struct PI { float4 p : SV_Position; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1;
	float4 w : TEXCOORD2; }; // w.xyz = posizione nel mondo, w.w = 1 se e' un punto del mondo (non interfaccia)

PI vs(VI i) {
	PI o;
	float w = i.p.w > 0.0 ? 1.0 / i.p.w : 1.0;
	// Direct3D 7: centro del pixel (0,0) in 0.0; Direct3D 11: in 0.5
	float x = (i.p.x + 0.5) * scala.x - 1.0;
	float y = 1.0 - (i.p.y + 0.5) * scala.y;
	o.p = float4(x * w, y * w, i.p.z * w, w);
	o.d = i.d; o.s = i.s; o.t0 = i.t0; o.t1 = i.t1;
	// posizione nel mondo: il client proietta con c = p * V, x = c.x / c.z * hpc + xoff (0x4eb970) e manda rhw = 1 / c.z;
	// l'interfaccia ha rhw 0,1 fisso (e z spento)
	o.w = float4(0, 0, 0, 0);
	if (info.x != 0 && i.p.w > 0.0 && i.p.w < 0.05) {
		float cz = 1.0 / i.p.w;
		float3 c = float3((i.p.x - proiez.z) * cz / proiez.x, (i.p.y - proiez.w) * cz / proiez.y, cz) - trasl.xyz;
		o.w = float4(c.x * inv[0].xyz + c.y * inv[1].xyz + c.z * inv[2].xyz, 1.0);
	}
	return o;
}

float4 argomento(int a, float4 cor, float4 tex, float4 d, float4 s) {
	int q = a & 15;
	float4 v = cor;
	if (q == 0) v = d; else if (q == 2) v = tex; else if (q == 3) v = fattore; else if (q == 4) v = s;
	if (a & 16) v = 1.0 - v;
	if (a & 32) v = v.aaaa;
	return v;
}

float4 opera(int o, float4 a, float4 b, float4 d, float4 tex, float4 cor) {
	if (o == 2) return a;
	if (o == 3) return b;
	if (o == 4) return a * b;
	if (o == 5) return a * b * 2.0;
	if (o == 6) return a * b * 4.0;
	if (o == 7) return a + b;
	if (o == 8) return a + b - 0.5;
	if (o == 9) return (a + b - 0.5) * 2.0;
	if (o == 10) return a - b;
	if (o == 11) return a + b - a * b;
	if (o == 12) return lerp(b, a, d.a);
	if (o == 13) return lerp(b, a, tex.a);
	if (o == 14) return lerp(b, a, fattore.a);
	if (o == 15) return a + b * (1.0 - tex.a);
	if (o == 16) return lerp(b, a, cor.a);
	if (o == 18) return float4(a.rgb + a.a * b.rgb, a.a);
	if (o == 19) return float4(a.rgb * b.rgb + a.a, a.a);
	if (o == 20) return float4(a.rgb + (1.0 - a.a) * b.rgb, a.a);
	if (o == 21) return float4((1.0 - a.rgb) * b.rgb + a.a, a.a);
	return a;
}

float4 fase(int4 fa, int4 fb, float4 tex, PI i, float4 cor) {
	float4 c = opera(fa.x, argomento(fa.y, cor, tex, i.d, i.s), argomento(fa.z, cor, tex, i.d, i.s), i.d, tex, cor);
	float alfa = cor.a;
	if (fa.w != 1)
		alfa = opera(fa.w, argomento(fb.x, cor, tex, i.d, i.s), argomento(fb.y, cor, tex, i.d, i.s), i.d, tex, cor).a;
	return saturate(float4(c.rgb, alfa));
}

// Prova A delle luci ([motore] luci_prova = 1): griglia a ogni cella (5 unita') e cerchi sulle luci dell'RSW
float3 prova_luci(float3 c, float3 w) {
	float2 g = w.xz / 5.0;
	float2 lato = abs(frac(g + 0.5) - 0.5) / max(fwidth(g), 1e-4);
	float linea = 1.0 - saturate(min(lato.x, lato.y) - 0.5);
	c = lerp(c, float3(1.0, 1.0, 0.2), linea * 0.6);
	for (int k = 0; k < info.y; ++k) {
		float d = length(w.xz - luci_pos[k].xz);
		float r = luci_pos[k].w;
		float3 col = saturate(luci_col[k].rgb * 3.0 + 0.2);
		float bordo = 1.0 - saturate(abs(d - r) / max(fwidth(d) * 1.5, 1e-4));
		c = lerp(c, col, bordo);
		if (d < r) c = lerp(c, col, 0.25 * (1.0 - d / r));
		if (d < 2.0) c = float3(1, 1, 1);
	}
	return c;
}

// Passo B: luci vere. Somma delle luci vicine (y negativa verso l'alto); attenuazione morbida fino al raggio; i fuochi
// tremolano. Restituisce quanto aggiungere, in proporzione al colore del pixel (una luce non accende il nero).
float3 luci(float3 w, bool terreno) {
	float3 somma = float3(0, 0, 0);
	for (int k = 0; k < info.y; ++k) {
		float3 dv = w - luci_pos[k].xyz;
		float r = luci_pos[k].w;
		float d2 = dot(dv, dv) / (r * r);
		// sul terreno le luci di Gravity sono gia' nella lightmap: li' contano solo i fuochi nostri
		if (d2 < 1.0 && (!terreno || luci_col[k].w > 0.0)) {
			float a = 1.0 - d2;
			a *= a;
			float f = luci_col[k].w;
			if (f > 0.0) {
				float t = regola.z * 6.0 + f * 7.0;
				a *= 0.85 + 0.09 * sin(t) + 0.06 * sin(t * 2.3 + f);
			}
			somma += luci_col[k].rgb * a;
		}
	}
	return somma;
}

float4 ps(PI i) : SV_Target {
	float4 c = i.d;
	if (f0a.x != 1) {
		float4 t = float4(1, 1, 1, 1);
		if (f0b.w != 0) t = tx0.Sample(sm0, f0b.z == 1 ? i.t1 : i.t0);
		c = fase(f0a, f0b, t, i, c);
		if (f1a.x != 1) {
			float4 t1 = float4(1, 1, 1, 1);
			if (f1b.w != 0) t1 = tx1.Sample(sm1, f1b.z == 0 ? i.t0 : i.t1);
			c = fase(f1a, f1b, t1, i, c);
		}
	}
	if (varie.x != 0) c.rgb = saturate(c.rgb + i.s.rgb);
	if (info.x == 1 && i.w.w > 0.5) c.rgb = prova_luci(c.rgb, i.w.xyz);
	if (info.x == 2 && i.w.w > 0.5 && varie.y != 0) {
		// terreno = seconda fase della texture accesa (lightmap): la luce c'e' gia', se ne aggiunge poca
		bool terreno = f1a.x != 1;
		float forza = regola.x * (terreno ? regola.y : 1.0);
		c.rgb = saturate(c.rgb + c.rgb * luci(i.w.xyz, terreno) * 2.0 * forza);
	}
	if (nebbia.w > 0.5) c.rgb = lerp(nebbia.rgb, c.rgb, i.s.a);
	if (alfa_test != 0) {
		float a = round(c.a * 255.0);
		bool ok = true;
		if (alfa_test == 1) ok = false;
		else if (alfa_test == 2) ok = a < alfa_rif;
		else if (alfa_test == 3) ok = a == alfa_rif;
		else if (alfa_test == 4) ok = a <= alfa_rif;
		else if (alfa_test == 5) ok = a > alfa_rif;
		else if (alfa_test == 6) ok = a != alfa_rif;
		else if (alfa_test == 7) ok = a >= alfa_rif;
		if (!ok) discard;
	}
	return c;
}

float4 ps_piatto(PI i) : SV_Target { return i.d; }

// strato delle cose nostre (motore_strato.cpp): un triangolo che copre tutto, pixel premoltiplicati
Texture2D strato : register(t2);
float4 vs_strato(uint id : SV_VertexID) : SV_Position {
	float2 p = float2((id << 1) & 2, id & 2);
	return float4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
}
float4 ps_strato(float4 p : SV_Position) : SV_Target {
	float4 c = strato.Load(int3(p.xy, 0));
	if (c.a == 0.0) discard;
	return c;
}
