// Project NT: shader del motore Direct3D 11 (motore_dispositivo.cpp).
// Non si compilano nel gioco (servirebbe d3dcompiler_47.dll, che su alcuni Windows manca): crea_shader.py li
// compila con fxc del Windows SDK in motore_shader.inc, che finisce dentro la DLL. Visual Studio rilancia
// crea_shader.py da solo quando questo file cambia (CustomBuild in projectnt_dll.vcxproj).

cbuffer Parametri : register(b0) {
	float2 scala; float alfa_rif; int alfa_test;
	int4 f0a; int4 f0b; int4 f1a; int4 f1b;
	float4 fattore; float4 nebbia; int4 varie; int4 varie2;
};
// Mondo (motore_luci.cpp, struct Mondo in motore_d3d11.hpp): telecamera e luci, una volta per fotogramma
#define MAX_LUCI 64
#define MAX_VETRI 16
cbuffer Mondo : register(b1) {
	float4 inv[3]; float4 trasl; float4 proiez; int4 info; float4 regola; float4 regola2; float4 ambiente;
	float4 sole[5];
	float4 luci_pos[MAX_LUCI]; float4 luci_col[MAX_LUCI];
	float4 vetri[MAX_VETRI]; float4 vetri_col[MAX_VETRI]; int4 info2;
};
Texture2D tx0 : register(t0);
Texture2D tx1 : register(t1);
SamplerState sm0 : register(s0);
SamplerState sm1 : register(s1);

struct VI { float4 p : POSITION; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; };
struct PI { float4 p : SV_Position; float4 d : COLOR0; float4 s : COLOR1; float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1;
	float4 w : TEXCOORD2;    // w.xyz = posizione nel mondo (solo con info.x != 0), w.w = 1 se e' un punto del mondo
	float cz : TEXCOORD3;    // distanza dalla telecamera (1 / rhw) per la seconda immagine delle luci
	float lato : TEXCOORD4; };  // sprite: 0 da una parte, 1 dall'altra (luce a cilindro, fase 3c)
struct PO { float4 c : SV_Target0; float4 k : SV_Target1; // k: seconda immagine (profondita', tipo, -, sovrascrivi)
	float4 e : SV_Target2; };                             // e: strato degli effetti (magie, fiamme)

