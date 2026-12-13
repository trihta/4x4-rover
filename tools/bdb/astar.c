// A* on a 2-layer grid with 8 directions, turn costs and vias.
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
typedef struct { float f; int s; } HN;
static HN *heap; static int hn, hcap;
static void push(float f, int s) {
  if (hn == hcap) { hcap = hcap ? hcap * 2 : 1 << 16; heap = realloc(heap, sizeof(HN) * hcap); }
  int i = hn++; while (i) { int p = (i - 1) / 2; if (heap[p].f <= f) break; heap[i] = heap[p]; i = p; }
  heap[i].f = f; heap[i].s = s;
}
static HN pop(void) {
  HN r = heap[0], x = heap[--hn]; int i = 0;
  for (;;) { int c = 2 * i + 1; if (c >= hn) break; if (c + 1 < hn && heap[c + 1].f < heap[c].f) c++; if (heap[c].f >= x.f) break; heap[i] = heap[c]; i = c; }
  if (hn) heap[i] = x; return r;
}
static const int DX[8] = {1,1,0,-1,-1,-1,0,1}, DY[8] = {0,1,1,1,0,-1,-1,-1};
// state = ((l*ny + j)*nx + i)*9 + d  (d = 0..7 direction, 8 = none)
int astar(int nx, int ny, const uint8_t *free_, const uint8_t *viaok, const uint8_t *goal,
          const int *starts, int nstart, float gx, float gy, const float *lcost, float viacost,
          const float *turn, int maxexp, int *outpath, int maxout, int bx0, int by0, int bx1, int by1) {
  long N = (long)2 * ny * nx * 9;
  float *g = malloc(sizeof(float) * N); int *came = malloc(sizeof(int) * N);
  for (long k = 0; k < N; k++) g[k] = 1e30f;
  hn = 0;
  #define H(i,j) ({ float ddx = fabsf((i) - gx), ddy = fabsf((j) - gy); (fmaxf(ddx, ddy) + 0.414f * fminf(ddx, ddy)) * 0.95f; })
  for (int k = 0; k < nstart; k++) {
    int i = starts[3*k], j = starts[3*k+1], l = starts[3*k+2];
    if (i < 0 || j < 0 || i >= nx || j >= ny) continue;
    int s = ((l * ny + j) * nx + i) * 9 + 8; g[s] = 0; came[s] = -1; push(H(i, j), s);
  }
  int found = -1, exp = 0;
  while (hn) {
    HN c = pop(); int s = c.s; int d = s % 9, cell = s / 9; int i = cell % nx, j = (cell / nx) % ny, l = cell / (nx * ny);
    float gs = g[s];
    if (c.f - H(i, j) > gs + 1e-3f) continue;
    if (goal[(l * ny + j) * nx + i]) { found = s; break; }
    if (++exp > maxexp) break;
    for (int nd = 0; nd < 8; nd++) {
      int ni = i + DX[nd], nj = j + DY[nd];
      if (ni < bx0 || nj < by0 || ni > bx1 || nj > by1) continue;
      int nc = (l * ny + nj) * nx + ni;
      if (!free_[nc] && !goal[nc]) continue;
      if (DX[nd] && DY[nd]) {   // no corner cutting past blocked cells
        if (!free_[(l * ny + j) * nx + ni] && !free_[(l * ny + nj) * nx + i]) continue;
      }
      float step = ((DX[nd] && DY[nd]) ? 1.41421f : 1.0f) * lcost[l];
      if (d < 8) { int t = abs(nd - d); if (t > 4) t = 8 - t; step += turn[t]; }
      int ns = nc * 9 + nd; float ng = gs + step;
      if (ng < g[ns]) { g[ns] = ng; came[ns] = s; push(ng + H(ni, nj), ns); }
    }
    if (viaok[j * nx + i]) {
      int nl = 1 - l; int nc = (nl * ny + j) * nx + i;
      if (free_[nc] || goal[nc]) {
        int ns = nc * 9 + 8; float ng = gs + viacost;
        if (ng < g[ns]) { g[ns] = ng; came[ns] = s; push(ng + H(i, j), ns); }
      }
    }
  }
  int n = 0;
  if (found >= 0) {
    for (int s = found; s >= 0 && n < maxout; s = came[s]) { int cell = s / 9; outpath[3*n] = cell % nx; outpath[3*n+1] = (cell / nx) % ny; outpath[3*n+2] = cell / (nx * ny); n++; }
  }
  free(g); free(came);
  return found >= 0 ? n : -1;
}
