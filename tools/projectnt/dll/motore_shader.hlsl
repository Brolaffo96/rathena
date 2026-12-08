// Project NT: shader del motore Direct3D 11 (motore_dispositivo.cpp).
// Non si compilano nel gioco (servirebbe d3dcompiler_47.dll, che su alcuni Windows manca): crea_shader.py li
// compila con fxc del Windows SDK in motore_shader.inc, che finisce dentro la DLL. Visual Studio rilancia
// crea_shader.py da solo quando questo file cambia (CustomBuild in projectnt_dll.vcxproj).

cbuffer Parametri : register(b0) {
	float2 scala; float alfa_rif; int alfa_test;
	int4 f0a; int4 f0b; int4 f1a; int4 f1b;
	float4 fattore; float4 nebbia; int4 varie;
};
Texture2D tx0 : register(t0);
Texture2D tx1 : register(t1);
SamplerState sm0 : register(s0);
SamplerState sm1 : register(s1);

struct VI { float4 p : POSITION; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };
struct PI { float4 p : SV_Position; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };

PI vs(VI i) {
	PI o;
	float w = i.p.w > 0.0 ? 1.0 / i.p.w : 1.0;
	// Direct3D 7: centro del pixel (0,0) in 0.0; Direct3D 11: in 0.5
	float x = (i.p.x + 0.5) * scala.x - 1.0;
	float y = 1.0 - (i.p.y + 0.5) * scala.y;
	o.p = float4(x * w, y * w, i.p.z * w, w);
	o.d = i.d; o.s = i.s; o.t0 = i.t0; o.t1 = i.t1;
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
