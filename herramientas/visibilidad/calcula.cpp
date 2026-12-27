// pvs pista.bin cam.txt salida : que celdas y poligonos se ven desde cada celda por donde pasa la camara.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <vector>
#include <algorithm>
#include <thread>
#include <atomic>
using namespace std;
struct P { int32_t cel, li, md, tr; float v[4][3], n[3]; };
constexpr int W = 256, ALTO = 192, H = ALTO + 100, RAD = 25; constexpr float F = 128;
static int NMIN = 3, SALTO = 1, MINP = 3; static vector<P> ps; static vector<int> de[4096]; static uint8_t lejos[40000]; static vector<uint8_t> ve[4096];  // ve[V][T]=1
struct Ojo { float x, y, z; }; static vector<Ojo> ojos[4096];
static int celda(float x, float z) { int c = int(floorf((x + 1024) / 32)), r = int(floorf((1024 - z) / 32)); return c < 0 || c > 63 || r < 0 || r > 63 ? -1 : r * 64 + c; }
struct Buf { vector<float> z; vector<int> id; vector<int> cuenta; };
static void pinta(Buf& b, const float (*c)[3], int n0, int id, bool tr) {
    float a[8][3]; int n = 0; for (int i = 0; i < n0; ++i) { const float* p = c[i]; const float* q = c[(i + 1) % n0]; const bool pi = p[2] > .3f, qi = q[2] > .3f; if (pi) { memcpy(a[n++], p, 12); } if (pi != qi) { const float k = (.3f - p[2]) / (q[2] - p[2]); for (int j = 0; j < 3; ++j) a[n][j] = p[j] + (q[j] - p[j]) * k; ++n; } }
    if (n < 3) return; float s[8][3]; float mx = -1e9, mn = 1e9, my = -1e9, ny = 1e9; for (int i = 0; i < n; ++i) { const float w = 1 / a[i][2]; s[i][0] = W / 2 + a[i][0] * w * F; s[i][1] = ALTO - a[i][1] * w * F; s[i][2] = w; mx = max(mx, s[i][0]); mn = min(mn, s[i][0]); my = max(my, s[i][1]); ny = min(ny, s[i][1]); }
    if (mx < 0 || mn > W || my < 0 || ny > H) return;
    for (int t = 1; t + 1 < n; ++t) { const float *A = s[0], *B = s[t], *C = s[t + 1]; float ar = (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]); if (fabsf(ar) < 1e-4f) continue; if (ar < 0) { swap(B, C); ar = -ar; }
        const int y0 = max(0, int(ceilf(min(min(A[1], B[1]), C[1]) - .5f))), y1 = min(H - 1, int(floorf(max(max(A[1], B[1]), C[1]) - .5f))); const float ia = 1 / ar;
        const float dw = ((B[2] - A[2]) * (C[1] - A[1]) - (C[2] - A[2]) * (B[1] - A[1])) * ia, dh = ((C[2] - A[2]) * (B[0] - A[0]) - (B[2] - A[2]) * (C[0] - A[0])) * ia;
        for (int y = y0; y <= y1; ++y) { const float py = y + .5f; float xl = -1e9f, xr = 1e9f; const float* q[4] = {A, B, C, A};
            for (int e = 0; e < 3; ++e) { const float ex = q[e + 1][0] - q[e][0], ey = q[e + 1][1] - q[e][1]; const float d = ex * (py - q[e][1]); /* dentro: ex*(py-ay)-ey*(px-ax)>=0 */ if (ey > 0) xr = min(xr, q[e][0] + d / ey); else if (ey < 0) xl = max(xl, q[e][0] + d / ey); else if (d < 0) xr = -1e9f; }
            const int x0 = max(0, int(ceilf(xl - .5f))), x1 = min(W - 1, int(ceilf(xr - .5f)) - 1); float w = A[2] + (x0 + .5f - A[0]) * dw + (py - A[1]) * dh; float* zp = &b.z[y * W]; int* ip = &b.id[y * W];
            if (tr) { for (int x = x0; x <= x1; ++x, w += dw) if (w > zp[x]) ++b.cuenta[id]; } else for (int x = x0; x <= x1; ++x, w += dw) if (w > zp[x]) { zp[x] = w; ip[x] = id; } }
    }
}
int main(int n, char** a) { if (getenv("NMIN")) NMIN = atoi(getenv("NMIN")); if (getenv("MINP")) MINP = atoi(getenv("MINP")); if (getenv("SALTO")) SALTO = atoi(getenv("SALTO"));
    FILE* f = fopen(a[1], "rb"); P p; while (fread(&p, sizeof p, 1, f) == 1) { de[p.cel].push_back(ps.size()); ps.push_back(p); } fclose(f);
    vector<Ojo> cam; f = fopen(a[2], "r"); char l[300]; const int pista = atoi(a[4]); while (fgets(l, 300, f)) { unsigned s, fi, k; float x, y, z; if (sscanf(l, "%x %u %u %f %f %f", &s, &fi, &k, &x, &y, &z) == 6 && int(k) == pista && (s == 0x11 || s == 0x13)) cam.push_back({x, y, z}); } fclose(f);
    const float LADO = n > 5 ? atof(a[5]) : 30; int no = 0; const float PASO = 2;
    for (auto& q : ps) { const float ln = sqrtf(q.n[0] * q.n[0] + q.n[1] * q.n[1] + q.n[2] * q.n[2]); if (fabsf(q.n[1]) < .8f * ln) continue; float x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9; for (auto& v : q.v) { x0 = min(x0, v[0]); x1 = max(x1, v[0]); z0 = min(z0, v[2]); z1 = max(z1, v[2]); }
        for (float gx = ceilf(x0 / PASO) * PASO; gx <= x1; gx += PASO) for (float gz = ceilf(z0 / PASO) * PASO; gz <= z1; gz += PASO) {
            bool in = false; float y = 0; for (int t = 0; t < 2 && !in; ++t) { const float *A = q.v[0], *B = q.v[1 + t], *C = q.v[2 + t]; const float d = (B[0] - A[0]) * (C[2] - A[2]) - (C[0] - A[0]) * (B[2] - A[2]); if (fabsf(d) < 1e-5f) continue; const float u = ((gx - A[0]) * (C[2] - A[2]) - (C[0] - A[0]) * (gz - A[2])) / d, v = ((B[0] - A[0]) * (gz - A[2]) - (gx - A[0]) * (B[2] - A[2])) / d; if (u >= -.001f && v >= -.001f && u + v <= 1.001f) { in = true; y = A[1] + u * (B[1] - A[1]) + v * (C[1] - A[1]); } }
            if (!in) continue; bool cerca = false; for (auto& c : cam) if (fabsf(c.y - 1.5f - y) < 5 && (c.x - gx) * (c.x - gx) + (c.z - gz) * (c.z - gz) < LADO * LADO) { cerca = true; break; } if (!cerca) continue;
            const int V = celda(gx, gz); if (V < 0) continue; for (float h : {.9f, 1.8f, 3.2f}) { bool rep = false; for (auto& o : ojos[V]) if (o.x == gx && o.z == gz && fabsf(o.y - y - h) < .5f) rep = true; if (!rep) { ojos[V].push_back({gx, y + h, gz}); ++no; } } } }
    { static int8_t ya[4096]; for (size_t i = 0; i < cam.size(); i += 2) { const int V = celda(cam[i].x, cam[i].z); if (V >= 0) { ojos[V].push_back(cam[i]); ++no; } } }
    { vector<Ojo> mas[4096]; for (int V = 0; V < 4096; ++V) for (auto& o : ojos[V]) for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) if (dx || dz) { const int U = celda(o.x + dx * 4.f, o.z + dz * 4.f); if (U >= 0 && U != V && !ojos[U].empty()) { bool ya = false; for (auto& q : mas[U]) ya |= q.x == o.x && q.y == o.y && q.z == o.z; if (!ya) mas[U].push_back(o); } } for (int V = 0; V < 4096; ++V) ojos[V].insert(ojos[V].end(), mas[V].begin(), mas[V].end()); }
    vector<int> vs; for (int V = 0; V < 4096; ++V) if (!ojos[V].empty()) { static int cu; if (cu++ % SALTO) { continue; } vs.push_back(V); ve[V].assign(4096, 0); }
    printf("%zu poligonos, %zu celdas de camara, %d ojos\n", ps.size(), vs.size(), no); fflush(stdout);
    vector<vector<uint8_t>> vp(vs.size(), vector<uint8_t>(ps.size(), 0)); atomic<int> sig{0}; vector<vector<uint8_t>> lj(2, vector<uint8_t>(ps.size(), 0));
    auto hilo = [&](int h) { Buf b; b.z.resize(W * H); b.id.resize(W * H); b.cuenta.assign(ps.size(), 0); vector<int> tl, op;
        for (int i; (i = sig++) < int(vs.size());) { const int V = vs[i], vc = V & 63, vr = V >> 6;
            for (int fase = 0; fase < 2; ++fase) { int no_ = 0; for (auto& o : ojos[V]) { if (fase && (no_++ & 1)) continue; for (int cara = 0; cara < 4; ++cara) {
                fill(b.z.begin(), b.z.end(), 0.f); fill(b.id.begin(), b.id.end(), -1); tl.clear(); const float cs[4] = {1, 0, -1, 0}, sn[4] = {0, 1, 0, -1};
                auto cam_ = [&](const float* v, float* c) { const float x = v[0] - o.x, y = v[1] - o.y, z = v[2] - o.z; c[0] = x * cs[cara] - z * sn[cara]; c[1] = y; c[2] = x * sn[cara] + z * cs[cara]; };
                for (int r = max(0, vr - RAD - 1); r <= min(63, vr + RAD + 1); ++r) for (int c = max(0, vc - RAD - 1); c <= min(63, vc + RAD + 1); ++c) for (int k : de[r * 64 + c]) { const P& q = ps[k]; const float* v0 = q.v[0]; if (!(q.md & 8) && (v0[0] - o.x) * q.n[0] + (v0[1] - o.y) * q.n[1] + (v0[2] - o.z) * q.n[2] <= 0) continue;
                    float e[4][3]; bool d = false, l = true, rr = true; for (int j = 0; j < 4; ++j) { cam_(q.v[j], e[j]); d |= e[j][2] > .3f; l &= e[j][0] < -e[j][2]; rr &= e[j][0] > e[j][2]; } if (!d || l || rr) continue; if (q.tr) tl.push_back(k); else pinta(b, e, 4, k, false); }
                if (fase) {  // segunda vuelta: descartados que, al faltar, dejan ver el cielo
                    const auto fuera = [&](int k) { if (k < 0) return false; const int T = ps[k].cel, d = max(abs((T & 63) - vc), abs((T >> 6) - vr)); return d >= 2 && d <= RAD && vp[i][k] < MINP; };
                    static thread_local vector<int> todo, pila, grupo; bool hay = false; for (int k : b.id) if (fuera(k)) { hay = true; break; } if (!hay) continue; todo = b.id;
                    {
                fill(b.z.begin(), b.z.end(), 0.f); fill(b.id.begin(), b.id.end(), -1); tl.clear(); const float cs[4] = {1, 0, -1, 0}, sn[4] = {0, 1, 0, -1};
                auto cam_ = [&](const float* v, float* c) { const float x = v[0] - o.x, y = v[1] - o.y, z = v[2] - o.z; c[0] = x * cs[cara] - z * sn[cara]; c[1] = y; c[2] = x * sn[cara] + z * cs[cara]; };
                for (int r = max(0, vr - RAD - 1); r <= min(63, vr + RAD + 1); ++r) for (int c = max(0, vc - RAD - 1); c <= min(63, vc + RAD + 1); ++c) for (int k : de[r * 64 + c]) { if (fuera(k)) continue; const P& q = ps[k]; const float* v0 = q.v[0]; if (!(q.md & 8) && (v0[0] - o.x) * q.n[0] + (v0[1] - o.y) * q.n[1] + (v0[2] - o.z) * q.n[2] <= 0) continue;
                    float e[4][3]; bool d = false, l = true, rr = true; for (int j = 0; j < 4; ++j) { cam_(q.v[j], e[j]); d |= e[j][2] > .3f; l &= e[j][0] < -e[j][2]; rr &= e[j][0] > e[j][2]; } if (!d || l || rr) continue; if (q.tr) tl.push_back(k); else pinta(b, e, 4, k, false); }

                    }
                    const auto hueco = [&](int z) { return b.id[z] == -1 && todo[z] >= 0; };
                    for (int z = 0; z < W * H; ++z) { if (!hueco(z)) continue; pila.assign(1, z); grupo.assign(1, todo[z]); b.id[z] = -2; int n = 0, techo = 0, cielo = 0;
                        while (!pila.empty()) { const int q = pila.back(); pila.pop_back(); ++n; const int x = q % W, y = q / W; if (y) { if (b.id[q - W] >= 0) ++techo; else if (todo[q - W] < 0) ++cielo; } for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { const int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; const int r = Y * W + X; if (hueco(r)) { grupo.push_back(todo[r]); b.id[r] = -2; pila.push_back(r); } } }
                        if (n >= NMIN && techo > 2 * cielo) for (int k : grupo) if (fuera(k)) vp[i][k] = MINP; }
                    continue; }
                for (int k : tl) { float e[4][3]; for (int j = 0; j < 4; ++j) cam_(ps[k].v[j], e[j]); pinta(b, e, 4, k, true); }
                for (int k : b.id) if (k >= 0) ++b.cuenta[k];
                auto marca = [&](int k) { if (b.cuenta[k] >= 2) { const int T = ps[k].cel, d = max(abs((T & 63) - vc), abs((T >> 6) - vr)); lj[h][k] = max<uint8_t>(lj[h][k], d + 1); ve[V][T] = 1; if (d >= 2 && d <= RAD) { vp[i][k] = max<uint8_t>(vp[i][k], min(255, b.cuenta[k])); } } b.cuenta[k] = 0; };
                for (int k : b.id) if (k >= 0 && b.cuenta[k]) marca(k); for (int k : tl) if (b.cuenta[k]) marca(k); } } }
            if (i % 40 == 0) { fprintf(stderr, "%d/%zu\n", i, vs.size()); } } };
    thread t1(hilo, 0), t2(hilo, 1); t1.join(); t2.join();
    // Fichero (big-endian): 4096 posiciones (0 = sin datos); en cada una: altura minima y maxima del ojo (1/8), numero de
    // celdas, y por celda: numero de celda | octetos de mascara << 12, mascara (un bit por poligono, primera lista y segunda).
    { vector<uint8_t> o(4096 * 4, 0); auto w2 = [&](int v) { o.push_back(v >> 8 & 255); o.push_back(v & 255); }; size_t mayor = 0; const int minimo = MINP;
      for (size_t i = 0; i < vs.size(); ++i) { while (o.size() & 7) o.push_back(0); const uint32_t at = o.size(); for (int j = 0; j < 4; ++j) o[vs[i] * 4 + j] = at >> (24 - 8 * j); float lo = 1e9, hi = -1e9; for (auto& e : ojos[vs[i]]) { lo = min(lo, e.y); hi = max(hi, e.y); }
          w2(int(floorf(lo * 8)) - 8); w2(int(ceilf(hi * 8)) + 12); const size_t pn = o.size(); w2(0); int nc = 0;
          for (int T = 0; T < 4096; ++T) { const int d = max(abs((T & 63) - (vs[i] & 63)), abs((T >> 6) - (vs[i] >> 6))); if (d < 2 || d > RAD) continue; bool al = false; for (int k : de[T]) al |= vp[i][k] >= minimo; if (!al) continue; const int nb = (de[T].size() + 7) / 8; if (nb > 15 * 4) { printf("celda %d enorme: %zu\n", T, de[T].size()); }
              const int g = min(15, (nb + 3) / 4); w2(T | g << 12); vector<uint8_t> m(g * 4, 0); for (size_t j = 0; j < de[T].size(); ++j) if (vp[i][de[T][j]] >= minimo) m[j >> 3] |= 128 >> (j & 7); o.insert(o.end(), m.begin(), m.end()); ++nc; }
          o[pn] = nc >> 8; o[pn + 1] = nc; mayor = max(mayor, o.size() - at); }
      while (o.size() & 15) o.push_back(0); f = fopen(a[3], "wb"); fwrite(o.data(), 1, o.size(), f); fclose(f); printf("fichero %zu, registro mayor %zu\n", o.size(), mayor); }
    for (int R : {9, 13}) for (int u : {2, 4, 8, 16, 32}) { double t = 0; for (size_t i = 0; i < vs.size(); ++i) for (size_t k = 0; k < ps.size(); ++k) if (vp[i][k] >= u) { const int T = ps[k].cel, d = max(abs((T & 63) - (vs[i] & 63)), abs((T >> 6) - (vs[i] >> 6))); t += d <= R; } printf("ideal radio %d, minimo %d puntos: %.0f\n", R, u, t / vs.size()); }
    // Resumen: cuanto se ahorra siguiendo la camara
    int hist[16] = {}; for (auto x : lj[0]) ++hist[min<int>(x, 15)]; printf("visto a lo sumo a n-1 celdas:"); for (int x : hist) printf(" %d", x); printf("\n");
    for (int R : {9, 13}) { double t0 = 0, tv = 0, tp = 0, c0 = 0, cv = 0; int m = 0; for (int V : vs) { ++m; for (int r = max(0, (V >> 6) - R); r <= min(63, (V >> 6) + R); ++r) for (int c = max(0, (V & 63) - R); c <= min(63, (V & 63) + R); ++c) { const int T = r * 64 + c, d = max(abs(c - (V & 63)), abs(r - (V >> 6))); if (d < 2 || de[T].empty()) continue; t0 += de[T].size(); ++c0; if (ve[V][T]) { ++cv; tv += de[T].size(); for (int k : de[T]) tp += lj[0][k] > (d >= 6 ? 6 : 2); } } } printf("radio %d: celdas %.0f -> %.0f  poligonos %.0f -> %.0f -> %.0f (por clases)\n", R, c0 / m, cv / m, t0 / m, tv / m, tp / m); }
}
