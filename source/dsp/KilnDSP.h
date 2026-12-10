// Kiln: five-circuit analog saturation engine.
// Header-only, no framework dependencies: the plugin and the measurement
// harness run exactly the same code.
//
// Signal flow (per channel), following the topology the reference unit documents:
//
//   in ─ Input ─┬──────────────────────────────────────────────────────── dry (latency matched) ─┐
//               └─ PRE EQ ─ Drive(+Slam) ─ ↑N ─ CIRCUIT ─ ↓N ─ DC ─ POST EQ ─ Auto ─ Mix ─ Delta ─ Out
//                                         (oversampled)
//
// PRE EQ and POST EQ are two independent EQs, each LowCut(+Bump) ─ Tone tilt ─ HighCut(6/30 dB).
// The pre EQ changes what distorts; the post EQ shapes the result. The original voicing is
// low cut + tone in the pre EQ and the high cut in the post EQ. Stereo modes run the chain on
// L/R or on mid/side, with Focus setting how much of each half is processed.
//
// CIRCUIT is one of five style cores built from the same blocks:
//   emphasis pair · transformer core saturation · coupling-cap clamp (dynamic bias) ·
//   asymmetric gain stage · push-pull output stage · linear voicing
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "HalfbandCoeffs.h"
#include "KilnStyles.h"

namespace kiln {

constexpr double kPi = 3.141592653589793238462643383279502884;

inline double dbToGain(double db) { return std::pow(10.0, db * 0.05); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ─────────────────────────────────────────────────────────────────────────────
// Linear filters (double precision state)
// ─────────────────────────────────────────────────────────────────────────────
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }
    void setIdentity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    inline double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setNorm(double B0, double B1, double B2, double A0, double A1, double A2) {
        const double inv = 1.0 / A0;
        b0 = B0 * inv; b1 = B1 * inv; b2 = B2 * inv; a1 = A1 * inv; a2 = A2 * inv;
    }

