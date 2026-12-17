// VoiceFX.h — DSP-ядро "Voice Enhancer" (без зависимостей от JUCE).
// Цепочка: HPF -> шумодав (STFT) -> дебрезер -> де-эссер -> автолевелер -> компрессор -> лимитер -> gain
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vfx {
constexpr float kPi = 3.14159265358979f;
inline float dbToLin(float d) { return std::pow(10.f, d / 20.f); }
inline float linToDb(float l) { return 20.f * std::log10(std::max(l, 1e-9f)); }
inline float coef(float seconds, double sr) { return 1.f - std::exp(-1.f / (std::max(seconds, 1e-5f) * (float)sr)); }

struct Params {
    float hpf = 80;                                                   // Гц, <=20 выкл
    bool nrOn = true;  float nrAmount = 12, nrSens = 1.2f;            // дБ, множитель шума
    bool dbOn = true;  float dbEnergy = -45, dbSens = 50, dbRed = -18, dbLookMs = 150, dbFadeIn = 15, dbFadeOut = 40;
    bool dsOn = true;  float dsFreq = 6500, dsThr = -30, dsRange = 8;
    bool lvOn = true;  float lvTarget = -22, lvRange = 9;
    bool cpOn = true;  float cpThr = -20, cpRatio = 3, cpAtt = 8, cpRel = 150, cpMakeup = 3;
    float limCeil = -1, outGain = 0;
};

struct FFT {
    int n = 0; std::vector<int> rev; std::vector<float> cs, sn;
    void init(int N) {
        n = N; rev.assign(N, 0); int lg = 0; while ((1 << lg) < N) lg++;
        for (int i = 0; i < N; i++) { int r = 0; for (int b = 0; b < lg; b++) if (i & (1 << b)) r |= 1 << (lg - 1 - b); rev[i] = r; }
        cs.resize(N / 2); sn.resize(N / 2);
        for (int i = 0; i < N / 2; i++) { cs[i] = std::cos(2 * kPi * i / N); sn[i] = -std::sin(2 * kPi * i / N); }
    }
    void run(float* re, float* im, bool inv) {
        for (int i = 0; i < n; i++) { int j = rev[i]; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
        for (int len = 2; len <= n; len <<= 1) {
            int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; k++) {
                    float wr = cs[k * step], wi = inv ? -sn[k * step] : sn[k * step];
                    int u = i + k, v = u + half;
                    float tr = re[v] * wr - im[v] * wi, ti = re[v] * wi + im[v] * wr;
                    re[v] = re[u] - tr; im[v] = im[u] - ti; re[u] += tr; im[u] += ti;
                }
        }
        if (inv) { float s = 1.f / n; for (int i = 0; i < n; i++) { re[i] *= s; im[i] *= s; } }
    }
};

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void hp(double fs, float f, float q = 0.7071f) {
        float w = 2 * kPi * f / (float)fs, c = std::cos(w), s = std::sin(w), al = s / (2 * q), a0 = 1 + al;
        b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    float process(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

// ---------- Шумодав: STFT + отслеживание минимума + винеровское усиление ----------
class NoiseReducer {
public:
    static constexpr int N = 1024, H = 256, B = N / 2 + 1, Q = 4096;
    NoiseReducer() { fft.init(N); win.resize(N); for (int i = 0; i < N; i++) win[i] = 0.5f - 0.5f * std::cos(2 * kPi * i / N); reset(); }
    void reset() {
        inRing.assign(N, 0); ola.assign(N, 0); outq.assign(Q, 0); re.assign(N, 0); im.assign(N, 0);
        ps.assign(B, 0); pn.assign(B, 0); pc.assign(B, 0); g.assign(B, 1); gs.assign(B, 1); ip = 0; cnt = 0; rd = 0; wr = H; initN = 0;
    }
    float process(float x, bool on, float amountDb, float sens) {
        inRing[ip] = x; ip = (ip + 1) % N;
        float y = outq[rd]; rd = (rd + 1) % Q;
        if (++cnt == H) { cnt = 0; frame(on, amountDb, sens); }
        return y;
    }
private:
    void frame(bool on, float amountDb, float sens) {
        for (int i = 0; i < N; i++) { re[i] = inRing[(ip + i) % N] * win[i]; im[i] = 0; }
        fft.run(re.data(), im.data(), false);
        const float gmin = dbToLin(-amountDb);
        for (int k = 0; k < B; k++) {
            float P = re[k] * re[k] + im[k] * im[k];
            if (initN < 24) { ps[k] = (ps[k] * initN + P) / (initN + 1); pn[k] = ps[k]; pc[k] = 0; }   // старт: считаем среднюю мощность
            else ps[k] = 0.9f * ps[k] + 0.1f * P;                          // медленное сглаживание для оценки шума
            if (ps[k] < pn[k]) pn[k] = ps[k]; else pn[k] *= 1.004f;       // быстро вниз, медленно вверх (~3 дБ/с)
            const float nest = std::max(pn[k] * 1.4f * sens, 1e-12f);     // компенсация смещения минимума
            const float gam = P / nest;
            const float xi = 0.92f * pc[k] / nest + 0.08f * std::max(gam - 1.f, 0.f);   // decision-directed SNR
            g[k] = std::max(gmin, xi / (1.f + xi));
        }
        if (initN < 24) initN++;
        for (int k = 0; k < B; k++) {
            float a = g[std::max(0, k - 1)], c = g[std::min(B - 1, k + 1)];
            gs[k] = on ? (a + 2 * g[k] + c) * 0.25f : 1.f;           // сглаживание по частоте против «музыкального шума»
            const float P = re[k] * re[k] + im[k] * im[k];
            pc[k] = gs[k] * gs[k] * P;
        }
        for (int k = 0; k < N; k++) { float G = gs[std::min(k, N - k)]; re[k] *= G; im[k] *= G; }
        fft.run(re.data(), im.data(), true);
        for (int i = 0; i < N; i++) ola[i] += re[i] * win[i] * (1.f / 1.5f);
        for (int i = 0; i < H; i++) { outq[wr] = ola[i]; wr = (wr + 1) % Q; }
        std::memmove(ola.data(), ola.data() + H, (N - H) * sizeof(float));
        std::fill(ola.begin() + (N - H), ola.end(), 0.f);
    }
    FFT fft; std::vector<float> win, inRing, ola, outq, re, im, ps, pn, pc, g, gs;
    int ip = 0, cnt = 0, rd = 0, wr = 0, initN = 0;
};

// ---------- Дебрезер: признаки (шумоподобность, нет тона, низкий центроид) + lookahead ----------
class DeBreath {
public:
    static constexpr int N = 1024, H = 256, M = 2048, W = 256, DL = 32768, MINF = 24;
    void prepare(double fs) {
        sr = fs; fft.init(M); win.resize(N); for (int i = 0; i < N; i++) win[i] = 0.5f - 0.5f * std::cos(2 * kPi * i / N);
        wac.assign(N, 0); { double e0 = 0; for (int i = 0; i < N; i++) e0 += (double)win[i] * win[i];
          for (int l = 0; l < N; l++) { double a = 0; for (int i = 0; i + l < N; i++) a += (double)win[i] * win[i + l]; wac[l] = (float)(a / e0); } }
        ring.assign(N, 0); dl.assign(DL, 0); dr.assign(DL, 0); re.assign(M, 0); im.assign(M, 0); P.assign(M, 0);
        std::memset(fl, 0, sizeof fl); ip = wp = cnt = 0; ref = -30; s = 0; tgt = 0;
    }
    int lookSamples(float ms) const { return std::clamp((int)(ms * 0.001 * sr), N / 2 + 3 * H, DL - 2048); }
    void process(float& l, float& r, const Params& p) {
        ring[ip] = 0.5f * (l + r); ip = (ip + 1) % N;
        dl[wp] = l; dr[wp] = r;
        const int D = lookSamples(p.dbLookMs);
        const int rp = (wp - D + DL) % DL; float xl = dl[rp], xr = dr[rp]; wp = (wp + 1) % DL;
        if (++cnt == H) { cnt = 0; hop(p, D); }
        const float ri = std::max(1.f, p.dbFadeIn * 0.001f * (float)sr), ro = std::max(1.f, p.dbFadeOut * 0.001f * (float)sr);
        if (tgt > s) s = std::min(tgt, s + 1.f / ri); else s = std::max(tgt, s - 1.f / ro);
        const float gain = 1.f - s * (1.f - dbToLin(p.dbRed));
        l = xl * gain; r = xr * gain;
    }
private:
    void hop(const Params& p, int D) {
        float e = 0;
        std::fill(re.begin(), re.end(), 0.f); std::fill(im.begin(), im.end(), 0.f);
        for (int i = 0; i < N; i++) { float x = ring[(ip + i) % N]; e += x * x; re[i] = x * win[i]; }
        const float lv = 10.f * std::log10(e / N + 1e-12f);
        fft.run(re.data(), im.data(), false);
        for (int k = 0; k < M; k++) P[k] = re[k] * re[k] + im[k] * im[k];
        const int b1 = (int)(800.0 * M / sr), b2 = std::min(M / 2, (int)(8000.0 * M / sr));
        double lg = 0, am = 0, cs = 0;
        for (int k = b1; k < b2; k++) { double q = P[k] + 1e-12; lg += std::log(q); am += q; cs += k * q; }
        const float flat = (float)(std::exp(lg / (b2 - b1)) / (am / (b2 - b1)));
        const float cent = (float)(cs / am * sr / M);
        for (int k = 0; k < M; k++) { re[k] = P[k]; im[k] = 0; }
        fft.run(re.data(), im.data(), true);
        float m = 0; const int lo = (int)(sr / 400), hi = std::min(N - 1, (int)(sr / 70));
        for (int l = lo; l <= hi; l++) m = std::max(m, re[l] / std::max(wac[l], 0.6f));   // поправка на окно
        const float pe = re[0] > 0 ? std::min(1.f, m / re[0]) : 0;
        const float sn = p.dbSens / 100.f, flT = .40f - .28f * sn, peT = .30f + .35f * sn;
        if (pe > .6f && lv > p.dbEnergy) ref += (lv > ref ? 0.3f : 0.003f) * (lv - ref);
        const uint8_t cand = (lv > p.dbEnergy && lv < ref - 8.f && pe < peT && flat > flT && cent < 4500.f) ? 1 : 0;
        std::memmove(fl, fl + 1, W - 1); fl[W - 1] = cand;
        uint8_t a[W]; std::memcpy(a, fl, W);
        for (int i = 0; i < W;) { int j = i; while (j < W && a[j] == a[i]) j++; if (a[i] == 0 && i > 0 && j < W && j - i <= 7) std::fill(a + i, a + j, 1); i = j; }
        for (int i = 0; i < W;) { int j = i; while (j < W && a[j] == a[i]) j++; if (a[i] == 1 && j - i < MINF) std::fill(a + i, a + j, 0); i = j; }
        const int back = std::max(0, (int)std::lround((D - N / 2 - H / 2) / (double)H));
        const int idx = std::max(0, W - 1 - back);
        const int foH = std::min(back, (int)std::lround(p.dbFadeOut * 0.001 * sr / H));
        const int ahead = std::min(W - 1, idx + foH);
        tgt = (p.dbOn && a[idx] && a[ahead]) ? 1.f : 0.f;
    }
    double sr = 48000; FFT fft; std::vector<float> win, wac, ring, dl, dr, re, im, P;
    uint8_t fl[W]; int ip = 0, wp = 0, cnt = 0; float ref = -30, s = 0, tgt = 0;
};

// ---------- Де-эссер: ослабляет только полосу выше частоты, когда она торчит ----------
class DeEsser {
public:
    void prepare(double fs) { sr = fs; env = 0; lastF = -1; }
    void process(float& l, float& r, const Params& p) {
        if (p.dsFreq != lastF) { hpL.hp(sr, p.dsFreq); hpR.hp(sr, p.dsFreq); lastF = p.dsFreq; atk = coef(0.0005f, sr); rel = coef(0.05f, sr); }
        const float hl = hpL.process(l), hr = hpR.process(r);
        const float sc = std::max(std::fabs(hl), std::fabs(hr));
        env += (sc > env ? atk : rel) * (sc - env);
        float red = p.dsOn ? std::clamp((linToDb(env) - p.dsThr) * 0.8f, 0.f, p.dsRange) : 0.f;
        const float k = 1.f - dbToLin(-red);
        l -= k * hl; r -= k * hr;
    }
private:
    double sr = 48000; Biquad hpL, hpR; float env = 0, lastF = -1, atk = 0.1f, rel = 0.001f;
};

// ---------- Автолевелер + компрессор + лимитер ----------
class Dynamics {
public:
    void prepare(double fs) { sr = fs; rms2 = 0; fast = 0; lvDb = 0; cg = 0; lim = 1; }
    void process(float& l, float& r, const Params& p) {
        const float m0 = std::max(std::fabs(l), std::fabs(r));
        if (p.lvOn) {
            fast += (m0 > fast ? coef(0.005f, sr) : coef(0.1f, sr)) * (m0 - fast);
            if (linToDb(fast) > -50.f) {                                   // в паузах уровень «замораживаем»
                rms2 += (m0 * m0 - rms2) * coef(1.0f, sr);
                const float rdb = 10.f * std::log10(rms2 + 1e-12f);
                const float want = std::clamp(p.lvTarget - rdb, -p.lvRange, p.lvRange);
                lvDb += (want - lvDb) * (want > lvDb ? coef(1.5f, sr) : coef(0.4f, sr));
            }
            const float gl = dbToLin(lvDb); l *= gl; r *= gl;
        }
        float mk = 0;
        if (p.cpOn) {
            const float db = linToDb(std::max(std::fabs(l), std::fabs(r))), over = db - p.cpThr, sl = 1.f - 1.f / p.cpRatio, kn = 6.f;
            float red = over < -kn / 2 ? 0.f : over > kn / 2 ? over * sl : sl * (over + kn / 2) * (over + kn / 2) / (2 * kn);
            const float t = -red;
            cg += (t - cg) * (t < cg ? coef(p.cpAtt * 0.001f, sr) : coef(p.cpRel * 0.001f, sr));
            mk = p.cpMakeup;
            const float gc = dbToLin(cg + mk); l *= gc; r *= gc;
        }
        const float og = dbToLin(p.outGain); l *= og; r *= og;
        const float ceil = dbToLin(p.limCeil), pk = std::max(std::fabs(l), std::fabs(r)), need = pk > ceil ? ceil / pk : 1.f;
        lim = need < lim ? need : lim + (1.f - lim) * coef(0.08f, sr);
        l = std::clamp(l * lim, -ceil, ceil); r = std::clamp(r * lim, -ceil, ceil);
    }
private:
    double sr = 48000; float rms2 = 0, fast = 0, lvDb = 0, cg = 0, lim = 1;
};

// ---------- Всё вместе ----------
class Engine {
public:
    void prepare(double fs) {
        sr = fs; nr[0].reset(); nr[1].reset(); db.prepare(fs); ds.prepare(fs); dy.prepare(fs); lastHpf = -1;
    }
    int latency(const Params& p) const { return NoiseReducer::N + db.lookSamples(p.dbLookMs); }
    void process(float* const* io, int nch, int n, const Params& p) {
        if (p.hpf != lastHpf) { for (auto& b : hp) b.hp(sr, std::max(20.f, p.hpf)); lastHpf = p.hpf; }
        const bool hpOn = p.hpf > 20.5f;
        for (int i = 0; i < n; i++) {
            float l = io[0][i], r = nch > 1 ? io[1][i] : l;
            if (hpOn) { l = hp[0].process(l); r = nch > 1 ? hp[1].process(r) : l; }
            l = nr[0].process(l, p.nrOn, p.nrAmount, p.nrSens);
            r = nch > 1 ? nr[1].process(r, p.nrOn, p.nrAmount, p.nrSens) : l;
            db.process(l, r, p); ds.process(l, r, p); dy.process(l, r, p);
            io[0][i] = l; if (nch > 1) io[1][i] = r;
        }
    }
private:
    double sr = 48000; NoiseReducer nr[2]; DeBreath db; DeEsser ds; Dynamics dy; Biquad hp[2]; float lastHpf = -1;
};
} // namespace vfx
