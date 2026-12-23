/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* MODAL: an example of an instrument made outside the engine, in C++, with more values than a page of locks' first
 * word holds and a place on a kit's pad (devices/README.md, draft 1).
 *
 * A struck body: six modes, each a sine at a ratio of the note with its own level, decay and side, over a bend at
 * the strike, a burst of filtered noise and a click; then a soft drive. Forty values, from 0 to 39: a step can lock
 * any of them, and a note keeps what its step locked (lockw, every word of it) for as long as it sounds. It says it
 * may be a kit pad's sound (FD_DEV_PAD): there a note is the pad struck, 60 moved by the pad's PITCH.
 *
 * What C++ it uses is what a header-only DSP core would: classes with methods, constexpr, references, templates.
 * Nothing of the C++ library: no new, no exceptions, no RTTI, no static with a constructor. devices/build.sh links
 * it with the C driver, so a call into the C++ runtime would not build. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "device.h"

namespace {

constexpr float PI = 3.14159265358979f;
constexpr int NV = 8;           // notes at once
constexpr int NM = 6;           // modes

// its values. A mode's four are side by side: the mode's first, plus M_*
enum { M_RATIO, M_LEVEL, M_DECAY, M_PAN, M_N };
enum {
    V_MODE0 = 0,                                // 0..23: six modes of four
    V_TUNE = NM * M_N, V_BEND, V_BENDT, V_NOISE, V_NDECAY, V_NTONE, V_CLICK, V_DRIVE,      // 24..31
    V_VEL, V_RELEASE, V_LEVEL, V_SPREAD, V_STRIKE, V_KEY, V_BASE, V_SHAPE,                  // 32..39: past the first word of locks
    V_N
};
static_assert(V_N == 40, "forty values");

// a value as 0..1 laid over what it means, the same way the engine shows it (device.h, FD_C_*)
inline float lin(float v, float lo, float hi) { return lo + (hi - lo) * v; }
inline float expo(float v, float lo, float hi) { return lo * powf(hi / lo, v); }
inline float fall(float ms, float rate) { return expf(-6.9f / (ms * 0.001f * rate)); }      // to -60 dB in ms

// a note's own view of the values: what its step locked, else the instrument's
class Values {
public:
    void take(const fd_noteon &q)
    {
        memset(bits_, 0, sizeof bits_);
        for (int w = 0; w < FD_NINSTV / 32; w++) {
            const uint32_t b = q.lockw ? q.lockw[w] : w == 0 ? q.lockmask : 0;
            for (int i = 0; i < 32 && b; i++)
                if (((b >> i) & 1u) && w * 32 + i < V_N)
                    bits_[w] |= 1u << i, lv_[w * 32 + i] = q.lockv[w * 32 + i];
        }
    }
    void lock(const uint32_t *bits, const float *lv)    // a step's locks with no note: the note takes them from now
    {
        for (int i = 0; i < V_N; i++)
            if ((bits[i >> 5] >> (i & 31)) & 1u)
                bits_[i >> 5] |= 1u << (i & 31), lv_[i] = lv[i];
    }
    float operator()(const fd_inctx &x, int i) const { return (bits_[i >> 5] >> (i & 31)) & 1u ? lv_[i] : x.v[i]; }

private:
    uint32_t bits_[(V_N + 31) / 32];
    float lv_[V_N];
};

struct Mode {
    float ph, env;
};

class Voice {
public:
    bool on() const { return on_; }
    uint32_t age() const { return age_; }
    int pitch() const { return pitch_; }
    bool held() const { return held_; }

    void strike(const fd_inctx &x, const fd_noteon &q, uint32_t age)
    {
        memset(this, 0, sizeof *this);                  // (a plain struct of numbers: all zeros is a fresh one)
        on_ = held_ = true, age_ = age, pitch_ = q.pitch;
        val_.take(q);
        const float vs = val_(x, V_VEL), v = (float)q.vel / 127.0f;
        vel_ = 1 - vs + vs * v;                         // VEL: how much the strike's strength counts
        bright_ = v;
        for (int m = 0; m < NM; m++)
            mode_[m].env = 1;
        bend_ = 1, noise_ = 1, click_ = 1;
    }
    void release() { held_ = false; }
    void lock(const uint32_t *bits, const float *lv) { val_.lock(bits, lv); }

