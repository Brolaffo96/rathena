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
	float4 inv[3]; float4 trasl; float4 proiez; int4 info; float4 regola; float4 regola2;
	float4 luci_pos[MAX_LUCI]; float4 luci_col[MAX_LUCI];
};
Texture2D tx0 : register(t0);
Texture2D tx1 : register(t1);
SamplerState sm0 : register(s0);
SamplerState sm1 : register(s1);

struct VI { float4 p : POSITION; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };
struct PI { float4 p : SV_Position; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1;
	float4 w : TEXCOORD2;    // w.xyz = posizione nel mondo (solo con info.x != 0), w.w = 1 se e' un punto del mondo
	float cz : TEXCOORD3; }; // distanza dalla telecamera (1 / rhw) per la seconda immagine delle luci
struct PO { float4 c : SV_Target0; float4 k : SV_Target1; }; // k: seconda immagine (profondita', tipo, -, sovrascrivi)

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
	o.cz = 0;
	if (i.p.w > 0.0 && i.p.w < 0.05) {
		float cz = 1.0 / i.p.w;
		o.cz = cz;
		o.w.w = 1.0;
		if (info.x != 0) {
			float3 c = float3((i.p.x - proiez.z) * cz / proiez.x, (i.p.y - proiez.w) * cz / proiez.y, cz) - trasl.xyz;
			o.w.xyz = c.x * inv[0].xyz + c.y * inv[1].xyz + c.z * inv[2].xyz;
		}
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
		// sul terreno le luci di Gravity (fuoco < 0) sono gia' nella lightmap: li' contano solo le luci nostre
		if (d2 < 1.0 && (!terreno || luci_col[k].w >= 0.0)) {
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

// posizione nel mondo del pixel (x, y del bersaglio come le coordinate del client, cz = distanza dalla telecamera)
float3 nel_mondo(float2 xy, float cz) {
	float3 c = float3((xy.x - proiez.z) * cz / proiez.x, (xy.y - proiez.w) * cz / proiez.y, cz) - trasl.xyz;
	return c.x * inv[0].xyz + c.y * inv[1].xyz + c.z * inv[2].xyz;
}

PO ps(PI i) {
	float4 c = i.d;
	if (f0a.x != 1) {
		float4 t = float4(1, 1, 1, 1);
		if (f0b.w != 0) t = tx0.Sample(sm0, f0b.z == 1 ? i.t1 : i.t0);
		c = fase(f0a, f0b, t, i, c);
		if (f1a.x != 1) {
			float4 t1 = float4(1, 1, 1, 1);
			if (f1b.w != 0) t1 = tx1.Sample(sm1, f1b.z == 0 ? i.t0 : i.t1);
			// Lightmap del terreno (fase 3a, diario del 09/12/2026): con /lightmap acceso il client mette la lightmap nella
			// fase 1 con MODULATEALPHA_ADDCOLOR (18): colore = luce colorata (rgb) + ombra (alfa) * terreno. Con le luci
			// nostre accese si decide noi quanto pesano le due parti (voci "Painted shadows" e "Painted glow").
			if (f1a.x == 18 && (info.z == 2 || info.z == 3)) // luci_debug = 2: alfa della lightmap (ombre); 3: rgb x4; 9: solo diario
				c.rgb = info.z == 2 ? t1.aaa : saturate(t1.rgb * 4.0);
			else if (f1a.x == 18 && info.x == 2)
				c.rgb = saturate(t1.rgb * regola2.z + lerp(1.0, t1.a, regola2.y) * c.rgb);
			else
				c = fase(f1a, f1b, t1, i, c);
		}
	}
	if (varie.x != 0) c.rgb = saturate(c.rgb + i.s.rgb);
	if (info.x == 1 && i.w.w > 0.5) c.rgb = prova_luci(c.rgb, i.w.xyz);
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
	// seconda immagine: i punti del mondo (non gli effetti che si sommano) dove il pixel e' pieno; tipo 1 = terreno
	// (opaco a strisce di triangoli), 2 = modelli e sprite. Interfaccia piena: tipo 0 (niente luce sotto).
	PO o;
	o.c = c;
	float pieno = varie.z != 0 ? step(0.5, c.a) : 1.0;
	if (i.w.w > 0.5)
		o.k = float4(i.cz, varie.w != 0 ? 1.0 : 2.0, 0, varie.y != 0 ? pieno : 0.0);
	else
		o.k = float4(0, 0, 0, varie.y != 0 ? (varie.z != 0 ? step(0.1, c.a) : 1.0) : 0.0);
	return o;
}

PO ps_piatto(PI i) { PO o; o.c = i.d; o.k = float4(0, 0, 0, 0); return o; }

// Passata delle luci (motore_dispositivo.cpp: prima dell'interfaccia, o alla presentazione): colore del fotogramma +
// seconda immagine. Notte (fase 2, regola.w da 0 a 1): la scena si scurisce e si raffredda (NOTTE), le luci la
// riaccendono a pozze. info.w = 1: passata prima dell'interfaccia, la notte vale anche per i pixel senza tipo (cielo).
static const float3 NOTTE = float3(0.36, 0.40, 0.62);
Texture2D fotogramma : register(t3);
Texture2D seconda : register(t4);
float4 ps_luci(float4 p : SV_Position) : SV_Target {
	int3 q = int3(p.xy, 0);
	float4 c = fotogramma.Load(q);
	float2 k = seconda.Load(q).xy;
	if (info.z == 1) // [motore] luci_debug = 1: terreno rosso, modelli e sprite verdi, il resto scuro
		return k.y < 0.5 ? float4(c.rgb * 0.3, 1) : float4(k.y < 1.5 ? 1.0 : 0.0, k.y > 1.5 ? 1.0 : 0.0, frac(k.x / 100.0), 1);
	float3 base = lerp(float3(1, 1, 1), NOTTE, regola.w);
	if (k.y < 0.5 || k.x <= 0.0) {
		if (info.w == 1)
			c.rgb *= base;
		return c;
	}
	bool terreno = k.y < 1.5;
	float3 w = nel_mondo(p.xy - 0.5, k.x); // centro del pixel di Direct3D 7 = intero
	// di notte le pozze dei lampioni vanno anche per terra: la forza sul terreno sale fino al 100%
	float3 l = luci(w, terreno) * 2.0 * regola.x * (terreno ? lerp(regola.y, 1.0, regola.w) : 1.0);
	// la luce schiarisce piu' di quanto colora (Simone, 09/12/2026: vicino al fuoco si diventava arancioni): il colore
	// della luce va verso il bianco della sua stessa intensita', ne resta solo regola2.x (voce "Light color")
	float lum = dot(l, float3(0.299, 0.587, 0.114));
	l = lerp(float3(lum, lum, lum), l, regola2.x);
	// morbido: molte luci vicine si avvicinano al colore + 1 (di giorno il doppio), mai oltre (niente "bruciato")
	c.rgb = saturate(c.rgb * (base + 1.0 - exp(-l)));
	return c;
}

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
