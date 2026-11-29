#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "font5.h"

void g_clear(gfx *s) { memset(s->p, 0, sizeof s->p); }

void g_set(gfx *s, int x, int y, int v)
{
    if (x >= 0 && x < GW && y >= 0 && y < GH)
        s->p[y][x] = (uint8_t)(v != 0);
}

int g_get(const gfx *s, int x, int y) { return x >= 0 && x < GW && y >= 0 && y < GH ? s->p[y][x] : 0; }

void g_hl(gfx *s, int x, int y, int w, int v)
{
    int i;
    for (i = 0; i < w; i++)
        g_set(s, x + i, y, v);
}

void g_vl(gfx *s, int x, int y, int h, int v)
{
    int i;
    for (i = 0; i < h; i++)
        g_set(s, x, y + i, v);
}

void g_rect(gfx *s, int x, int y, int w, int h, int v)
{
    g_hl(s, x, y, w, v);
    g_hl(s, x, y + h - 1, w, v);
    g_vl(s, x, y, h, v);
    g_vl(s, x + w - 1, y, h, v);
}

void g_fill(gfx *s, int x, int y, int w, int h, int v)
{
    int j;
    for (j = 0; j < h; j++)
        g_hl(s, x, y + j, w, v);
}

void g_inv(gfx *s, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g_set(s, x + i, y + j, !g_get(s, x + i, y + j));
}

void g_dith(gfx *s, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if (((x + i + y + j) & 1) == 0)
                g_set(s, x + i, y + j, 1);
}

void g_dots(gfx *s, int x, int y, int w, int step)
{
    int i;
    for (i = 0; i < w; i += step)
        g_set(s, x + i, y, 1);
}

void g_line(gfx *s, int x0, int y0, int x1, int y1, int v)
{
    const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, guard = 400;
    while (guard--) {
        int e2;
        g_set(s, x0, y0, v);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void g_circ(gfx *s, int cx, int cy, int r, int v)
{
    int x = r, y = 0, e = 1 - r;
    while (x >= y) {
        g_set(s, cx + x, cy + y, v); g_set(s, cx - x, cy + y, v);
        g_set(s, cx + x, cy - y, v); g_set(s, cx - x, cy - y, v);
        g_set(s, cx + y, cy + x, v); g_set(s, cx - y, cy + x, v);
        g_set(s, cx + y, cy - x, v); g_set(s, cx - y, cy - x, v);
        y++;
        if (e < 0)
            e += 2 * y + 1;
        else {
            x--;
            e += 2 * (y - x) + 1;
        }
    }
}

void g_disc(gfx *s, int cx, int cy, int r, int v)
{
    int i, j;
    for (j = -r; j <= r; j++)
        for (i = -r; i <= r; i++)
            if (i * i + j * j <= r * r + r / 2)
                g_set(s, cx + i, cy + j, v);
}

int g_text(gfx *s, int x, int y, const char *t, int v, int k)
{
    for (; t && *t; t++) {
        int ch = (unsigned char)*t, c, r;
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        if (ch < 32 || ch > 126)
            ch = 32;
        for (c = 0; c < 5; c++)
            for (r = 0; r < 8; r++)
                if (FD_FONT5[ch - 32][c] & (1 << r))
                    g_fill(s, x + c * k, y + r * k, k, k, v);
        x += 6 * k;
    }
    return x;
}

int g_textw(const char *t, int k)
{
    const int n = (int)strlen(t);
    return n ? (n * 6 - 1) * k : 0;
}

void g_textc(gfx *s, int xc, int y, const char *t, int v, int k) { g_text(s, xc - g_textw(t, k) / 2, y, t, v, k); }

void g_fit(gfx *s, int x, int y, int w, const char *t, int v, int k)
{
    while (k > 1 && g_textw(t, k) > w)
        k--;
    g_text(s, x, y, t, v, k);
}

void g_pack(const gfx *s, uint8_t out[1024])
{
    int page, x, bit;
    for (page = 0; page < 8; page++)
        for (x = 0; x < GW; x++) {
            uint8_t v = 0;
            for (bit = 0; bit < 8; bit++)
                if (s->p[page * 8 + bit][x])
                    v |= (uint8_t)(1u << bit);
            out[page * GW + x] = v;
        }
}