    // n frames added to l and r
    void render(const fd_inctx &x, float *l, float *r, int n)
    {
        const Values &V = val_;
        const float rate = x.rate;
        const bool key = V(x, V_KEY) > 0.5f;
        const float base = expo(V(x, V_BASE), 20, 2000), tune = V(x, V_TUNE);
        const float hz = base * powf(2.0f, ((key ? (float)(pitch_ - 60) : 0.0f) + tune) / 12.0f);
        const float bendst = lin(V(x, V_BEND), -24, 24), bendf = fall(expo(V(x, V_BENDT), 5, 500), rate);
        const float rel = held_ ? 1.0f : fall(expo(V(x, V_RELEASE), 10, 4000), rate);
        const float strike = V(x, V_STRIKE), spread = V(x, V_SPREAD);
        const int shape = (int)(V(x, V_SHAPE) + 0.5f);
        float inc[NM], gl[NM], gr[NM], fl[NM];
        for (int m = 0; m < NM; m++) {
            const int b = V_MODE0 + m * M_N;
            const float lvl = V(x, b + M_LEVEL) * (m == 0 ? 1.0f : 1 - strike + strike * bright_);   // STRIKE: a soft hit leaves the upper modes quieter
            const float pan = 0.5f + (V(x, b + M_PAN) - 0.5f) * spread;
            inc[m] = hz * expo(V(x, b + M_RATIO), 0.25f, 16) / rate;
            gl[m] = lvl * cosf(pan * PI * 0.5f), gr[m] = lvl * sinf(pan * PI * 0.5f);
            fl[m] = fall(expo(V(x, b + M_DECAY), 10, 4000), rate) * rel;
        }
        const float nlv = V(x, V_NOISE) * V(x, V_NOISE), nf = fall(expo(V(x, V_NDECAY), 5, 2000), rate) * rel;
        const float ncoef = 1 - expf(-2 * PI * expo(V(x, V_NTONE), 200, 16000) / rate);
        const float clk = V(x, V_CLICK), drive = 1 + 8 * V(x, V_DRIVE);
        const float out = V(x, V_LEVEL) * V(x, V_LEVEL) * vel_ * 0.35f;
        for (int i = 0; i < n; i++) {
            const float bend = powf(2.0f, bendst * bend_ / 12.0f);
            float sl = 0, sr = 0;
            for (int m = 0; m < NM; m++) {
                Mode &z = mode_[m];
                const float s = wave(shape, z.ph) * z.env;
                sl += s * gl[m], sr += s * gr[m];
                if ((z.ph += inc[m] * bend) >= 1)
                    z.ph -= 1;
                z.env *= fl[m];
            }
            seed_ = seed_ * 1664525u + 1013904223u;
            const float w = (float)(int32_t)seed_ / 2147483648.0f;
            nz_ += (w - nz_) * ncoef;
            const float c = click_ > 0.001f ? clk * click_ : 0;
            sl += nz_ * noise_ * nlv + c, sr += nz_ * noise_ * nlv + c;
            noise_ *= nf, click_ *= 0.6f, bend_ *= bendf;
            l[i] += soft(sl * drive) / drive * out * (drive > 1 ? 1.5f : 1.0f);
            r[i] += soft(sr * drive) / drive * out * (drive > 1 ? 1.5f : 1.0f);
        }
        float loud = noise_ * nlv;
        for (int m = 0; m < NM; m++)
            loud = loud > mode_[m].env ? loud : mode_[m].env;
        if (loud < 0.0002f)
            on_ = false;
    }

private:
    static float wave(int shape, float ph)
    {
        if (shape == 1)
            return 4 * (ph < 0.5f ? ph : 1 - ph) - 1;   // TRI
        if (shape == 2)
            return ph < 0.5f ? 0.6f : -0.6f;            // SQUARE (quieter: it is loud for its level)
        return sinf(2 * PI * ph);
    }
    static float soft(float s) { return s / (1 + fabsf(s)); }