    // RBJ audio EQ cookbook designs
    void lowpass(double fs, double f, double q) {
        const double w = 2 * kPi * clampd(f, 1.0, 0.49 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        setNorm((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass(double fs, double f, double q) {
        const double w = 2 * kPi * clampd(f, 1.0, 0.49 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        setNorm((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peaking(double fs, double f, double q, double db) {
        const double A = std::pow(10.0, db / 40.0);
        const double w = 2 * kPi * clampd(f, 1.0, 0.49 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        setNorm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf(double fs, double f, double db) {   // shelf slope S = 1
        const double A = std::pow(10.0, db / 40.0);
        const double w = 2 * kPi * clampd(f, 1.0, 0.49 * fs) / fs, c = std::cos(w), s = std::sin(w);
        const double al = s / 2 * std::sqrt(2.0), sa = 2 * std::sqrt(A) * al;
        setNorm(A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void highShelf(double fs, double f, double db) {  // shelf slope S = 1
        const double A = std::pow(10.0, db / 40.0);
        const double w = 2 * kPi * clampd(f, 1.0, 0.49 * fs) / fs, c = std::cos(w), s = std::sin(w);
        const double al = s / 2 * std::sqrt(2.0), sa = 2 * std::sqrt(A) * al;
        setNorm(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
};

struct OnePole {
    double b0 = 1, b1 = 0, a1 = 0, z1 = 0;

    void reset() { z1 = 0; }
    void setIdentity() { b0 = 1; b1 = 0; a1 = 0; }

    inline double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y;
        return y;
    }

    void lowpass(double fs, double f) {
        const double K = std::tan(kPi * clampd(f, 0.1, 0.49 * fs) / fs), n = 1 / (1 + K);
        b0 = K * n; b1 = K * n; a1 = (K - 1) * n;
    }
    void highpass(double fs, double f) {
        const double K = std::tan(kPi * clampd(f, 0.1, 0.49 * fs) / fs), n = 1 / (1 + K);
        b0 = n; b1 = -n; a1 = (K - 1) * n;
    }
    // First-order high shelf: gain 1 at DC, gain A (linear) at Nyquist,
    // geometric midpoint (gain sqrt(A)) exactly at fc.
    void highShelf(double fs, double fc, double A) {
        const double K = std::tan(kPi * clampd(fc, 1.0, 0.49 * fs) / fs), r = std::sqrt(A);
        const double n0 = A / K + r, n1 = r - A / K, d0 = 1 / K + r, d1 = r - 1 / K;
        b0 = n0 / d0; b1 = n1 / d0; a1 = d1 / d0;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Polyphase halfband oversampling (linear phase, integer total latency)
// ─────────────────────────────────────────────────────────────────────────────
template <size_t L>  // L = number of even-index taps (2M); full filter length 2L-1
struct HalfbandUp {
    const double* g = nullptr;
    double buf[2 * L] = {};
    size_t pos = 0;

    void reset() { std::memset(buf, 0, sizeof(buf)); pos = 0; }

    inline void process(double x, double& y0, double& y1) {
        pos = (pos == 0) ? L - 1 : pos - 1;
        buf[pos] = x; buf[pos + L] = x;
        const double* h = buf + pos;               // h[m] = x[n-m]
        double acc = 0;
        for (size_t m = 0; m < L; ++m) acc += g[m] * h[m];
        y0 = 2.0 * acc;                            // even output: FIR branch
        y1 = h[L / 2 - 1];                         // odd output: pure delay (centre tap 0.5 * 2)
    }
};

template <size_t L>
struct HalfbandDown {
    const double* g = nullptr;
    double buf[2 * L] = {};
    double odd[L / 2] = {};
    size_t pos = 0, oi = 0;

    void reset() { std::memset(buf, 0, sizeof(buf)); std::memset(odd, 0, sizeof(odd)); pos = 0; oi = 0; }

    inline double process(double vEven, double vOdd) {
        pos = (pos == 0) ? L - 1 : pos - 1;
        buf[pos] = vEven; buf[pos + L] = vEven;
        const double* h = buf + pos;
        double acc = 0;
        for (size_t m = 0; m < L; ++m) acc += g[m] * h[m];
        const double delayed = odd[oi];            // vOdd from M = L/2 calls ago
        odd[oi] = vOdd;
        oi = (oi + 1 == L / 2) ? 0 : oi + 1;
        return acc + 0.5 * delayed;
    }
};

class Oversampler {
public:
    static constexpr int kMaxStages = 3;

    void prepare(int stages) {
        K = std::max(0, std::min(kMaxStages, stages));
        F = 1 << K;
        up1.g = hb::kStage1; dn1.g = hb::kStage1;
        up2.g = hb::kStage2; dn2.g = hb::kStage2;
        up3.g = hb::kStage2; dn3.g = hb::kStage2;
        // Each filter delays by (2L-2)/2 = L-1 samples at its own rate.
        const int c1 = static_cast<int>(hb::kStage1Len) - 1, c2 = static_cast<int>(hb::kStage2Len) - 1;
        int S = 0;  // total delay in top-rate samples
        if (K >= 1) S += 2 * c1 * (F / 2);
        if (K >= 2) S += 2 * c2 * (F / 4);
        if (K >= 3) S += 2 * c2 * (F / 8);
        padLen = (F - (S % F)) % F;
        latency = (S + padLen) / F;
        pad.assign(static_cast<size_t>(padLen) + 1, 0.0);
        reset();
    }

    void reset() {
        up1.reset(); up2.reset(); up3.reset();
        dn1.reset(); dn2.reset(); dn3.reset();
        std::fill(pad.begin(), pad.end(), 0.0);
        padPos = 0;
    }

    int factor() const { return F; }
    int latencySamples() const { return latency; }

    // x -> F samples in out[]
    inline void up(double x, double* out) {
        if (K == 0) { out[0] = x; return; }
        double a0, a1;
        up1.process(x, a0, a1);
        if (K == 1) { out[0] = a0; out[1] = a1; return; }
        double b[4];
        up2.process(a0, b[0], b[1]);
        up2.process(a1, b[2], b[3]);
        if (K == 2) { for (int i = 0; i < 4; ++i) out[i] = b[i]; return; }
        for (int i = 0; i < 4; ++i) up3.process(b[i], out[2 * i], out[2 * i + 1]);
    }

    // F samples in in[] -> one sample (pad delay applied at the top rate first)
    inline double down(double* in) {
        if (K == 0) return in[0];
        if (padLen > 0) {
            for (int i = 0; i < F; ++i) {
                const double v = in[i];
                in[i] = pad[static_cast<size_t>(padPos)];
                pad[static_cast<size_t>(padPos)] = v;
                padPos = (padPos + 1 == padLen) ? 0 : padPos + 1;
            }
        }
        if (K == 1) return dn1.process(in[0], in[1]);
        double b[4];
        if (K == 3) {
            for (int i = 0; i < 4; ++i) b[i] = dn3.process(in[2 * i], in[2 * i + 1]);
        } else {
            for (int i = 0; i < 4; ++i) b[i] = in[i];
        }
        const double a0 = dn2.process(b[0], b[1]);
        const double a1 = dn2.process(b[2], b[3]);
        return dn1.process(a0, a1);
    }

private:
    int K = 0, F = 1, latency = 0, padLen = 0, padPos = 0;
    HalfbandUp<hb::kStage1Len> up1;
    HalfbandUp<hb::kStage2Len> up2, up3;
    HalfbandDown<hb::kStage1Len> dn1;
    HalfbandDown<hb::kStage2Len> dn2, dn3;
    std::vector<double> pad;
};

// ─────────────────────────────────────────────────────────────────────────────
// Nonlinear building blocks
// ─────────────────────────────────────────────────────────────────────────────

// Smooth saturator with adjustable knee: t / (1 + |t|^p)^(1/p), p = 2, 4, 8,
// blended continuously by `hard` (0..2). Bounded in (-1, 1), unity slope at 0.
inline double softSat(double t, double hard) {
    const double t2 = t * t;
    const double s2 = t / std::sqrt(1.0 + t2);
    if (hard <= 0.0) return s2;
    const double t4 = t2 * t2;
    const double s4 = t / std::sqrt(std::sqrt(1.0 + t4));
    if (hard <= 1.0) return s2 + (s4 - s2) * hard;
    const double s8 = t / std::sqrt(std::sqrt(std::sqrt(1.0 + t4 * t4)));
    return s4 + (s8 - s4) * std::min(hard - 1.0, 1.0);
}

// W(e^z), the Lambert W function of an exponential: solves w + ln w = z. Used for the
// degenerated bipolar transistor, whose current obeys v = Vt ln(i/Is) + Re i exactly.
inline double lambertWexp(double z) {
    if (z < -30.0) return std::exp(z);
    double w = z > 1.0 ? z - std::log(z) : std::log1p(std::exp(z));
    for (int k = 0; k < 2; ++k) {                                   // Halley: cubic convergence from a close start
        const double f = w + std::log(w) - z, d1 = 1.0 + 1.0 / w, d2 = -1.0 / (w * w);
        w -= 2.0 * f * d1 / (2.0 * d1 * d1 - f * d2);
    }
    return w;
}

// ─────────────────────────────────────────────────────────────────────────────
// Character: the imperfections of one physical unit
// ─────────────────────────────────────────────────────────────────────────────
// No two pieces of analog gear are the same. Parts are only made to a tolerance, so
// the two channels of one box differ and its emphasis networks never quite cancel;
// the operating point wanders as it warms; an unregulated supply sags under load and
// ripples at twice the mains frequency; and the whole thing hisses and hums.
// CHARACTER scales all of it from 0 (the fitted reference, bit-identical to before)
// to 1 (a well-used unit). A serial number seeds the tolerances, so a session always
// recalls the same unit and two instances are two different boxes.

struct Rng {   // splitmix64 + Box-Muller: deterministic, cheap, good enough for audio noise
    uint64_t s;
    double spare = 0.0;
    bool haveSpare = false;
    explicit Rng(uint64_t seed = 1) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    double gauss() {
        if (haveSpare) { haveSpare = false; return spare; }
        const double u1 = std::max(1e-300, uniform()), u2 = uniform();
        const double r = std::sqrt(-2.0 * std::log(u1));
        spare = r * std::sin(6.283185307179586 * u2);
        haveSpare = true;
        return r * std::cos(6.283185307179586 * u2);
    }
};

// One channel's parts, as drawn from the serial number (unit normal deviates, clipped at 2.5 sigma).
struct Tolerance {
    double sens = 0, bias = 0, biasAbs = 0, railP = 0, railN = 0, emphPre = 0, emphPost = 0,
           focusPre = 0, focusPost = 0, xf = 0, clamp = 0, hp = 0, ls = 0, hs = 0, lp = 0, pp = 0, out = 0;
    double humPhase = 0, hum2 = 0, hum3 = 0, hiss = 0;

    static Tolerance draw(uint32_t serial, int channel) {
        Rng r(UINT64_C(0xA5A5F00D) ^ (static_cast<uint64_t>(serial) << 8) ^ static_cast<uint64_t>(channel + 1));
        auto n = [&r] { return clampd(r.gauss(), -2.5, 2.5); };
        Tolerance t;
        double* f[] = { &t.sens, &t.bias, &t.biasAbs, &t.railP, &t.railN, &t.emphPre, &t.emphPost, &t.focusPre,
                        &t.focusPost, &t.xf, &t.clamp, &t.hp, &t.ls, &t.hs, &t.lp, &t.pp, &t.out, &t.hiss };
        for (double* v : f) *v = n();
        t.humPhase = r.uniform() * 6.283185307179586;
        t.hum2 = 0.3 + 0.7 * r.uniform();
        t.hum3 = 0.3 + 0.7 * r.uniform();
        return t;
    }
};

// How each circuit misbehaves at CHARACTER = 1. Noise and hum are output-referred dBFS
// (before the Output knob); flicker is the share of 1/f noise; sag scales the supply droop.
struct Flavour { double hissDb, humDb, flicker, sag; };
inline constexpr Flavour kFlavour[kNumStyles] = {
    { -76.0,  -99.0, 0.25, 0.55 },   // TAPE: tape hiss dominates; the de-emphasis darkens it
    { -92.0, -104.0, 0.35, 0.20 },   // DESK: quiet transistor channel on a regulated supply
    { -82.0, -100.0, 0.80, 0.35 },   // GERM: germanium is noisy, mostly 1/f
    { -86.0,  -90.0, 0.50, 1.00 },   // TRIODE: heaters hum, the unregulated B+ sags
    { -84.0,  -92.0, 0.45, 0.90 },   // PENTODE
};

// One standard deviation of each spread at CHARACTER = 1.
constexpr double kTolSensDb = 0.35;     // input sensitivity (drive) per channel
constexpr double kTolRail = 0.03;       // clip rails / headroom
constexpr double kTolCorner = 0.05;     // filter corners: 5% capacitors
constexpr double kTolBiasRel = 0.04;    // operating point, relative
constexpr double kTolBiasAbs = 0.004;   // operating point, absolute (adds even harmonics to symmetric stages)
constexpr double kTolClamp = 0.05;      // conduction threshold
constexpr double kTolPP = 0.08;         // push-pull half imbalance (even harmonics leak through)
constexpr double kTolOutDb = 0.2;       // output level per channel
constexpr double kDriftBiasRel = 0.02;  // thermal wander of the operating point
constexpr double kDriftGainDb = 0.25;   // thermal wander of gain
constexpr double kDriftTau = 6.0;       // seconds
constexpr double kSagMax = 0.10;        // supply droop at full load (x flavour)
constexpr double kRipple = 0.35;        // ripple depth relative to the droop
constexpr double kCrosstalkDb = -58.0;  // channel bleed, rising 6 dB/oct above 1.5 kHz
constexpr double kInputNoiseDb = -18.0; // input-referred noise equals the stage noise at 18 dB of drive
constexpr double kInputNoiseMaxGainDb = 24.0; // past this the drive no longer raises the hiss (the first stage is padded)

// What the editor prints on the unit's tag.
struct UnitSheet { double hissDbfs, humDbfs, driveDeltaDb, outDeltaDb, biasDeltaPct, sagPct, crosstalkDb; };

inline UnitSheet describeUnit(uint32_t serial, int style, double character, const double* styleParams) {
    const Tolerance L = Tolerance::draw(serial, 0), R = Tolerance::draw(serial, 1);
    const Flavour& f = kFlavour[style];
    const double c = clampd(character, 0.0, 1.0), cn = std::pow(c, 1.5);
    const double b = std::abs(styleParams[P_BIAS]);
    const double scale = std::max(0.05, b);
    auto biasPct = [&](const Tolerance& t) { return 100.0 * c * (kTolBiasRel * b * t.bias + kTolBiasAbs * t.biasAbs) / scale; };
    UnitSheet u;
    u.hissDbfs = c > 0 ? f.hissDb + 20.0 * std::log10(cn) : -200.0;
    u.humDbfs = c > 0 ? f.humDb + 20.0 * std::log10(cn) : -200.0;
    u.driveDeltaDb = kTolSensDb * c * (L.sens - R.sens);
    u.outDeltaDb = kTolOutDb * c * (L.out - R.out);
    u.biasDeltaPct = biasPct(L) - biasPct(R);
    u.sagPct = 100.0 * kSagMax * c * f.sag;
    u.crosstalkDb = c > 0 ? kCrosstalkDb + 20.0 * std::log10(c) : -200.0;
    return u;
}

// A circuit's transfer curve, tabulated for cubic Hermite interpolation. Used when CHARACTER
// is 0: every core then has the nominal parts, so its curve is fixed and can be built once,
// off the audio thread. With CHARACTER up, each channel's parts differ and drift, and the
// core evaluates the exact law instead.
struct ShapeTable {
    static constexpr double kLo = -24.0, kHi = 24.0;
    static constexpr int kPerUnit = 256;
    std::vector<double> y, d;
    template <class F> void build(F&& fn) {
        const int n = static_cast<int>((kHi - kLo) * kPerUnit) + 2;
        y.resize(static_cast<size_t>(n)); d.resize(static_cast<size_t>(n));
        const double h = 1.0 / kPerUnit, e = 1e-4 * h;
        for (int i = 0; i < n; ++i) {
            const double v = kLo + i * h;
            y[static_cast<size_t>(i)] = fn(v);
            d[static_cast<size_t>(i)] = (fn(v + e) - fn(v - e)) / (2.0 * e) * h;   // slope per cell
        }
    }
    bool empty() const { return y.empty(); }
    inline double eval(double v) const {
        const double t = (v - kLo) * kPerUnit;
        const int i = static_cast<int>(t);
        const double f = t - i, f2 = f * f, f3 = f2 * f;
        const size_t k = static_cast<size_t>(i);
        return (2 * f3 - 3 * f2 + 1) * y[k] + (f3 - 2 * f2 + f) * d[k] + (-2 * f3 + 3 * f2) * y[k + 1] + (f3 - f2) * d[k + 1];
    }
};

// One style core at the oversampled rate. Unity small-signal gain by design:
// everything the circuit adds is distortion, dynamics and the voicing EQ.
struct StyleCore {
    const double* p = kStyleTable[0];
    double fs = 192000.0;

    OnePole emphPre, emphPost;
    Biquad focusPre, focusPost;
    OnePole xfInt;
    Biquad hp, ls, hs;
    OnePole lp;
    double vc = 0.0;             // coupling-cap charge (dynamic bias)

    bool hasEmph = false, hasFocus = false, hasXf = false, hasClamp = false, hasPP = false;
    bool hasHP = false, hasLS = false, hasHS = false, hasLP = false;
    double sens = 1, outScale = 1, bias = 0, railP = 1, railN = 1, hard = 0;
    double shapeAtBias = 0, slopeInv = 1;
    double xfAmt = 0, xfDrive = 1, xfInvDrive = 1;
    double vth = 0, aLeak = 0, aCharge = 0;
    double ppAmt = 0, ppDrive = 1, ppInvDrive = 1, ppHard = 0;
    int type = 0;
    double knee2 = 0.01, imax = 0, imaxHard = 1, leak = 0;
    double vt = 0.05, re = 1.0, reOverVt = 20.0, logReOverVt = 3.0, invVt = 20.0;   // bipolar law
    double nfbG = 1.0, nfbB = 0.0, yPrev = 0.0;
    long nfbIters = 0;
    const ShapeTable* tab = nullptr;               // set by the engine at CHARACTER 0: the stage curve
    const ShapeTable* clTab = nullptr;             // ... and, with feedback, the closed-loop curve
    double ePrev = 0.0, sPrev = 0.0, dPrev = 1.0;    // global feedback: open-loop gain, return ratio, warm start

    // character (all inert at CHARACTER = 0)
    double ppEps = 0.0;                    // push-pull imbalance
    double biasStatic = 0.0, driftGain = 1.0;
    double sagMax = 0.0, sagEnv = 0.0, V = 1.0, sagAtt = 0.0, sagRel = 0.0, invRail = 1.0;
    double ripPhase = 0.0, ripInc = 0.0;

    // Type 0: solid-state soft saturator with independent rails.
    // Type 1: class-A amplifier law. u is the grid (or base) voltage around a
    //   negative bias: grid conduction compresses positive swings (railP = how far
    //   past 0 V the grid can go), current follows Child's 3/2 law above cutoff
    //   (railN = cutoff voltage, hard = cutoff knee width) and optionally hits a
    //   ceiling (plate knee / transistor saturation, imax times the idle current).
    inline double shape(double u) const {
        if (type == 0) {
            const double L = u >= 0.0 ? railP : railN;
            return L * softSat(u / L, hard);
        }
        if (type == 2) {
            // Bipolar transistor with emitter degeneration: base drive u = Vt ln(i/Is) + Re i.
            // Exponential (soft) towards cutoff, near-linear once Re dominates, then the
            // collector bottoms out against the supply (the ceiling, imax).
            // Scaled so the idle current is 1 at u = 0:  u = Vt ln i + Re (i - 1)
            //   =>  i = (Vt/Re) W( (Re/Vt) exp((u + Re)/Vt) )
            double ic = lambertWexp(logReOverVt + (u + re) * invVt) / reOverVt;
            if (imax > 0.0) ic = imax * softSat(ic / imax, imaxHard);
            return ic;
        }
        if (u > 0.0) u = railP * softSat(u / railP, 0.5);
        const double v = u + railN;
        const double vp = 0.5 * (v + std::sqrt(v * v + knee2));
        double ip = vp * std::sqrt(vp);
        if (imax > 0.0) ip = imax * softSat(ip / imax, imaxHard);
        return ip;
    }

    // The stage on its own, normalised to unity slope at the operating point.
    inline double shapeFast(double v) const {
        return (tab != nullptr && v > ShapeTable::kLo && v < ShapeTable::kHi - 0.01) ? tab->eval(v) : shape(v);
    }
    inline double stage(double u) const {
        double y = (shapeFast(u + bias) - shapeAtBias) * slopeInv;
        if (leak > 0.0) y += leak * (u - y);
        return y;
    }

    // Global negative feedback round the stage: y = S(G (x - B y)), solved per sample by
    // Newton's method from the previous sample's answer (at the oversampled rate it moves little).
    // The closed loop solved to convergence for one input (used to build the table).
    double closedLoopExact(double x, double y) const {
        for (int k = 0; k < 60; ++k) {
            const double e = nfbG * (x - nfbB * y), h = 1e-6 * (1.0 + std::abs(e));
            const double s0 = stage(e), d = (stage(e + h) - stage(e - h)) / (2.0 * h);
            const double step = (y - s0) / (1.0 + nfbG * nfbB * std::max(0.0, d));
            y -= step;
            if (std::abs(step) < 1e-13) break;
        }
        return y;
    }

    inline double closedLoop(double x) {
        if (clTab != nullptr && x > ShapeTable::kLo && x < ShapeTable::kHi - 0.01) {
            const double y = clTab->eval(x);
            yPrev = y; ePrev = nfbG * (x - nfbB * y); sPrev = y;
            return y;
        }
        // Chord-Newton from the last sample's answer. The slope is a free secant through the
        // last two operating points (at the oversampled rate they sit close together).
        double y = yPrev;
        double e = nfbG * (x - nfbB * y);
        double s0 = stage(e);
        const double de = e - ePrev;
        if (std::abs(de) > 1e-6) dPrev = std::max(0.0, (s0 - sPrev) / de);
        const double inv = 1.0 / (1.0 + nfbG * nfbB * dPrev);
        for (int k = 0; k < 4; ++k) {
            const double step = (y - s0) * inv;
            y -= step;
            if (std::abs(step) < 1e-7) break;          // -140 dB: inaudible
            e = nfbG * (x - nfbB * y);
            s0 = stage(e);
            ++nfbIters;
        }
        ePrev = e; sPrev = s0;
        yPrev = y;
        return y;
    }

    // tol/character: this channel's parts and how much of their spread to apply (0 = reference).
    void prepare(const double* params, double sampleRateOS, const Tolerance* tol = nullptr, double character = 0.0,
                 double sagScale = 0.0, double mainsHz = 60.0) {
        p = params; fs = sampleRateOS;
        tab = nullptr; clTab = nullptr;
        const double ch = tol != nullptr ? clampd(character, 0.0, 1.0) : 0.0;
        static const Tolerance zero {};
        const Tolerance& t = ch > 0.0 ? *tol : zero;
        auto corner = [&](double hz, double dev) { return hz * (1.0 + kTolCorner * ch * dev); };
        sens = std::max(1e-6, p[P_SENS]);
        outScale = dbToGain(p[P_MAKEUP_DB]) / sens;          // from the nominal part: a hot channel is also louder
        if (ch > 0.0) {
            sens *= dbToGain(kTolSensDb * ch * t.sens);
            outScale *= dbToGain(kTolOutDb * ch * t.out);
        }

        hasEmph = p[P_EMPH_HZ] > 0.0 && std::abs(p[P_EMPH_DB]) > 1e-6;
        if (hasEmph) {
            const double A = dbToGain(p[P_EMPH_DB]);
            // the record and playback networks are separate parts, so they never cancel exactly
            emphPre.highShelf(fs, corner(p[P_EMPH_HZ], t.emphPre), A);
            emphPost.highShelf(fs, corner(p[P_EMPH_HZ], t.emphPost), 1.0 / A);
        }
        hasFocus = p[P_FOCUS_HZ] > 0.0 && std::abs(p[P_FOCUS_DB]) > 1e-6;
        if (hasFocus) {
            focusPre.peaking(fs, corner(p[P_FOCUS_HZ], t.focusPre), p[P_FOCUS_Q], p[P_FOCUS_DB]);
            focusPost.peaking(fs, corner(p[P_FOCUS_HZ], t.focusPost), p[P_FOCUS_Q], -p[P_FOCUS_DB]);
        }
        hasXf = p[P_XF_AMT] > 0.0;
        xfAmt = p[P_XF_AMT];
        xfDrive = std::max(1e-6, p[P_XF_DRIVE]);
        xfInvDrive = 1.0 / xfDrive;
        if (hasXf) xfInt.lowpass(fs, corner(p[P_XF_HZ], t.xf));

        bias = p[P_BIAS] + ch * (kTolBiasRel * std::abs(p[P_BIAS]) * t.bias + kTolBiasAbs * t.biasAbs);
        railP = std::max(1e-3, p[P_RAIL_POS] * (1.0 + kTolRail * ch * t.railP));
        railN = std::max(1e-3, p[P_RAIL_NEG] * (1.0 + kTolRail * ch * t.railN));
        type = p[P_TYPE] > 1.5 ? 2 : (p[P_TYPE] > 0.5 ? 1 : 0);
        hard = type == 0 ? clampd(p[P_HARD], 0.0, 2.0) : std::max(1e-4, p[P_HARD]);
        knee2 = hard * hard;
        imax = 0.0;
        imaxHard = clampd(p[P_IMAX_HARD], 0.0, 2.0);
        vt = std::max(1e-3, p[P_VT]);
        re = railN;                                   // transistor law: RAIL_NEG is the emitter degeneration
        reOverVt = re / vt;
        logReOverVt = std::log(reOverVt);
        invVt = 1.0 / vt;
        if (p[P_IMAX] > 0.0) {
            if (type == 1) {
                const double v0 = bias + railN, vp0 = 0.5 * (v0 + std::sqrt(v0 * v0 + knee2));
                imax = p[P_IMAX] * vp0 * std::sqrt(vp0);
            } else if (type == 2) {
                imax = p[P_IMAX] * shape(bias);      // shape() has no ceiling yet: this is the idle current
            }
        }
        nfbG = 1.0 + std::max(0.0, p[P_NFB]);
        nfbB = (nfbG - 1.0) / nfbG;                   // closed-loop small-signal gain = G / (1 + G B) = 1
        yPrev = 0.0;
        leak = clampd(p[P_LEAK], 0.0, 0.5);
        biasStatic = bias;
        shapeAtBias = shape(bias);
        const double e = 1e-5;
        slopeInv = 2 * e / (shape(bias + e) - shape(bias - e));

        hasClamp = p[P_CLAMP_VTH] > 0.0 && p[P_CLAMP_RATIO] > 0.0;
        vth = p[P_CLAMP_VTH] * (1.0 + kTolClamp * ch * t.clamp);
        aLeak = 1.0 / (std::max(0.1, p[P_CLAMP_TAU_MS]) * 1e-3 * fs);
        aCharge = p[P_CLAMP_RATIO] * aLeak;

        hasPP = p[P_PP_AMT] > 0.0;
        ppAmt = clampd(p[P_PP_AMT], 0.0, 1.0);
        ppDrive = std::max(1e-6, p[P_PP_DRIVE]);
        ppInvDrive = 1.0 / ppDrive;
        ppHard = clampd(p[P_PP_HARD], 0.0, 2.0);

        hasHP = p[P_HP_HZ] > 0.0;        if (hasHP) hp.highpass(fs, corner(p[P_HP_HZ], t.hp), 0.7071);
        hasLS = p[P_LS_HZ] > 0.0;        if (hasLS) ls.lowShelf(fs, corner(p[P_LS_HZ], t.ls), p[P_LS_DB]);
        hasHS = p[P_HS_HZ] > 0.0;        if (hasHS) hs.highShelf(fs, corner(p[P_HS_HZ], t.hs), p[P_HS_DB]);
        hasLP = p[P_LP_HZ] > 0.0;        if (hasLP) lp.lowpass(fs, std::min(corner(p[P_LP_HZ], t.lp), 0.45 * fs));

        ppEps = kTolPP * ch * t.pp;
        driftGain = 1.0;
        sagMax = kSagMax * ch * sagScale;
        sagAtt = 1.0 - std::exp(-1.0 / (0.030 * fs));         // the reservoir cap droops over ~30 ms: transients get through first
        sagRel = 1.0 - std::exp(-1.0 / (0.300 * fs));         // and recharges over ~300 ms
        invRail = 2.0 / (railP + railN);
        ripInc = 6.283185307179586 * mainsHz / fs;
        if (sagMax <= 0.0) V = 1.0;
    }

    // Slow thermal wander, set at control rate by the engine.
    void setDrift(double biasOffset, double gainMul) {
        bias = biasStatic + biasOffset;
        shapeAtBias = shape(bias);
        driftGain = gainMul;
    }

    void reset() {
        emphPre.reset(); emphPost.reset(); focusPre.reset(); focusPost.reset();
        xfInt.reset(); hp.reset(); ls.reset(); hs.reset(); lp.reset();
        vc = 0.0; yPrev = 0.0; ePrev = 0.0; sPrev = 0.0; dPrev = 1.0;
        sagEnv = 0.0; V = 1.0; ripPhase = 0.0;
    }

    // `in` is the drive-scaled program signal; returns output at program scale.
    // `noise`: hiss and hum generated by the engine, in program units, entering at the gain stage.
    inline double process(double in, double noise = 0.0) {
        double x = in * sens * driftGain;
        if (hasEmph)  x = emphPre.process(x);
        if (hasFocus) x = focusPre.process(x);
        x += noise * sens;

        // Transformer: core flux is the integral of voltage, so bass builds more
        // flux than treble at the same level. Saturating flux pulls the bass peaks down.
        if (hasXf) {
            const double u = xfInt.process(x) * xfDrive;
            const double excess = u - u / std::sqrt(1.0 + u * u);
            x -= xfAmt * excess * xfInvDrive;
        }

        // Coupling-cap clamp: grid/base conduction charges the cap on positive
        // peaks and shifts the operating point; recovery through the leak.
        if (hasClamp) {
            const double g = x - vc;
            const double over = g - vth;
            vc += (over > 0.0 ? aCharge * over : 0.0) - aLeak * vc;
            x = g;
        }

        // Asymmetric gain stage around its bias point, normalised to unity slope.
        // A sagging supply scales the rails by V: the stage clips earlier under load.
        double y;
        {
            const double u = sagMax > 0.0 ? x / V : x;
            y = nfbG > 1.0 ? closedLoop(u) : stage(u);
            if (sagMax > 0.0) y *= V;
        }

        // Symmetric (push-pull style) output stage. Mismatched halves let some even harmonics through.
        if (hasPP) {
            const double yIn = y + ppEps * y * y / (1.0 + y * y);   // ppEps is exactly 0 at CHARACTER 0
            const double s = softSat(yIn * ppDrive, ppHard) * ppInvDrive;
            y += ppAmt * (s - y);
        }

        // Supply: current follows the drive, the rails droop and ripple at twice the mains.
        if (sagMax > 0.0) {
            const double a = std::abs(x) * invRail;
            sagEnv += (a > sagEnv ? sagAtt : sagRel) * (a - sagEnv);
            ripPhase += ripInc;
            if (ripPhase > 6.283185307179586) ripPhase -= 6.283185307179586;
            const double r = std::abs(std::sin(ripPhase)) - 0.6366197723675814;
            V = 1.0 - sagMax * std::min(sagEnv, 1.5) * (1.0 + kRipple * r);
        }

        if (hasFocus) y = focusPost.process(y);
        if (hasEmph)  y = emphPost.process(y);

        if (hasHP) y = hp.process(y);
        if (hasLS) y = ls.process(y);
        if (hasHS) y = hs.process(y);
        if (hasLP) y = lp.process(y);
        return y * outScale;
    }

    // Pre-gain level relative to the clip rail (for the heat meter).
    double sensitivity() const { return sens; }
};

// ─────────────────────────────────────────────────────────────────────────────
// Engine
// ─────────────────────────────────────────────────────────────────────────────
struct EqParams {
    double lowCutHz = 10.0;      // 10..1000, 12 dB/oct; 10 = off
    bool bump = false;           // resonant head-bump at the low cut frequency
    double tone = 0.0;           // -1 (dark) .. +1 (bright), tilt around 900 Hz
    double highCutHz = 22000.0;  // 1k..22k; top of range = off
    bool steep = false;          // high cut 6 dB/oct -> 30 dB/oct
};

struct Params {
    int style = kTape;
    double drive = 3.0;          // 0..10
    bool slam = false;           // +20 dB into the circuit
    EqParams pre;                // before the circuit: shapes what distorts
    EqParams post;               // after the circuit: shapes the result
    double mix = 1.0;            // 0..1
    double outputDb = 0.0;       // -24..+24
    bool autoGain = false;       // loudness-matched compensation (Output stays as a trim)
    bool delta = false;          // output only what Kiln changes: (final output) - (latency-aligned dry)
    double inputDb = 0.0;        // -24..+24, trim at the very start (dry and wet alike)
    int stereoMode = 0;          // kStereoLR / kStereoMS (stereo only)
    int eqRoute = 0;             // how the EQ controls are wired to pre/post (the plugin's Link + placement).
                                 // A change dips the wet for a few ms and snaps the EQs instead of sweeping.
    double focus = 0.0;          // -1..+1: how the circuit is shared between the two halves (L/R or M/S).
                                 // 0 = both fully processed; -1 = only L (or M); +1 = only R (or S).
    double character = 0.0;      // 0..1: tolerances, drift, sag, hiss, hum, crosstalk
    double mainsHz = 60.0;       // 60 (Americas) or 50 (most of the world)
    uint32_t serial = 1;         // which physical unit (seeds the tolerances)
};

// L/R: left and right each through the circuit. M/S: mid and side each through the circuit.
// Focus then sets how much of each half is processed; the rest passes clean (latency aligned).
enum StereoMode { kStereoLR = 0, kStereoMS = 1 };

constexpr double kDriveDbPerStep = 4.0;     // knob 0..10 -> 0..40 dB
constexpr double kSlamDb = 20.0;
constexpr double kTiltMaxDb = 6.0;          // +/-6 dB at the extremes
constexpr double kTiltPivotHz = 900.0;
constexpr double kBumpQ = 1.6;              // ~+4 dB at the low cut frequency
constexpr double kHighCutFadeStartHz = 19000.0;
constexpr double kHighCutMaxHz = 22000.0;
constexpr double kLowCutMinHz = 10.0;       // the bottom of the low cut's range is "off"...
constexpr double kLowCutFullHz = 14.0;      // ...fading in over 10-14 Hz, so switching it is click-free
constexpr double kEqSwitchFadeSec = 0.006;  // output dips for ~6 ms either side of a stereo mode change
constexpr double kHeatDecayPer48k = 0.9995; // heat meter release per sample at 48 kHz (scaled to the real rate)

inline double autoCompDb(int style, double driveDb) {
    const double pos = clampd(driveDb / kAutoStepDb, 0.0, kAutoPoints - 1.0);
    const int i0 = std::min(static_cast<int>(pos), kAutoPoints - 2);
    const double fr = pos - i0;
    return kAutoGainDb[style][i0] * (1 - fr) + kAutoGainDb[style][i0 + 1] * fr;
}

class Engine {
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kSub = 32;              // control-rate sub-block (base samples)

    void prepare(double sampleRate, int maxBlockSize, int osStages) {
        fs = sampleRate;
        maxBlock = std::max(1, maxBlockSize);
        os = std::max(0, std::min(3, osStages));
        for (auto& c : ch) {
            c.os.prepare(os);
            c.dry.assign(static_cast<size_t>(c.os.latencySamples()) + 1, 0.0f);
        }
        latency = ch[0].os.latencySamples();
        fsOS = fs * (1 << os);
        osBuf.assign(static_cast<size_t>(1 << os), 0.0);
        styleFadeLen = std::max(1, static_cast<int>(0.015 * fsOS));
        // smoothing coefficient per sub-block (~40 ms)
        smoothCoef = 1.0 - std::exp(-static_cast<double>(kSub) / (0.040 * fs));
        eqDuckStep = std::min(1.0, static_cast<double>(kSub) / (kEqSwitchFadeSec * fs));
        heatDecay = std::pow(kHeatDecayPer48k, 48000.0 / fs);
        for (int st = 0; st < kNumStyles; ++st) {        // the nominal curves, for CHARACTER 0
            StyleCore nominal;
            nominal.prepare(kStyleTable[st], fsOS);
            shapeTables[st].build([&](double v) { return nominal.shape(v); });
            loopTables[st] = ShapeTable();
            if (kStyleTable[st][P_NFB] > 0.0) {
                double warm = 0.0;                       // continuation along the curve from its left end
                loopTables[st].build([&](double x) { warm = nominal.closedLoopExact(x, warm); return warm; });
            }
        }
        prepared = true;
        reset();
    }

    int getLatency() const { return latency; }
    float getHeatDb() const { return heatDb.load(std::memory_order_relaxed); }

    void setParams(const Params& np) { target = np; }

    void reset() {
        cur = target;
        sDriveDb = targetDriveDb();
        sOutDb = targetOutDb();
        sTrimDb = targetTrimDb();
        prevTrimGain = dbToGain(sTrimDb);
        sInDb = clampd(target.inputDb, -24.0, 24.0);
        prevInGain = dbToGain(sInDb);
        sMix = target.mix;
        sDelta = prevDelta = target.delta ? 1.0 : 0.0;
        sFocus = prevFocus = clampd(target.focus, -1.0, 1.0);
        activeRoute = target.eqRoute;
        heldPre = target.pre;
        heldPost = target.post;
        snapEqState();
        activeStyle = target.style;
        activeStereo = clampStereo(target.stereoMode);
        structHold = 0;
        sEqDuck = prevEqDuck = 1.0;
        sChar = clampd(target.character, 0.0, 1.0);
        drawUnit();
        for (int i = 0; i < kMaxChannels; ++i) {
            auto& c = ch[i];
            prepareCore(c);
            c.core.reset();
            c.fadeFrom = c.core;
            c.pink[0] = c.pink[1] = c.pink[2] = 0.0;
            c.humPhase = 0.0;
            c.driftBias = c.driftGain = 0.0;
            c.xt.highpass(fs, 1500.0);
            c.xt.reset();
            c.dc.reset();
            for (auto& f : c.eq) f.reset();
            c.os.reset();
            std::fill(c.dry.begin(), c.dry.end(), 0.0f);
            c.dryPos = 0;
        }
        fadePos = styleFadeLen;
        heatEnv[0] = heatEnv[1] = 0.0;
        for (auto& c : ch) c.dc.highpass(fs, 5.0);
        updateFilters(0);
        updateFilters(1);
    }

    void process(float* const* io, int numCh, int n) {
        if (!prepared) return;
        numCh = std::min(numCh, kMaxChannels);
        int done = 0;
        while (done < n) {
            const int len = std::min(kSub, n - done);
            controlTick();
            const bool ms = numCh == 2 && activeStereo != kStereoLR;
            if (ms) encodeMS(io, done, len);
            processSub(io, numCh, done, len);
            if (ms) decodeMS(io, done, len);
            done += len;
        }
        const double hot = std::max(heatEnv[0], numCh > 1 ? heatEnv[1] : 0.0);   // the hotter side
        heatDb.store(static_cast<float>(20.0 * std::log10(hot + 1e-9)), std::memory_order_relaxed);
    }

private:
    struct EqFilters {
        Biquad lowCut;
        OnePole tilt;
        OnePole hc1;            // first-order section (both slopes)
        Biquad hc2, hc3;        // extra sections for the 5th-order Butterworth
        void reset() { lowCut.reset(); tilt.reset(); hc1.reset(); hc2.reset(); hc3.reset(); }
    };
    // Smoothed settings of one EQ (control rate).
    struct EqState {
        double sTone = 0.0, sLowCut = 0.0, sHighCut = 0.0, sBumpQ = 0.7071;
        double tiltTrim = 1.0, lowCutWet = 0.0, highCutWet = 0.0;
        bool steep = false;
    };

    struct Channel {
        Oversampler os;
        StyleCore core, fadeFrom;
        OnePole dc;
        EqFilters eq[2];        // [0] pre, [1] post
        std::vector<float> dry;
        int dryPos = 0;
        // character
        Tolerance tol;
        Rng rng { 1 };
        double pink[3] {};
        double humPhase = 0.0;
        double driftBias = 0.0, driftGain = 0.0;
        OnePole xt;             // crosstalk from the other channel (capacitive: rises with frequency)
    };

    static int clampStereo(int v) { return std::max(0, std::min(1, v)); }

    // Mid = (L+R)/2, Side = (L-R)/2, so a centred signal hits the circuit at the same level as in L/R.
    static void encodeMS(float* const* io, int offset, int len) {
        float* l = io[0] + offset; float* r = io[1] + offset;
        for (int i = 0; i < len; ++i) { const float m = 0.5f * (l[i] + r[i]), sd = 0.5f * (l[i] - r[i]); l[i] = m; r[i] = sd; }
    }
    static void decodeMS(float* const* io, int offset, int len) {
        float* l = io[0] + offset; float* r = io[1] + offset;
        for (int i = 0; i < len; ++i) { const float m = l[i], sd = r[i]; l[i] = m + sd; r[i] = m - sd; }
    }

    // How much of channel c (L/R, or M/S once encoded) goes through the circuit at this focus.
    // Centred, both halves are fully processed; moving toward one side fades the other to clean.
    // A mono track is all mid and no side, so in M/S it follows the mid; in L/R it sits between.
    double focusAmount(double f, int c, int numCh) const {
        const double a0 = std::min(1.0, 1.0 - f), a1 = std::min(1.0, 1.0 + f);
        if (numCh == 1) return activeStereo == kStereoMS ? a0 : 0.5 * (a0 + a1);
        return c == 0 ? a0 : a1;
    }

    // Everything but the settings: used when the channels change meaning (L/R <-> M/S).
    void resetChannelState() {
        for (auto& c : ch) {
            c.core.reset();
            c.fadeFrom = c.core;
            c.os.reset();
            c.dc.reset();
            std::fill(c.dry.begin(), c.dry.end(), 0.0f);
            c.dryPos = 0;
        }
        resetEqFilters();
        fadePos = styleFadeLen;
    }

    void resetEqFilters() {
        for (auto& c : ch) for (auto& f : c.eq) f.reset();
    }

    double targetDriveDb() const { return target.drive * kDriveDbPerStep + (target.slam ? kSlamDb : 0.0); }
    // Auto compensation sits on the processed signal (where the drive changes the level);
    // the Output trim sits at the very end, after Mix and Delta, so it always sets the final level.
    double targetOutDb() const {
        return target.autoGain ? autoCompDb(target.style, targetDriveDb()) : 0.0;
    }
    double targetTrimDb() const { return clampd(target.outputDb, -24.0, 24.0); }

    void controlTick() {
        // style change -> start a short crossfade between circuits
        if (target.style != activeStyle) {
            activeStyle = target.style;
            for (auto& c : ch) {
                c.fadeFrom = c.core;
                prepareCore(c);
                c.core.reset();
            }
            fadePos = 0;
        }
        updateCharacter();
        const double k = smoothCoef;
        prevDriveGain = dbToGain(sDriveDb);
        prevOutGain = dbToGain(sOutDb);
        prevTrimGain = dbToGain(sTrimDb);
        prevInGain = dbToGain(sInDb);
        prevMix = sMix;
        prevDelta = sDelta;
        prevFocus = sFocus;
        sFocus += k * (clampd(target.focus, -1.0, 1.0) - sFocus);
        if (std::abs(sFocus - clampd(target.focus, -1.0, 1.0)) < 1e-4) sFocus = clampd(target.focus, -1.0, 1.0);
        sDriveDb += k * (targetDriveDb() - sDriveDb);
        sOutDb += k * (targetOutDb() - sOutDb);
        sTrimDb += k * (targetTrimDb() - sTrimDb);
        sInDb += k * (clampd(target.inputDb, -24.0, 24.0) - sInDb);
        sMix += k * (target.mix - sMix);
        sDelta += k * ((target.delta ? 1.0 : 0.0) - sDelta);
        if (std::abs(sDelta - (target.delta ? 1.0 : 0.0)) < 1e-4) sDelta = target.delta ? 1.0 : 0.0;

        // Stereo mode change: dip the output to silence, then clear the dry delay, circuit and
        // filters (the channels now mean something else) and stay silent until the dry delay has
        // refilled, then bring it back.
        prevEqDuck = sEqDuck;
        const int tSt = clampStereo(target.stereoMode);
        if (structHold > 0) {
            --structHold;
            sEqDuck = 0.0;
        } else if (tSt != activeStereo) {
            if (sEqDuck <= 0.0) {
                activeStereo = tSt;
                resetChannelState();
                structHold = (latency + kSub - 1) / kSub;
            }
            else sEqDuck = std::max(0.0, sEqDuck - eqDuckStep);
        } else if (target.eqRoute != activeRoute) {
            // EQ rewired (Link / placement): dip, jump straight to the new settings, come back
            if (sEqDuck <= 0.0) {
                activeRoute = target.eqRoute;
                heldPre = target.pre;
                heldPost = target.post;
                snapEqState();
                for (auto& c : ch) for (auto& f : c.eq) f.reset();
                updateFilters(0); updateFilters(1);
                // stay down until the filters' restart has passed through the circuit and the oversampler
                structHold = (latency + 2 * kSub - 1) / kSub;
            }
            else sEqDuck = std::max(0.0, sEqDuck - eqDuckStep);
        } else if (sEqDuck < 1.0) {
            sEqDuck = std::min(1.0, sEqDuck + eqDuckStep);
        }

        if (target.eqRoute == activeRoute) { heldPre = target.pre; heldPost = target.post; }
        for (int q = 0; q < 2; ++q) {
            const EqParams& e = q == 0 ? heldPre : heldPost;   // the old wiring holds during the dip
            EqState& st = eq[q];
            bool filt = false;
            auto approach = [&](double& v, double t, double eps) {
                const double d = t - v;
                if (std::abs(d) > eps) { v += k * d; filt = true; }
                else if (std::abs(d) > 0.0) { v = t; filt = true; }
            };
            approach(st.sTone, e.tone, 1e-4);
            approach(st.sLowCut, std::log(clampd(e.lowCutHz, kLowCutMinHz, 1000.0)), 1e-4);
            approach(st.sHighCut, std::log(clampd(e.highCutHz, 1000.0, kHighCutMaxHz)), 1e-4);
            approach(st.sBumpQ, e.bump ? kBumpQ : 0.7071, 1e-4);
            if (filt || e.steep != st.steep) { st.steep = e.steep; updateFilters(q); }
        }
    }

    void snapEqState() {
        for (int k = 0; k < 2; ++k) {
            const EqParams& e = k == 0 ? heldPre : heldPost;
            eq[k].sTone = e.tone;
            eq[k].sLowCut = std::log(clampd(e.lowCutHz, kLowCutMinHz, 1000.0));
            eq[k].sHighCut = std::log(clampd(e.highCutHz, 1000.0, kHighCutMaxHz));
            eq[k].sBumpQ = e.bump ? kBumpQ : 0.7071;
            eq[k].steep = e.steep;
        }
    }

    // ── character ──
    void drawUnit() {
        unitSerial = target.serial;
        unitMains = target.mainsHz;
        for (int i = 0; i < kMaxChannels; ++i) {
            ch[i].tol = Tolerance::draw(unitSerial, i);
            ch[i].rng = Rng(UINT64_C(0x5EED) + static_cast<uint64_t>(unitSerial) * UINT64_C(7919) + static_cast<uint64_t>(i) * UINT64_C(104729));
        }
    }

    void prepareCore(Channel& c) {
        c.core.prepare(kStyleTable[activeStyle], fsOS, &c.tol, sChar, kFlavour[activeStyle].sag, unitMains);
        if (sChar <= 0.0) {
            c.core.tab = &shapeTables[activeStyle];
            if (!loopTables[activeStyle].empty()) c.core.clTab = &loopTables[activeStyle];
        }
        preparedChar = sChar;
    }

    void updateCharacter() {
        const double k = smoothCoef;
        const double tc = clampd(target.character, 0.0, 1.0);
        if (std::abs(tc - sChar) > 1e-4) sChar += k * (tc - sChar); else sChar = tc;
        if (target.serial != unitSerial || std::abs(target.mainsHz - unitMains) > 0.5) {
            drawUnit();
            for (auto& c : ch) prepareCore(c);
        } else if (std::abs(sChar - preparedChar) > 0.003 || (sChar <= 0.0 && preparedChar > 0.0)) {
            for (auto& c : ch) prepareCore(c);
        }
        if (sChar <= 0.0) return;

        // thermal drift: an Ornstein-Uhlenbeck walk per channel, partly shared (same room, same warm-up)
        const double dt = static_cast<double>(kSub) / fs;
        const double a = dt / kDriftTau, b = std::sqrt(2.0 * a);
        commonBias += -a * commonBias + b * driftRng.gauss();
        commonGain += -a * commonGain + b * driftRng.gauss();
        const double nomBias = std::max(0.05, std::abs(kStyleTable[activeStyle][P_BIAS]));
        for (auto& c : ch) {
            c.driftBias += -a * c.driftBias + b * c.rng.gauss();
            c.driftGain += -a * c.driftGain + b * c.rng.gauss();
            const double db = 0.6 * commonBias + 0.8 * c.driftBias;
            const double dg = 0.6 * commonGain + 0.8 * c.driftGain;
            c.core.setDrift(kDriftBiasRel * sChar * nomBias * db, dbToGain(kDriftGainDb * sChar * dg));
        }
    }

    // White + 1/f noise (Kellet's economy pink filter, normalised to unit RMS at 48 kHz).
    static double colouredNoise(Channel& c, double flicker) {
        const double w = c.rng.gauss();
        c.pink[0] = 0.99765 * c.pink[0] + w * 0.0990460;
        c.pink[1] = 0.96300 * c.pink[1] + w * 0.2965164;
        c.pink[2] = 0.57000 * c.pink[2] + w * 1.0526913;
        const double pk = (c.pink[0] + c.pink[1] + c.pink[2] + w * 0.1848) * kPinkNorm;
        return (1.0 - flicker) * w + flicker * pk;
    }

    void updateFilters(int q) {
        EqState& st = eq[q];
        const double A = dbToGain(2.0 * st.sTone * kTiltMaxDb);    // total tilt across the band
        st.tiltTrim = 1.0 / std::sqrt(A);                          // pivot stays at 0 dB
        const double lc = std::exp(st.sLowCut);
        const double hcHz = std::exp(st.sHighCut);
        st.lowCutWet = clampd(std::log(lc / kLowCutMinHz) / std::log(kLowCutFullHz / kLowCutMinHz), 0.0, 1.0);
        const double hcEff = std::min(hcHz, 0.45 * fs);
        // fade the high cut out over the top of its range so "off" is click-free
        st.highCutWet = 1.0 - clampd((hcHz - kHighCutFadeStartHz) / (kHighCutMaxHz - kHighCutFadeStartHz), 0.0, 1.0);
        for (auto& ch_ : ch) {
            EqFilters& c = ch_.eq[q];
            c.tilt.highShelf(fs, kTiltPivotHz, A);
            c.lowCut.highpass(fs, std::max(lc, 1.0), st.sBumpQ);
            c.hc1.lowpass(fs, hcEff);
            // 5th-order Butterworth = 1st-order + biquads with Q = 0.618, 1.618
            c.hc2.lowpass(fs, hcEff, 0.6180339887);
            c.hc3.lowpass(fs, hcEff, 1.6180339887);
        }
    }

    void processSub(float* const* io, int numCh, int offset, int len) {
        const int F = 1 << os;
        const double g0 = prevDriveGain, g1 = dbToGain(sDriveDb);
        const double o0 = prevOutGain, o1 = dbToGain(sOutDb);           // auto compensation (wet)
        const double r0 = prevTrimGain, r1 = dbToGain(sTrimDb);         // output trim (final)
        const double m0 = prevMix, m1 = sMix;
        const double d0 = prevEqDuck, d1 = sEqDuck;
        const double x0 = prevDelta, x1 = sDelta;
        const double i0 = prevInGain, i1 = dbToGain(sInDb);
        const double inv = 1.0 / len;
        const double sens = ch[0].core.sensitivity();
        int fp = fadePos, fpEnd = fadePos;

        // character: noise levels for this sub-block, and a copy of the inputs for crosstalk
        const bool analog = sChar > 0.0;
        const Flavour& fl = kFlavour[activeStyle];
        const double cn = std::pow(sChar, 1.5);
        const double hissAmp = analog ? dbToGain(fl.hissDb) * cn : 0.0;
        const double humAmp = analog ? dbToGain(fl.humDb) * cn : 0.0;
        const double inNoiseAmp = hissAmp * dbToGain(kInputNoiseDb) * std::min(1.0, dbToGain(kInputNoiseMaxGainDb) / std::max(1e-9, g1));
        const double xtAmt = analog && numCh > 1 ? dbToGain(kCrosstalkDb) * sChar : 0.0;
        const double humInc = 6.283185307179586 * unitMains / fs;
        float inCopy[kMaxChannels][kSub];
        if (xtAmt > 0.0)
            for (int c = 0; c < numCh; ++c)
                std::memcpy(inCopy[c], io[c] + offset, sizeof(float) * static_cast<size_t>(len));

        for (int c = 0; c < numCh; ++c) {
            Channel& C = ch[c];
            float* x = io[c] + offset;
            const double fa0 = focusAmount(prevFocus, c, numCh), fa1 = focusAmount(sFocus, c, numCh);
            const bool wet = fa0 > 0.0 || fa1 > 0.0;   // a half focused fully away is left clean (and costs nothing)
            fp = fadePos;
            for (int i = 0; i < len; ++i) {
                const double t = (i + 1) * inv;
                const double in = x[i] * (i0 + (i1 - i0) * t);

                // dry path, delayed to match the oversampler latency
                float dry = static_cast<float>(in);
                if (latency > 0) {
                    dry = C.dry[static_cast<size_t>(C.dryPos)];
                    C.dry[static_cast<size_t>(C.dryPos)] = static_cast<float>(in);
                    C.dryPos = (C.dryPos + 1 == latency) ? 0 : C.dryPos + 1;
                }

                const double duck = d0 + (d1 - d0) * t;   // EQ placement / stereo mode switch dip
                if (!wet) {   // the half this stereo mode leaves alone: clean, time-aligned
                    x[i] = static_cast<float>(dry * (1.0 - (x0 + (x1 - x0) * t)) * (r0 + (r1 - r0) * t) * duck);
                    continue;
                }

                // crosstalk from the other channel, then the pre EQ (shapes what distorts)
                double s = in;
                if (xtAmt > 0.0) s += xtAmt * C.xt.process(inCopy[1 - c][i] * (i0 + (i1 - i0) * t));
                s = applyEq(C.eq[0], eq[0], s);
                double stageNoise = 0.0;
                if (analog) {
                    s += inNoiseAmp * (1.0 + 0.15 * C.tol.hiss) * colouredNoise(C, fl.flicker);   // input stage, amplified by the drive
                    C.humPhase += humInc;
                    if (C.humPhase > 6.283185307179586) C.humPhase -= 6.283185307179586;
                    const double ph = C.humPhase + C.tol.humPhase;
                    const double hum = std::sin(ph) + 0.5 * C.tol.hum2 * std::sin(2.0 * ph + 1.1)
                                     + 0.9 * C.tol.hum3 * (std::abs(std::sin(ph)) - 0.6366197723675814);   // rectifier buzz
                    stageNoise = hissAmp * (1.0 + 0.15 * C.tol.hiss) * colouredNoise(C, fl.flicker) + humAmp * hum;
                }
                s *= g0 + (g1 - g0) * t;

                {   // heat meter: level against the clip rail, per channel
                    const double lvl = std::abs(s) * sens * fa1;
                    double& env = heatEnv[c];
                    env = lvl > env ? lvl : env * heatDecay;
                }

                // oversampled circuit
                C.os.up(s, osBuf.data());
                for (int k = 0; k < F; ++k) {
                    double y = C.core.process(osBuf[static_cast<size_t>(k)], stageNoise);
                    if (fp < styleFadeLen) {
                        const double w = static_cast<double>(fp) / styleFadeLen;
                        y = w * y + (1.0 - w) * C.fadeFrom.process(osBuf[static_cast<size_t>(k)], stageNoise);
                        ++fp;
                    }
                    osBuf[static_cast<size_t>(k)] = y;
                }
                double w = C.os.down(osBuf.data());

                // post: DC, then the post EQ
                w = C.dc.process(w);
                w = applyEq(C.eq[1], eq[1], w);
                w *= o0 + (o1 - o0) * t;

                const double m = (m0 + (m1 - m0) * t) * (fa0 + (fa1 - fa0) * t);
                const double out = dry + (w - dry) * m;
                x[i] = static_cast<float>((out - dry * (x0 + (x1 - x0) * t)) * (r0 + (r1 - r0) * t) * duck);
            }
            if (wet) fpEnd = fp;   // a channel left clean doesn't advance the style crossfade
        }
        fadePos = fpEnd;
    }

    // One EQ: low cut (+bump), tone tilt, high cut. The filters always run, so a section that is
    // switched off (wet 0) can fade back in without a click.
    static double applyEq(EqFilters& f, const EqState& e, double x) {
        const double lc = f.lowCut.process(x);
        x += (lc - x) * e.lowCutWet;
        x = f.tilt.process(x) * e.tiltTrim;
        double hc = f.hc1.process(x);
        if (e.steep) hc = f.hc3.process(f.hc2.process(hc));
        return x + (hc - x) * e.highCutWet;
    }

    double fs = 48000.0, fsOS = 192000.0;
    int maxBlock = 512, os = 2, latency = 0;
    bool prepared = false;
    Channel ch[kMaxChannels];
    ShapeTable shapeTables[kNumStyles], loopTables[kNumStyles];
    std::vector<double> osBuf;

    Params target, cur;
    int activeStyle = kTape;
    int styleFadeLen = 1, fadePos = 0;
    double smoothCoef = 0.1;
    double sDriveDb = 12.0, sOutDb = 0.0, sMix = 1.0;
    EqState eq[2];                      // [0] pre, [1] post
    double prevDriveGain = 1.0, prevOutGain = 1.0, prevMix = 1.0;
    double sTrimDb = 0.0, prevTrimGain = 1.0;
    double sDelta = 0.0, prevDelta = 0.0;
    double sEqDuck = 1.0, prevEqDuck = 1.0, eqDuckStep = 0.1;
    double heatEnv[kMaxChannels] = {}, heatDecay = kHeatDecayPer48k;
    double sInDb = 0.0, prevInGain = 1.0;
    int activeStereo = kStereoLR, structHold = 0;
    int activeRoute = 0;
    EqParams heldPre, heldPost;
    double sFocus = 0.0, prevFocus = 0.0;
    std::atomic<float> heatDb { -120.0f };

    double sChar = 0.0, preparedChar = 0.0, unitMains = 60.0;
    uint32_t unitSerial = 1;
    Rng driftRng { 0xD81F7ull };
    double commonBias = 0.0, commonGain = 0.0;
    static constexpr double kPinkNorm = 0.2;
};

} // namespace kiln
