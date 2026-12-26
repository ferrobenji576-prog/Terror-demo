// ============================================================
//  LA CABAÑA: horror en primera persona para PS2 (Tyra)
//  Un mapa, cabaña de troncos, pasto y tierra, linterna con batería.
//
//  Compilar con Tyra: make USE_TYRA=1   (ver Makefile)
//  Sin Tyra compila igual con stubs (no dibuja nada, sirve para probar el build).
// ============================================================
#ifdef USE_TYRA
#include <tyra>            // ajustar al header de tu versión de Tyra
#endif
#include <math.h>
#include <stdint.h>

// ---------- tipos y matemática ----------
struct V3  { float x, y, z; };
struct Col { float r, g, b; };

static inline V3 v3(float x, float y, float z) { V3 v = {x, y, z}; return v; }
static inline V3 operator+(V3 a, V3 b) { return v3(a.x+b.x, a.y+b.y, a.z+b.z); }
static inline V3 operator-(V3 a, V3 b) { return v3(a.x-b.x, a.y-b.y, a.z-b.z); }
static inline V3 operator*(V3 a, float s) { return v3(a.x*s, a.y*s, a.z*s); }
static inline float dot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float smooth(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
static inline Col mulc(Col c, float k) { Col r = {c.r*k, c.g*k, c.b*k}; return r; }
static inline Col mixc(Col a, Col b, float t) {
    Col r = {a.r + (b.r-a.r)*t, a.g + (b.g-a.g)*t, a.b + (b.b-a.b)*t};
    return r;
}

// Aleatorio determinístico (sin libc pesada)
static uint32_t rng = 12345u;
static float frand() {
    rng = rng * 1664525u + 1013904223u;
    return (rng >> 8) * (1.0f / 16777216.0f);
}

// ---------- entrada ----------
struct Pad {
    float lx, ly, rx, ry;   // sticks -1..1
    bool  jump, toggleFlash, run;
};

// ---------- capa de plataforma (implementada abajo, al final del archivo) ----------
namespace gfx {
    void init();
    bool frameBegin();                       // false = salir
    void frameEnd();
    void clear();
    void setView(V3 eye, V3 at);
    void tri(V3 a, Col ca, V3 b, Col cb, V3 c, Col cc);
    void readPad(Pad& p);
    void shutdown();
}
namespace audio {
    void play(int id);                       // 0 = crujido, 1 = susurro, etc.
}

// ---------- terreno ----------
static const int   GN = 40;        // celdas por lado
static const float GS = 2.0f;      // tamaño de celda en metros (mapa de 80 m)

static float hfield(float x, float z) {
    float r = sqrtf(x*x + z*z);
    float k = smooth(5.0f, 14.0f, r);            // plano alrededor de la cabaña
    float h = 0.55f * sinf(x*0.21f + 1.3f) * cosf(z*0.17f)
            + 0.25f * sinf(x*0.63f - z*0.48f);
    return h * k;
}

static inline bool insideCabin(float x, float z) {
    return fabsf(x) < 3.8f && fabsf(z) < 2.8f;
}
static float floorY(float x, float z) {
    return insideCabin(x, z) ? 0.1f : hfield(x, z);
}

// ---------- linterna y luz ----------
struct Flash { V3 pos, dir; float on; float flicker; };
static Flash gFlash = {v3(0,0,0), v3(0,0,-1), 0.0f, 1.0f};
static const float gAmbient = 0.05f;   // casi negro sin linterna

static float lightAt(V3 p, V3 n) {
    V3 d = p - gFlash.pos;
    float dist = len(d);
    float k = 0.0f;
    if (dist > 0.001f) {
        V3 dn = d * (1.0f / dist);
        float cone   = dot(dn, gFlash.dir);                 // 1 = centro del haz
        float spot   = smooth(0.86f, 0.97f, cone);          // cono de ~15-30 grados
        float fall   = 1.0f - smooth(3.0f, 16.0f, dist);    // alcance
        float facing = clampf(-dot(n, dn), 0.0f, 1.0f);     // superficie mirando a la luz
        k = spot * fall * (0.35f + 0.65f * facing) * gFlash.on * gFlash.flicker;
    }
    return gAmbient + k * 1.1f;
}

// ---------- geometría ----------
struct Box { V3 mn, mx; Col c; };
static const int MAX_SOLIDS = 128;
static Box gSolids[MAX_SOLIDS];
static int gNSolid = 0;
static Box gFloor;

static void addSolid(V3 mn, V3 mx, Col c) {
    if (gNSolid < MAX_SOLIDS) {
        Box b = {mn, mx, c};
        gSolids[gNSolid++] = b;
    }
}

static void quad(V3 a, V3 b, V3 c, V3 d, V3 n, Col base) {
    V3 ce = (a + b + c + d) * 0.25f;
    Col k = mulc(base, lightAt(ce, n));
    gfx::tri(a, k, b, k, c, k);
    gfx::tri(a, k, c, k, d, k);
}

static void triFlat(V3 a, V3 b, V3 c, V3 n, Col base) {
    V3 ce = (a + b + c) * (1.0f / 3.0f);
    Col k = mulc(base, lightAt(ce, n));
    gfx::tri(a, k, b, k, c, k);
}

static void drawBox(const Box& bx) {
    V3 mn = bx.mn, mx = bx.mx;
    V3 p0 = v3(mn.x, mn.y, mn.z), p1 = v3(mx.x, mn.y, mn.z);
    V3 p2 = v3(mx.x, mn.y, mx.z), p3 = v3(mn.x, mn.y, mx.z);
    V3 p4 = v3(mn.x, mx.y, mn.z), p5 = v3(mx.x, mx.y, mn.z);
    V3 p6 = v3(mx.x, mx.y, mx.z), p7 = v3(mn.x, mx.y, mx.z);
    quad(p4, p5, p6, p7, v3(0, 1, 0),  bx.c);   // arriba
    quad(p0, p1, p5, p4, v3(0, 0,-1),  bx.c);   // -z
    quad(p1, p2, p6, p5, v3(1, 0, 0),  bx.c);   // +x
    quad(p2, p3, p7, p6, v3(0, 0, 1),  bx.c);   // +z
    quad(p3, p0, p4, p7, v3(-1, 0, 0), bx.c);   // -x
}

// Un segmento de tronco. alongX: pared a lo largo de X (frente/fondo).
static void addSeg(bool alongX, float fixed, float s0, float s1,
                   float y0, float y1, Col c) {
    if (alongX) addSolid(v3(s0, y0, fixed-0.15f), v3(s1, y1, fixed+0.15f), c);
    else        addSolid(v3(fixed-0.15f, y0, s0), v3(fixed+0.15f, y1, s1), c);
}

// Fila de troncos con hueco de puerta (frente) o ventana (izquierda).
static void addWallRow(bool alongX, float fixed, float a, float b,
                       float y0, float y1, Col c) {
    bool door   =  alongX && fixed > -3.1f && fixed < -2.9f && y0 < 2.05f;
    bool window = !alongX && fixed > -4.1f && fixed < -3.9f && y0 > 1.15f && y1 < 1.85f;
    if (!door && !window) { addSeg(alongX, fixed, a, b, y0, y1, c); return; }
    float g0 = door ? -0.6f : -1.0f;
    float g1 = door ?  0.6f :  1.0f;
    if (g0 > a) addSeg(alongX, fixed, a,  g0, y0, y1, c);
    if (g1 < b) addSeg(alongX, fixed, g1, b,  y0, y1, c);
}

static void buildCabin() {
    gNSolid = 0;
    for (int row = 0; row < 9; row++) {            // 9 hiladas de 0.3 m = 2.7 m
        float y0 = row * 0.3f, y1 = y0 + 0.3f;
        Col base = (row & 1) ? Col{0.34f, 0.20f, 0.11f} : Col{0.26f, 0.14f, 0.07f};
        Col c = mulc(base, 0.9f + 0.2f * frand());  // variación entre troncos
        addWallRow(true,  -3.0f, -4.15f, 4.15f, y0, y1, c);   // frente (puerta)
        addWallRow(true,   3.0f, -4.15f, 4.15f, y0, y1, c);   // fondo
        addWallRow(false, -4.0f, -3.15f, 3.15f, y0, y1, c);   // izquierda (ventana)
        addWallRow(false,  4.0f, -3.15f, 3.15f, y0, y1, c);   // derecha
    }
    // muebles (colisionan)
    addSolid(v3(-3.9f, 0.0f, -2.9f), v3(-3.6f, 1.8f, -1.8f), Col{0.20f, 0.12f, 0.06f}); // ropero
    addSolid(v3(-2.8f, 0.0f,  1.2f), v3(-1.6f, 0.85f, 2.0f), Col{0.40f, 0.27f, 0.14f}); // mesa
    addSolid(v3( 2.2f, 0.1f, -2.7f), v3( 3.7f, 0.55f,-0.8f), Col{0.30f, 0.28f, 0.26f}); // cama
    addSolid(v3(-0.5f, 0.1f,  1.0f), v3( 0.2f, 0.55f, 1.7f), Col{0.30f, 0.18f, 0.09f}); // silla

    gFloor = {v3(-3.85f, -0.05f, -2.85f), v3(3.85f, 0.1f, 2.85f), Col{0.36f, 0.24f, 0.13f}};
}

// Árboles secos alrededor (colisionan)
static void buildTrees() {
    for (int t = 0; t < 28; t++) {
        float ang = frand() * 6.2831853f;
        float r   = 12.0f + frand() * 26.0f;
        float x = cosf(ang) * r, z = sinf(ang) * r;
        float y0 = hfield(x, z);
        float h  = 4.0f + frand() * 3.0f;
        addSolid(v3(x-0.2f, y0, z-0.2f), v3(x+0.2f, y0+h, z+0.2f), Col{0.16f, 0.12f, 0.09f});
    }
}

static void drawRoof() {
    Col rc = {0.12f, 0.08f, 0.05f};
    V3 A = v3(-4.4f, 2.7f, -3.4f), B = v3(-4.4f, 2.7f,  3.4f);
    V3 C = v3( 0.0f, 4.3f,  3.4f), D = v3( 0.0f, 4.3f, -3.4f);
    V3 E = v3( 4.4f, 2.7f, -3.4f), F = v3( 4.4f, 2.7f,  3.4f);
    quad(A, B, C, D, v3(-0.7f, 0.7f, 0), rc);   // faldón izquierdo
    quad(D, C, F, E, v3( 0.7f, 0.7f, 0), rc);   // faldón derecho

    Col gc = {0.30f, 0.18f, 0.10f};             // tímpanos
    triFlat(v3(-4.2f,2.7f,-3.2f), v3(4.2f,2.7f,-3.2f), v3(0,4.3f,-3.2f), v3(0,0,-1), gc);
    triFlat(v3(-4.2f,2.7f, 3.2f), v3(4.2f,2.7f, 3.2f), v3(0,4.3f, 3.2f), v3(0,0, 1), gc);
}

// ---------- terreno: pasto y tierra ----------
static V3  gPos [(GN+1)*(GN+1)];
static Col gBase[(GN+1)*(GN+1)];

static void buildGround() {
    Col grass = {0.14f, 0.30f, 0.10f};
    Col earth = {0.30f, 0.21f, 0.12f};
    for (int j = 0; j <= GN; j++) {
        for (int i = 0; i <= GN; i++) {
            float x = (i - GN/2) * GS;
            float z = (j - GN/2) * GS;
            int idx = j * (GN+1) + i;
            gPos[idx] = v3(x, hfield(x, z), z);
            float patch = sinf(x*0.40f) * sinf(z*0.37f) + 0.3f * sinf(x*1.10f + z*0.9f);
            float dirt  = smooth(0.35f, 0.75f, patch);
            gBase[idx]  = mulc(mixc(grass, earth, dirt), 0.9f + 0.2f * frand());
        }
    }
}

static void drawGround() {
    V3 up = v3(0, 1, 0);
    for (int j = 0; j < GN; j++) {
        for (int i = 0; i < GN; i++) {
            int a = j*(GN+1) + i, b = a+1, c = a+(GN+1), d = c+1;
            Col ca = mulc(gBase[a], lightAt(gPos[a], up));
            Col cb = mulc(gBase[b], lightAt(gPos[b], up));
            Col cc = mulc(gBase[c], lightAt(gPos[c], up));
            Col cd = mulc(gBase[d], lightAt(gPos[d], up));
            gfx::tri(gPos[a], ca, gPos[b], cb, gPos[c], cc);
            gfx::tri(gPos[b], cb, gPos[d], cd, gPos[c], cc);
        }
    }
}

// ---------- jugador y física ----------
struct Player {
    V3 pos;
    float yaw, pitch;
    float vy;
    bool  onGround;
    float battery;     // 0..100
    bool  flashOn;
};
static Player P;
static const float PLAYER_R = 0.3f;
static const float EYE_H    = 1.6f;
static const float GRAV     = -18.0f;
static V3 gEye, gLook;

static void resolveCollisions(V3& p) {
    for (int s = 0; s < gNSolid; s++) {
        const Box& b = gSolids[s];
        if (b.mx.y <= p.y + 0.3f || b.mn.y >= p.y + 1.7f) continue;  // no está a la altura del cuerpo

        float cx = clampf(p.x, b.mn.x, b.mx.x);
        float cz = clampf(p.z, b.mn.z, b.mx.z);
        float dx = p.x - cx, dz = p.z - cz;
        float d2 = dx*dx + dz*dz;
        if (d2 >= PLAYER_R * PLAYER_R) continue;

        if (d2 > 1e-8f) {
            float d = sqrtf(d2);
            float push = (PLAYER_R - d) / d;
            p.x += dx * push;
            p.z += dz * push;
        } else {
            // centro dentro del box: salir por el lado más cercano
            float l = p.x - b.mn.x, r = b.mx.x - p.x;
            float n = p.z - b.mn.z, f = b.mx.z - p.z;
            float m = fminf(fminf(l, r), fminf(n, f));
            if      (m == l) p.x = b.mn.x - PLAYER_R;
            else if (m == r) p.x = b.mx.x + PLAYER_R;
            else if (m == n) p.z = b.mn.z - PLAYER_R;
            else             p.z = b.mx.z + PLAYER_R;
        }
    }
}

static void update(const Pad& pad, float dt) {
    // mirar
    P.yaw   += pad.rx * 2.2f * dt;
    P.pitch  = clampf(P.pitch - pad.ry * 1.6f * dt, -1.2f, 1.2f);

    // caminar (ejes relativos al yaw)
    V3 fwd   = v3(sinf(P.yaw), 0, cosf(P.yaw));
    V3 right = v3(cosf(P.yaw), 0, -sinf(P.yaw));
    float speed = pad.run ? 3.4f : 1.9f;
    V3 move = fwd * (-pad.ly) + right * pad.lx;
    float ml = len(move);
    if (ml > 1.0f) move = move * (1.0f / ml);
    P.pos = P.pos + move * (speed * dt);

    // salto y gravedad
    if (pad.jump && P.onGround) { P.vy = 4.2f; P.onGround = false; }
    P.vy += GRAV * dt;
    P.pos.y += P.vy * dt;

    resolveCollisions(P.pos);

    // apoyo en el suelo (cabaña o terreno)
    float gy = floorY(P.pos.x, P.pos.z);
    if (P.pos.y <= gy) { P.pos.y = gy; P.vy = 0.0f; P.onGround = true; }

    // límites del mapa
    P.pos.x = clampf(P.pos.x, -36.0f, 36.0f);
    P.pos.z = clampf(P.pos.z, -36.0f, 36.0f);

    // linterna: se gasta y parpadea cuando la pila se acaba
    if (pad.toggleFlash && P.battery > 0.0f) P.flashOn = !P.flashOn;
    if (P.flashOn) {
        P.battery -= dt * (100.0f / 120.0f);     // ~2 minutos de pila
        if (P.battery <= 0.0f) { P.battery = 0.0f; P.flashOn = false; }
    }
    float low = 1.0f - smooth(0.0f, 25.0f, P.battery);
    gFlash.flicker = (frand() < 0.02f + 0.25f * low) ? 0.15f : 1.0f;

    // susto ocasional
    if (frand() < dt * 0.03f) audio::play(0);

    // cámara y haz de luz (sale de la altura de los ojos, un poco a la derecha)
    gEye  = P.pos + v3(0, EYE_H, 0);
    gLook = v3(cosf(P.pitch) * sinf(P.yaw), sinf(P.pitch), cosf(P.pitch) * cosf(P.yaw));
    gFlash.pos = gEye + right * 0.22f + v3(0, -0.18f, 0);
    gFlash.dir = gLook;
    gFlash.on  = P.flashOn ? 1.0f : 0.0f;
}

// ---------- programa ----------
int main() {
    gfx::init();
    buildCabin();
    buildTrees();
    buildGround();

    P.pos      = v3(0, 0, -8.0f);   // delante de la puerta
    P.yaw      = 0.0f;              // mirando hacia la cabaña (+z)
    P.pitch    = 0.0f;
    P.vy       = 0.0f;
    P.onGround = true;
    P.battery  = 100.0f;
    P.flashOn  = false;

    Pad pad = {0, 0, 0, 0, false, false, false};
    while (gfx::frameBegin()) {
        gfx::readPad(pad);
        update(pad, 1.0f / 60.0f);

        gfx::clear();
        gfx::setView(gEye, gEye + gLook);

        drawGround();
        for (int s = 0; s < gNSolid; s++) drawBox(gSolids[s]);
        drawBox(gFloor);
        drawRoof();

        gfx::frameEnd();
    }
    gfx::shutdown();
    return 0;
}

// =====================================================================
//  CAPA DE PLATAFORMA
//  Stubs: compilan y no dibujan nada. Reemplazá el cuerpo de cada función
//  con las llamadas de Tyra (o de ps2sdk directo) de tu versión.
// =====================================================================
namespace gfx {
    void init()     { /* TODO: inicializar Tyra / GS / pad */ }
    bool frameBegin() {
        /* TODO: devolver false cuando el usuario quiera salir */
        static int frames = 0;
        return ++frames < 600;   // stub: corre 10 segundos y sale
    }
    void frameEnd() { /* TODO: presentar el frame */ }
    void clear()    { /* TODO: limpiar color (negro) y Z-buffer */ }
    void setView(V3 eye, V3 at) {
        (void)eye; (void)at;
        /* TODO: configurar la cámara con eye y at (perspectiva ~60 grados) */
    }
    void tri(V3 a, Col ca, V3 b, Col cb, V3 c, Col cc) {
        (void)a; (void)ca; (void)b; (void)cb; (void)c; (void)cc;
        /* TODO: mandar un triángulo con color por vértice */
    }
    void readPad(Pad& p) {
        /* TODO: leer sticks y botones.
           Sugerido: L-stick = moverse, R-stick = mirar, X = jump,
           Círculo = linterna, R1 = correr. */
        p.lx = p.ly = p.rx = p.ry = 0.0f;
        p.jump = p.toggleFlash = p.run = false;
    }
    void shutdown() { /* TODO: liberar recursos */ }
}

namespace audio {
    void play(int id) { (void)id; /* TODO: sonido (crujido, susurro) */ }
}