    bool on_, held_;
    uint32_t age_, seed_;
    int pitch_;
    float vel_, bright_, bend_, noise_, click_, nz_;
    Mode mode_[NM];
    Values val_;
};

struct Modal {
    Voice v[NV];
    uint32_t age;
};

template <class F> void each(Modal &z, F f)
{
    for (Voice &v : z.v)
        f(v);
}

void modal_on(void *state, const fd_inctx *x, const fd_noteon *q)
{
    Modal &z = *static_cast<Modal *>(state);
    Voice *v = &z.v[0];
    for (Voice &k : z.v) {                              // one that is silent, else the oldest
        if (!k.on()) {
            v = &k;
            break;
        }
        if (k.age() < v->age())
            v = &k;
    }
    v->strike(*x, *q, ++z.age);
}
void modal_off(void *state, const fd_inctx *, int pitch)
{
    each(*static_cast<Modal *>(state), [pitch](Voice &v) { if (v.on() && v.held() && v.pitch() == pitch) v.release(); });
}
void modal_all_off(void *state)
{
    each(*static_cast<Modal *>(state), [](Voice &v) { v.release(); });
}
int modal_render(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    int live = 0;
    each(*static_cast<Modal *>(state), [&](Voice &v) { if (v.on()) v.render(*x, l, r, n), live++; });
    return live;
}
void modal_lockw(void *state, const uint32_t *bits, const float *lv)
{
    each(*static_cast<Modal *>(state), [&](Voice &v) { if (v.on()) v.lock(bits, lv); });
}

constexpr fd_inclass CALLS = { 0, sizeof(Modal), modal_on, modal_off, modal_all_off, modal_render, nullptr, nullptr, modal_lockw };

const char *const SHAPES[] = { "SINE", "TRI", "SQUARE" };
const char *const KEYS[] = { "FIXED", "KEYS" };

#define MODE(m, ratio, level, decay, pan)                                                                                 \
    { (m - 1) * M_N + M_RATIO, "Mode " #m " Ratio", "RATIO " #m, FD_V_CONT, 0.25f, 16, ratio, FD_C_EXP, FD_U_NONE, nullptr },  \
    { (m - 1) * M_N + M_LEVEL, "Mode " #m " Level", "LEVEL " #m, FD_V_CONT, 0, 100, level, FD_C_LIN, FD_U_PCT, nullptr },      \
    { (m - 1) * M_N + M_DECAY, "Mode " #m " Decay", "DECAY " #m, FD_V_CONT, 10, 4000, decay, FD_C_EXP, FD_U_MS, nullptr },     \
    { (m - 1) * M_N + M_PAN, "Mode " #m " Pan", "PAN " #m, FD_V_CONT, -100, 100, pan, FD_C_BI, FD_U_PCT, nullptr }

// (a ratio's 0..1: 0.25 at 0, 16 at 1; 1.0 is at a third of the way, log(4) / log(64))
constexpr fd_valdesc VALUES[V_N] = {
    MODE(1, 0.3333f, 0.9f, 0.62f, 0.5f),
    MODE(2, 0.4999f, 0.6f, 0.55f, 0.35f),
    MODE(3, 0.5631f, 0.45f, 0.48f, 0.65f),
    MODE(4, 0.6295f, 0.3f, 0.42f, 0.25f),
    MODE(5, 0.6883f, 0.2f, 0.35f, 0.75f),
    MODE(6, 0.7590f, 0.12f, 0.3f, 0.5f),
    { V_TUNE, "Tune", "TUNE", FD_V_INT, -24, 24, 0, 0, FD_U_SEMI, nullptr },
    { V_BEND, "Bend", "BEND", FD_V_CONT, -24, 24, 0.6f, FD_C_BI, FD_U_SEMI, nullptr },
    { V_BENDT, "Bend Time", "BEND TIME", FD_V_CONT, 5, 500, 0.3f, FD_C_EXP, FD_U_MS, nullptr },
    { V_NOISE, "Noise", "NOISE", FD_V_CONT, 0, 100, 0.35f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_NDECAY, "Noise Decay", "N DECAY", FD_V_CONT, 5, 2000, 0.3f, FD_C_EXP, FD_U_MS, nullptr },
    { V_NTONE, "Noise Tone", "N TONE", FD_V_CONT, 200, 16000, 0.6f, FD_C_EXP, FD_U_HZ, nullptr },
    { V_CLICK, "Click", "CLICK", FD_V_CONT, 0, 100, 0.3f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_DRIVE, "Drive", "DRIVE", FD_V_CONT, 0, 100, 0.1f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_VEL, "Velocity", "VELOCITY", FD_V_CONT, 0, 100, 0.7f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_RELEASE, "Release", "RELEASE", FD_V_CONT, 10, 4000, 0.7f, FD_C_EXP, FD_U_MS, nullptr },
    { V_LEVEL, "Level", "LEVEL", FD_V_CONT, 0, 100, 0.8f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_SPREAD, "Spread", "SPREAD", FD_V_CONT, 0, 100, 0.5f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_STRIKE, "Strike", "STRIKE", FD_V_CONT, 0, 100, 0.5f, FD_C_LIN, FD_U_PCT, nullptr },
    { V_KEY, "Key Follow", "KEY", FD_V_CHOICE, 0, 1, 1, 0, 0, KEYS },
    { V_BASE, "Base", "BASE", FD_V_CONT, 20, 2000, 0.6505f, FD_C_EXP, FD_U_HZ, nullptr },     // (0.6505: 400 Hz)
    { V_SHAPE, "Shape", "SHAPE", FD_V_CHOICE, 0, 2, 0, 0, 0, SHAPES },
};

// version 1; it may be a kit pad's sound
constexpr fd_devdesc DEVICE = { FD_DEVICE_API, "feverdream.modal", "MODAL", "Modal, a struck body", 2, V_N, VALUES, nullptr, &CALLS, 1, FD_DEV_PAD, nullptr };

}   // namespace

extern "C" const fd_devdesc *fd_device(int i) { return i == 0 ? &DEVICE : nullptr; }