PI vs(VI i, uint id : SV_VertexID) {
	PI o;
	o.lato = varie2.x != 0 ? float(id & 1) : 0.5;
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
	// Gravitation: seconda trama con le stesse UV e lo stesso campionatore della prima.
	if (fb.w == 2)
		tex = i.t1.x > 0.5 ? tx1.Sample(sm0, i.t0) : tex;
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

// --- Ombre dei fuochi (fase 4d, 09/12/2026) ---------------------------------------------------------------------------
// Per i fuochi piu' vicini (al massimo PUNTI_MAX) i modelli della mappa si disegnano visti dal fuoco nelle 6 facce di un
// cubo (6 fette di un Texture2DArray per fuoco, come le facce di una cube map di Direct3D): profondita' prospettica
// della faccia, da PUNTO_VICINO al raggio della luce. Fuochi ed edifici non si muovono: le mappe si rifanno solo se
// cambia il fuoco del posto o i modelli (motore_dispositivo.cpp, ombre_punti).
#define PUNTI_MAX 8
static const float PUNTO_VICINO = 1.0;
static const float PUNTO_LATO = 512.0;
cbuffer OmbrePunti : register(b4) {
	int4 punto_slot[MAX_LUCI / 4]; // per ogni luce mandata (luci_pos): posto della sua mappa, -1 = senza ombra,
	                               // -2 = fuoco con l'ombra non pronta (non illumina)
	float4 punto_pos[PUNTI_MAX];   // posto -> posizione del fuoco, raggio (lontano)
	float4 punto_par;              // x = forza (voce "Fire shadows"), y = spostamento lungo la normale
	float4 punto_forza[PUNTI_MAX / 4]; // posto -> quanto e' accesa la luce del suo fuoco (compare piano: niente lampi);
	                                   // negativa = luce piccola sempre accesa, con la sola ombra dei personaggi (di
	                                   // forza -punto_forza): candele, lampade al muro (10/12/2026)
};
Texture2DArray<float> mappe_punti : register(t7);  // modelli (fissi)
Texture2DArray<float> mappe_punti2 : register(t8); // personaggi e mostri (a ogni fotogramma)
// faccia del cubo e coordinate per una direzione (stessa tabella delle cube map di Direct3D)
void faccia_cubo(float3 d, out int f, out float ma, out float2 uv) {
	float3 a = abs(d);
	float sc, tc;
	if (a.x >= a.y && a.x >= a.z) {
		if (d.x > 0) { f = 0; ma = d.x; sc = -d.z; tc = -d.y; } else { f = 1; ma = -d.x; sc = d.z; tc = -d.y; }
	} else if (a.y >= a.z) {
		if (d.y > 0) { f = 2; ma = d.y; sc = d.x; tc = d.z; } else { f = 3; ma = -d.y; sc = d.x; tc = -d.z; }
	} else {
		if (d.z > 0) { f = 4; ma = d.z; sc = d.x; tc = -d.y; } else { f = 5; ma = -d.z; sc = -d.x; tc = -d.y; }
	}
	uv = float2(sc, tc) / ma * 0.5 + 0.5;
}
float profondita_punto(float ma, float lontano) {
	float a = lontano / (lontano - PUNTO_VICINO);
	return a - a * PUNTO_VICINO / ma;
}
// 3x3 confronti (ps_4_0 non ha il confronto sugli array: 4 texel letti a mano con i pesi bilineari, bordi morbidi)
float confronto_punti(Texture2DArray<float> t, int2 q, float2 fr, int fetta, float rif) {
	q = clamp(q, 0, (int)PUNTO_LATO - 2);
	float4 l;
	l.x = t.Load(int4(q, fetta, 0)) >= rif ? 1.0 : 0.0;
	l.y = t.Load(int4(q + int2(1, 0), fetta, 0)) >= rif ? 1.0 : 0.0;
	l.z = t.Load(int4(q + int2(0, 1), fetta, 0)) >= rif ? 1.0 : 0.0;
	l.w = t.Load(int4(q + int2(1, 1), fetta, 0)) >= rif ? 1.0 : 0.0;
	return lerp(lerp(l.x, l.y, fr.x), lerp(l.z, l.w, fr.x), fr.y);
}
// punto_par.w = 1 (voce Shadow quality, Low e Medium): un confronto solo invece di nove, bordi piu' netti
float pcf_punti(Texture2DArray<float> t, float2 uv, int fetta, float rif) {
	float2 p = uv * PUNTO_LATO - 0.5;
	int2 p0 = int2(floor(p));
	float2 fr = p - floor(p);
	float somma = 0.0;
	[branch] if (punto_par.w > 0.5)
		somma = confronto_punti(t, p0, fr, fetta, rif) * 9.0;
	else {
		[unroll] for (int a = -1; a <= 1; ++a)
			[unroll] for (int b = -1; b <= 1; ++b)
				somma += confronto_punti(t, p0 + int2(a, b), fr, fetta, rif);
	}
	return somma / 9.0;
}
// 1 = illuminato dal fuoco k, 0 = in ombra. sprite = il pixel e' di un personaggio: solo l'ombra dei modelli (uno
// sprite non fa ombra su se stesso), come per il sole
float ombra_punto(int k, float3 w, float3 n, bool sprite) {
	int s = punto_slot[k >> 2][k & 3];
	if (s < 0 || punto_par.x <= 0.0) return 1.0;
	int f;
	float ma;
	float2 uv;
	faccia_cubo(w + n * punto_par.y - punto_pos[s].xyz, f, ma, uv);
	if (ma <= PUNTO_VICINO) return 1.0;
	// modelli: un po' verso il fuoco (niente "acne")
	float luce = pcf_punti(mappe_punti, uv, s * 6 + f, profondita_punto(ma * 0.985, punto_pos[s].w));
	if (!sprite) {
		// personaggi e mostri (passo 2): nella loro mappa non c'e' il terreno, quindi senza spostamenti (l'ombra parte
		// dai piedi)
		faccia_cubo(w - punto_pos[s].xyz, f, ma, uv);
		if (ma > PUNTO_VICINO)
			luce = min(luce, pcf_punti(mappe_punti2, uv, s * 6 + f, profondita_punto(ma * 0.999, punto_pos[s].w)));
	}
	float forza = punto_forza[s >> 2][s & 3];
	return lerp(1.0, luce, punto_par.x * (forza < 0.0 ? -forza : 1.0));
}
// quanto e' accesa la luce k: 1 senza ombra (Gravity, minuscole), 0 per un fuoco senza ombra pronta (slot -2: non passa
// i muri), altrimenti quanto e' comparso il suo posto (sale e scende in 0,4 s)
float accesa_punto(int k) {
	int s = punto_slot[k >> 2][k & 3];
	if (s == -2) return 0.0;
	if (s < 0) return 1.0;
	float forza = punto_forza[s >> 2][s & 3];
	return forza < 0.0 ? 1.0 : forza;
}

// Passo B: luci vere. Somma delle luci vicine (y negativa verso l'alto); attenuazione morbida fino al raggio; i fuochi
// tremolano. Restituisce quanto aggiungere, in proporzione al colore del pixel (una luce non accende il nero).
// Fase 3c: conta anche da che parte e' girata la superficie (n): una faccia rivolta alla luce si accende, una girata
// dall'altra parte resta scura. AVVOLGE ammorbidisce il passaggio (un po' di luce gira anche oltre il bordo).
static const float AVVOLGE = 0.35;
// buio (fase 4d): quanto le ombre dei fuochi tolgono anche alla luce della mappa (0-1), vicino al fuoco
// forte: la luce della lampada piu' forte da sola (per il tetto delle luci sovrapposte in ps_luci)
float3 luci(float3 w, float3 n, bool terreno, bool sprite, out float buio, out float3 forte) {
	float3 somma = float3(0, 0, 0);
	buio = 0.0;
	forte = float3(0, 0, 0);
	for (int k = 0; k < info.y; ++k) {
		float3 dv = w - luci_pos[k].xyz;
		float r = luci_pos[k].w;
		float d2 = dot(dv, dv) / (r * r);
		float verso = saturate((dot(n, -dv * rsqrt(max(dot(dv, dv), 1e-4))) + AVVOLGE) / (1.0 + AVVOLGE));
		// sprite con la luce quasi sotto i piedi (Basilica, Sanctuary lanciate su di se'): il cartoncino sta qualche
		// unita' verso la telecamera, quindi la luce gli resta "dietro" e lo lasciava scuro (Simone, 12/12/2026). Una
		// luce che ti circonda illumina da tutte le parti: vicino al centro la direzione conta sempre meno
		if (sprite)
			verso = lerp(1.0, verso, saturate(length(dv.xz) / 25.0));
		// sul terreno le luci di Gravity (fuoco < 0) sono gia' nella lightmap, ma solo quanto la voce "Painted glow"
		// (regola2.z): con il cerchio dipinto spento la loro luce sul terreno la mettiamo noi (Simone, 09/12/2026: nelle
		// fogne di Prontera la luce era fioca, accendendo Painted glow andava meglio)
		float gravita = (terreno && luci_col[k].w < 0.0) ? 1.0 - regola2.z : 1.0;
		float accesa = accesa_punto(k);
		if (d2 < 1.0 && accesa > 0.0) {
			// a: luce del fuoco, anche la parte gia' dipinta (per buio: l'ombra di una luce di Gravity con l'ombra deve
			// togliere il cerchio dipinto anche con Painted glow al 100%, 12/12/2026); si somma solo la parte gravita
			float a = 1.0 - d2;
			a *= a * accesa;
			float f = luci_col[k].w;
			if (f > 0.0) {
				float t = regola.z * 6.0 + f * 7.0;
				a *= 0.85 + 0.09 * sin(t) + 0.06 * sin(t * 2.3 + f);
			}
			float o = ombra_punto(k, w, n, sprite);
			buio = max(buio, (1.0 - o) * a);
			float3 questa = luci_col[k].rgb * a * gravita * verso * o;
			somma += questa;
			if (dot(questa, float3(0.299, 0.587, 0.114)) > dot(forte, float3(0.299, 0.587, 0.114)))
				forte = questa;
		}
	}
	return somma;
}

// Fase 3b: normali. Ogni triangolo di RO e' piatto: la normale e' il prodotto delle derivate della posizione nel mondo
// fra pixel vicini, girata verso la telecamera. Va nella seconda immagine insieme al tipo, impacchettata in un solo
// float (y = tipo * 65536 + nx * 256 + ny, normale in ottaedro a 8 bit per lato: valori interi, esatti in un float).
float3 telecamera() { return -(trasl.x * inv[0].xyz + trasl.y * inv[1].xyz + trasl.z * inv[2].xyz); }
float2 ottaedro(float3 n) {
	n /= abs(n.x) + abs(n.y) + abs(n.z) + 1e-6;
	float2 e = n.xy;
	if (n.z < 0.0) e = (1.0 - abs(n.yx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
	return e * 0.5 + 0.5;
}
float3 da_ottaedro(float2 e) {
	e = e * 2.0 - 1.0;
	float3 n = float3(e.x, e.y, 1.0 - abs(e.x) - abs(e.y));
	if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
	return normalize(n);
}
float impacchetta(float tipo, float3 n) {
	float2 e = round(saturate(ottaedro(n)) * 255.0);
	return tipo * 65536.0 + e.x * 256.0 + e.y;
}
// y della seconda immagine -> tipo (0 niente, 1 terreno, 2 modello, 3 sprite) e normale
// Valori interi: si aggiunge mezza unita' e si divide (13/12/2026). Prima floor(y / 65536 + 1e-4): con la normale in
// fondo alla tabella (e.x = 255, e.y >= 250, cioe' le facce girate verso -z, a puntini secondo la normale) il tipo
// diventava quello dopo, e il basamento e gli stendardi dei lampioni di Prontera erano in parte "sprite": ombre e luci a
// grana che tremava muovendo la telecamera (Simone, vista luci_debug = 6)
float tipo_di(float y) { return floor((y + 0.5) / 65536.0); }
float3 normale_di(float y) {
	float r = y - tipo_di(y) * 65536.0;
	float ex = floor((r + 0.5) / 256.0);
	return da_ottaedro(float2(ex, r - ex * 256.0) / 255.0);
}

// posizione nel mondo del pixel (x, y del bersaglio come le coordinate del client, cz = distanza dalla telecamera)
float3 nel_mondo(float2 xy, float cz) {
	float3 c = float3((xy.x - proiez.z) * cz / proiez.x, (xy.y - proiez.w) * cz / proiez.y, cz) - trasl.xyz;
	return c.x * inv[0].xyz + c.y * inv[1].xyz + c.z * inv[2].xyz;
}

// sprite come un cilindro ritto: s = 0..1 da un lato all'altro; al centro guarda la telecamera, ai lati di fianco
// (destra dello schermo = inv[0]), un po' verso l'alto (y negativa)
float3 normale_sprite(float y, float3 w) {
	float s = floor((y - 3.0 * 65536.0 + 0.5) / 256.0) / 255.0;
	float3 verso_cam = telecamera() - w;
	verso_cam.y = 0;
	verso_cam = normalize(verso_cam + float3(1e-4, 0, 0));
	float3 destra = inv[0].xyz;
	destra.y = 0;
	destra = normalize(destra + float3(0, 0, 1e-4));
	float t = (s - 0.5) * 2.6; // circa +-75 gradi
	return normalize(cos(t) * verso_cam + sin(t) * destra + float3(0, -0.35, 0));
}
float3 normale_pixel(float tipo, float y, float3 w) { return tipo > 2.5 ? normale_sprite(y, w) : normale_di(y); }

// --- Ombre del sole (fase 4) ---------------------------------------------------------------------------------------
// I modelli (edifici, alberi) del fotogramma, raccolti dal motore, si ridisegnano visti dal sole (proiezione
// ortografica, motore_luci.cpp) in una mappa delle profondita'; ps_luci la confronta con ogni pixel.
float3 sole_ls(float3 w) {
	return float3(dot(sole[0].xyz, w) + sole[0].w, dot(sole[1].xyz, w) + sole[1].w, dot(sole[2].xyz, w) + sole[2].w);
}
cbuffer Ombra : register(b2) { float ombra_rif; float3 ombra_vuoto; };
struct VO { float3 p : POSITION; float2 t : TEXCOORD0; float o : TEXCOORD1; }; // o: oggetto dell'RSW, -1 = altro
struct PIO { float4 p : SV_Position; float2 t : TEXCOORD0; float d : TEXCOORD1; }; // d: distanza dal fuoco (4d)
// i vertici arrivano gia' nel mondo: il motore ricorda i modelli visti nella mappa (anche fuori dallo schermo)
PIO vs_ombra(VO i) {
	PIO o;
	float3 s = sole_ls(i.p);
	o.p = float4(s.x * 2.0 - 1.0, 1.0 - s.y * 2.0, s.z, 1.0);
	o.t = i.t;
	o.d = 1000.0;
	return o;
}
// ombre dei fuochi (fase 4d): stessi vertici, visti dal fuoco in una faccia del cubo
cbuffer Faccia : register(b3) { float4 faccia_luce; int4 faccia_n; }; // posizione del fuoco, raggio; faccia 0-5,
// faccia_n.y = oggetto della lampada (-1 = nessuno): la lampada non fa ombra con la sua luce (la luce e' dentro il vetro)
PIO vs_ombra_punto(VO i) {
	PIO o;
	if (faccia_n.y >= 0 && abs(i.o - (float)faccia_n.y) < 0.5) { // fuori dallo spazio visto: il triangolo sparisce
		o.p = float4(0, 0, -2, 1);
		o.t = i.t;
		o.d = 0.0;
		return o;
	}
	float3 d = i.p - faccia_luce.xyz;
	float ma, sc, tc;
	int f = faccia_n.x;
	if (f == 0) { ma = d.x; sc = -d.z; tc = -d.y; }
	else if (f == 1) { ma = -d.x; sc = d.z; tc = -d.y; }
	else if (f == 2) { ma = d.y; sc = d.x; tc = d.z; }
	else if (f == 3) { ma = -d.y; sc = d.x; tc = -d.z; }
	else if (f == 4) { ma = d.z; sc = d.x; tc = -d.y; }
	else { ma = -d.z; sc = -d.x; tc = -d.y; }
	float a = faccia_luce.w / (faccia_luce.w - PUNTO_VICINO);
	o.p = float4(sc, -tc, a * ma - a * PUNTO_VICINO, ma);
	o.t = i.t;
	o.d = length(d);
	return o;
}
// tutto fa ombra, anche il braciere intorno alla sua fiamma (Simone, 09/12/2026: nelle fogne di Prontera mancava
// l'ombra della gabbia di ferro intorno al fuoco; prima si saltava quello entro 7 unita'). ombra_vuoto.x = 1: gruppo
// senza texture (niente alpha test)
void ps_ombra_punto(PIO i) {
	if (ombra_vuoto.x < 0.5 && tx0.Sample(sm0, i.t).a * 255.0 < ombra_rif) discard;
}
// modelli con l'alpha test (foglie, inferriate): niente ombra dove la texture e' trasparente
void ps_ombra(PIO i) {
	if (tx0.Sample(sm0, i.t).a * 255.0 < ombra_rif) discard;
}
Texture2D<float> mappa_ombre : register(t5);  // modelli
Texture2D<float> mappa_ombre2 : register(t6); // personaggi e mostri
SamplerComparisonState sm_ombre : register(s2);
// 1 = al sole, 0 = in ombra (3x3 campioni con il confronto: bordi morbidi)
float campiona_ombra(Texture2D<float> t, float3 s, float scarto) {
	float somma = 0.0;
	[branch] if (sole[4].w > 0.5) // voce Shadow quality = Low: un campione solo
		somma = t.SampleCmpLevelZero(sm_ombre, s.xy, s.z - scarto) * 9.0;
	else {
		[unroll] for (int a = -1; a <= 1; ++a)
			[unroll] for (int b = -1; b <= 1; ++b)
				somma += t.SampleCmpLevelZero(sm_ombre, s.xy + float2(a, b) * sole[3].z, s.z - scarto);
	}
	return somma / 9.0;
}
// sprite = true: solo l'ombra dei modelli (uno sprite non fa ombra su se stesso)
float luce_sole(float3 w, float3 n, bool sprite) {
	int mappe = (int)(sole[3].w + 0.5);
	if (mappe == 0) return 1.0;
	float3 s = sole_ls(w + n * sole[3].y);
	if (s.x <= 0.0 || s.x >= 1.0 || s.y <= 0.0 || s.y >= 1.0) return 1.0;
	float luce = 1.0;
	if (mappe & 1) luce = campiona_ombra(mappa_ombre, s, 0.0006);
	// personaggi: nella loro mappa non c'e' il terreno (niente "acne"), quindi senza spostamenti: l'ombra parte dai
	// piedi (con lo scarto dei modelli partiva qualche unita' piu' in la')
	if ((mappe & 2) && !sprite) luce = min(luce, campiona_ombra(mappa_ombre2, sole_ls(w), 0.00002));
	return luce;
}

// vetro di un lampione acceso (13/12/2026): pixel di un modello a meno di VETRO_RAGGIO da una lampada accesa, con la
// texel chiara e calda (vetro, fiamma; non il ferro scuro). Si guarda la texture, non il colore finale: Gravity
// ombreggia i modelli col suo sole e un lato del vetro era piu' luminoso degli altri, anche di giorno (Simone,
// 13/12/2026, Prontera). Tutti i lati prendono il colore della texture, schiarito. quanto = 0 niente, 1 acceso.
static const float VETRO_RAGGIO = 14.0; // solo texture dei vetri (varie2.w): basta stare vicino a una lampada accesa
float3 vetro_acceso(float3 tex, float3 w, out float quanto) {
	quanto = 0.0;
	float lum = dot(tex, float3(0.299, 0.587, 0.114));
	float chiaro = smoothstep(0.45, 0.65, lum); // nella texture del vetro: non la cornice (fino a ~0,45; vetro 0,7-0,9)
	if (chiaro <= 0.0) return tex;
	float3 col = float3(1, 1, 1);
	for (int j = 0; j < info2.x; ++j) {
		// solo in orizzontale: il vetro e' gia' riconosciuto dalla texture, e l'altezza del punto della lampada (dal
		// modello, righe P) puo' essere spostata di qualche unita' rispetto al vetro disegnato (13/12/2026: con la
		// distanza in 3D il vetro di Prontera restava spento)
		float d = length(w.xz - vetri[j].xz);
		float a = smoothstep(VETRO_RAGGIO, VETRO_RAGGIO * 0.6, d) * vetri[j].w;
		if (a > quanto) { quanto = a; col = vetri_col[j].rgb; }
	}
	quanto = saturate(quanto * chiaro * info2.y / 100.0);
	// tutti i lati uguali e chiari come il lato al sole di Gravity: il colore della texture portato a luminosita' alta
	float3 pieno = tex / max(lum, 0.05) * 0.92;
	return saturate(lerp(pieno, col, 0.2));
}

PO ps(PI i) {
	// normale (fase 3b): le derivate vanno prese fuori dai rami e prima del discard
	float3 n = cross(ddx(i.w.xyz), ddy(i.w.xyz));
	n = dot(n, n) > 1e-12 ? normalize(n) : float3(0, -1, 0);
	if (dot(n, telecamera() - i.w.xyz) < 0.0) n = -n;
	// sprite girati allo specchio: i vertici arrivano in ordine inverso; con la derivata si vede verso dove cresce
	// "lato" sullo schermo e lo si rigira, cosi' 0 e' sempre a sinistra
	float lato = ddx(i.lato) < 0.0 ? 1.0 - i.lato : i.lato;
	float4 c = i.d;
	float4 t = float4(1, 1, 1, 1);
	bool con_tex = false;
	if (f0a.x != 1) {
		if (f0b.w != 0) { t = tx0.Sample(sm0, f0b.z == 1 ? i.t1 : i.t0); con_tex = true; }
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
	// nebbia della mappa (fogparametertable di Gravity); nebbia.w = quanta, voce Display > Fog (12/12/2026)
	if (nebbia.w > 0.0) c.rgb = lerp(nebbia.rgb, c.rgb, lerp(1.0, i.s.a, nebbia.w));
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
	// (opaco a strisce di triangoli), 2 = modelli (opachi), 3 = sprite (con la trasparenza), piu' la normale.
	// Interfaccia piena: tipo 0 (niente luce sotto).
	if (varie2.y != 0) // alone giallo dei fuochi di Gravity: voce Fire halo
		c.a *= (varie2.y - 1) / 100.0;
	PO o;
	o.c = c;
	// sprite (tipo 3) = rettangolo di 4 vertici con la trasparenza, rivolto alla telecamera (varie2.x); al posto della normale (guarda sempre la
	// telecamera) la posizione da sinistra a destra. Le altre superfici trasparenti (l'acqua) sono superfici come i
	// modelli, e coprono dove si vedono appena: prima erano "sprite" solo dove l'alfa superava 0,5 e l'acqua delle fogne
	// di Prontera passava fra due luci diverse (Simone, 09/12/2026)
	bool sprite = varie.z != 0 && varie2.x != 0;
	// modelli (opachi, mondo) vicino a un lampione acceso: il vetro si accende (tipo 4 nella seconda immagine)
	float vetro = 0.0;
	if (info2.x > 0 && varie2.w != 0 && con_tex && i.w.w > 0.5 && varie.w == 0 && !sprite && varie2.z == 0) {
		float3 acceso = vetro_acceso(t.rgb, i.w.xyz, vetro);
		c.rgb = lerp(c.rgb, acceso, vetro);
		o.c.rgb = c.rgb; // o.c e' gia' stato scritto sopra (13/12/2026: senza questa riga il vetro non cambiava mai)
	}
	float pieno = varie.z == 0 ? 1.0 : (sprite ? step(0.5, c.a) : step(0.1, c.a));
	float y = sprite ? 3.0 * 65536.0 + round(saturate(lato) * 255.0) * 256.0
	                 : impacchetta(varie.w != 0 ? 1.0 : (vetro > 0.5 ? 4.0 : 2.0), n);
	// strato degli effetti (10/12/2026): un effetto va solo li' (blend in stato_blend); tutto il resto copre gli effetti
	// gia' disegnati sotto di lui quanto e' pieno
	if (varie2.z != 0)
		o.e = float4(c.rgb, varie.z != 0 ? c.a : 1.0);
	else
		o.e = float4(0, 0, 0, varie.y != 0 ? (varie.z != 0 ? c.a : 1.0) : 0.0);
	if (i.w.w > 0.5)
		o.k = float4(i.cz, y, 0, varie.y != 0 ? pieno : 0.0);
	else
		o.k = float4(0, 0, 0, varie.y != 0 ? (varie.z != 0 ? step(0.1, c.a) : 1.0) : 0.0);
	return o;
}

PO ps_piatto(PI i) { PO o; o.c = i.d; o.k = float4(0, 0, 0, 0); o.e = float4(0, 0, 0, 0); return o; }

// Passata delle luci (motore_dispositivo.cpp: prima dell'interfaccia, o alla presentazione): colore del fotogramma +
// seconda immagine. Notte (fase 2, regola.w da 0 a 1): la scena si scurisce e si raffredda (NOTTE), le luci la
// riaccendono a pozze. info.w = 1: passata prima dell'interfaccia, la notte vale anche per i pixel senza tipo (cielo).
static const float3 NOTTE = float3(0.36, 0.40, 0.62);
Texture2D fotogramma : register(t3);
Texture2D seconda : register(t4);
static const float LUCE_TETTO = 1.4; // tetto morbido delle luci sovrapposte (luminosita')

// Lampioni accesi di notte (13/12/2026, Simone: "accendiamo veramente i lampioni"). Il modello resta quello di Gravity
// (lampada spenta): vetri[] sono i punti delle lampade accese piu' vicine (motore_luci.cpp, righe P "solo di notte").
// - vetro: i pixel dei modelli a meno di VETRO_RAGGIO dalla lampada, chiari e caldi (vetro, fiamma; non il ferro scuro),
//   non li scurisce la notte e brillano un po' nel colore della lampada;
// - alone: un bagliore morbido sullo schermo intorno alla lampada, nascosto da quello che sta davanti.
// Forza: voce Street lamp glow (info2.y, %).
static const float ALONE_RAGGIO = 14.0;
// alone dei lampioni (sopra la scena, prima degli effetti); cz = distanza del pixel dalla telecamera (0 = niente)
float3 alone_lampade(float2 xy, float cz) {
	float3 somma = float3(0, 0, 0);
	for (int j = 0; j < info2.x; ++j) {
		float3 w = vetri[j].xyz;
		// contrario di nel_mondo: w = c.x * inv[0] + c.y * inv[1] + c.z * inv[2], c = punto della telecamera - trasl
		float3 bc = cross(inv[1].xyz, inv[2].xyz), ca = cross(inv[2].xyz, inv[0].xyz), ab = cross(inv[0].xyz, inv[1].xyz);
		float det = dot(inv[0].xyz, bc);
		if (abs(det) < 1e-12) continue;
		float3 v = float3(dot(w, bc), dot(w, ca), dot(w, ab)) / det + trasl.xyz;
		if (v.z <= 1.0) continue;
		if (cz > 0.0 && cz < v.z - 6.0) continue; // c'e' qualcosa davanti alla lampada
		float2 s = float2(v.x * proiez.x / v.z + proiez.z, v.y * proiez.y / v.z + proiez.w);
		float r = ALONE_RAGGIO * proiez.x / v.z;
		float2 dd = (xy - s) / max(r, 1.0);
		float e = dot(dd, dd);
		if (e > 4.0) continue;
		somma += vetri_col[j].rgb * vetri[j].w * vetri_col[j].w * (0.30 * exp(-e * 2.5) + 0.25 * exp(-e * 12.0));
	}
	return somma * (info2.y / 100.0);
}
float4 luce_pixel(float4 p) {
	int3 q = int3(p.xy, 0);
	float4 c = fotogramma.Load(q);
	float2 k = seconda.Load(q).xy;
	float tipo = tipo_di(k.y);
	if (info.z == 1) // [motore] luci_debug = 1: terreno rosso, modelli verdi, sprite gialli, il resto scuro
		return tipo < 0.5 ? float4(c.rgb * 0.3, 1) : float4(tipo < 1.5 || tipo > 2.5 ? 1.0 : 0.0, tipo > 1.5 ? 1.0 : 0.0,
			frac(k.x / 100.0), 1);
	if (info.z == 4) // luci_debug = 4: normali (rosso = x, verde = in alto, blu = z), il resto scuro
		return tipo < 0.5 ? float4(c.rgb * 0.3, 1) :
			float4(normale_pixel(tipo, k.y, nel_mondo(p.xy - 0.5, k.x)) * float3(0.5, -0.5, 0.5) + 0.5, 1);
	float3 base = lerp(float3(1, 1, 1), NOTTE, regola.w);
	if (tipo > 3.5) // vetro di un lampione acceso (vetro_acceso in ps): ne' notte ne' luci
		return c;
	if (tipo < 0.5 || k.x <= 0.0) {
		if (info.w == 1)
			c.rgb *= base;
		return c;
	}
	if (info.z == 6) { // luci_debug = 6: ombre dei fuochi. Rosso = modelli e terreno, verde = personaggi e altri sprite;
		// blu = il pixel stesso e' uno sprite
		float3 wq = nel_mondo(p.xy - 0.5, k.x), nq = normale_pixel(tipo, k.y, wq);
		float om = 0.0, os = 0.0;
		for (int j = 0; j < info.y; ++j) {
			float3 dv = wq - luci_pos[j].xyz;
			int sl = punto_slot[j >> 2][j & 3];
			if (sl < 0 || dot(dv, dv) > luci_pos[j].w * luci_pos[j].w) continue;
			int fa; float ma; float2 uv;
			faccia_cubo(wq + nq * punto_par.y - punto_pos[sl].xyz, fa, ma, uv);
			om = max(om, 1.0 - pcf_punti(mappe_punti, uv, sl * 6 + fa, profondita_punto(ma * 0.985, punto_pos[sl].w)));
			faccia_cubo(wq - punto_pos[sl].xyz, fa, ma, uv);
			os = max(os, 1.0 - pcf_punti(mappe_punti2, uv, sl * 6 + fa, profondita_punto(ma * 0.999, punto_pos[sl].w)));
		}
		return float4(c.rgb * 0.35 + float3(om, os, tipo > 2.5 ? 1.0 : 0.0) * 0.65, 1);
	}
	bool terreno = tipo < 1.5;
	float3 w = nel_mondo(p.xy - 0.5, k.x); // centro del pixel di Direct3D 7 = intero
	// ombre del sole (fase 4): solo sulle facce rivolte al sole (le altre le scurisce gia' Gravity)
	{
		float3 nn = normale_pixel(tipo, k.y, w);
		float verso = saturate(dot(nn, sole[4].xyz) * 4.0);
		if (tipo > 2.5) verso = 1.0;
		float o = (1.0 - luce_sole(w, nn, tipo > 2.5)) * sole[3].x * verso;
		base *= 1.0 - o;
		if (info.z == 5) // luci_debug = 5: ombre del sole in rosso
			return float4(lerp(c.rgb * 0.5, float3(1, 0, 0), o), 1);
	}
	// di notte le pozze dei lampioni vanno anche per terra: la forza sul terreno sale fino al 100%
	float buio;
	// terreno: la lightmap ha gia' la luce dipinta quanto "Painted glow"; il resto lo aggiungiamo noi (con Painted glow a 0
	// la luce dei fuochi sul terreno e' piena, come su modelli e personaggi; "Light on the ground" vale col cerchio acceso)
	float sul_terreno = lerp(lerp(1.0, regola.y, regola2.z), 1.0, regola.w);
	float3 forte;
	float scala_l = 2.0 * regola.x * (terreno ? sul_terreno : 1.0);
	float3 l = luci(w, normale_pixel(tipo, k.y, w), terreno, tipo > 2.5, buio, forte) * scala_l;
	forte *= scala_l;
	// personaggi e mostri: la luce schiarisce piu' di quanto colora (Simone, 09/12/2026: vicino al fuoco si diventava
	// arancioni): il colore va verso il bianco della sua intensita', ne resta regola2.x (voce "Light color"). Terreno e
	// modelli prendono il colore vero della fiamma (pavimento caldo come in Legends of Old Prontera)
	if (tipo > 2.5) {
		float lum = dot(l, float3(0.299, 0.587, 0.114));
		l = lerp(float3(lum, lum, lum), l, regola2.x);
	}
	// piu' luci sovrapposte (Lighthalzen, Rachel: file di lampioni a 3-4 celle) non si sommano all'infinito: la lampada
	// piu' forte resta intera (anche un fuoco vicinissimo: Simone, 09/12/2026, con il tetto su tutta la somma l'ombra
	// della gabbia delle fogne si era schiarita), le altre si aggiungono sempre meno, fino a LUCE_TETTO in tutto (oltre
	// la piu' forte). Si misura la luminosita' e si scala il colore, cosi' la tinta non cambia
	{
		float lf = dot(forte, float3(0.299, 0.587, 0.114));
		float lum = dot(l, float3(0.299, 0.587, 0.114));
		float extra = lum - lf;
		float spazio = max(LUCE_TETTO - lf, 0.0);
		if (extra > 1e-4) {
			float nuova = spazio > 1e-4 ? spazio * (1.0 - exp(-extra / spazio)) : 0.0;
			l = forte + (l - forte) * (nuova / extra);
		}
	}
	// sprite (fase 3d): prima la luce della mappa (nei dungeon scuri non brillano piu'), poi i fuochi
	float3 amb = tipo > 2.5 ? ambiente.rgb : float3(1, 1, 1);
	// le ombre dei fuochi tolgono la luce del fuoco e il cerchio dipinto da Gravity intorno al fuoco, quanto la voce
	// Painted glow (buio cala con la distanza come la luce)
	base *= 1.0 - saturate(buio * punto_par.z * regola2.z);
	// luce vera (fase 5, 09/12/2026): la luce dei fuochi si somma senza tetto (prima al massimo +1 con 1 - exp(-l)) e
	// solo alla fine si avvicina piano al bianco: dove non arriva luce il pixel resta identico, vicino al fuoco anche un
	// pavimento scuro si scalda e si accende, e niente si brucia
	float3 x0 = saturate(c.rgb * base * amb);
	c.rgb = x0 + (1.0 - x0) * (1.0 - exp(-(c.rgb * l) / max(1.0 - x0, 1e-3)));
	return c;
}

// Effetti (magie, fiamme, 10/12/2026): stanno in uno strato loro e si mettono sopra la scena gia' illuminata. Prima
// finivano nella scena: di notte un'esplosione sbiancava il pavimento e la passata lo scuriva tutto in macchie blu piatte,
// e i loro rettangoli restavano senza luce (Simone: Storm Gust e Lord of Vermilion di notte).
Texture2D strato_effetti : register(t9); // rgb = luce dell'effetto, a = quanto copre la scena
float4 ps_luci(float4 p : SV_Position) : SV_Target {
	float4 c = luce_pixel(p);
	if (info.x == 2 && info2.x > 0) {
		float2 k = seconda.Load(int3(p.xy, 0)).xy;
		// alla presentazione l'interfaccia e' gia' nel fotogramma: l'alone solo sui pixel del mondo
		if (info.w == 1 || tipo_di(k.y) > 0.5)
			c.rgb = saturate(c.rgb + alone_lampade(p.xy - 0.5, tipo_di(k.y) > 0.5 ? k.x : 0.0));
	}
	float4 e = strato_effetti.Load(int3(p.xy, 0));
	c.rgb = saturate(c.rgb * (1.0 - e.a) + e.rgb);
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
