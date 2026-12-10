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
        if (u > 0.0) u = railP * softSat(u / railP, 0.5);
        const double v = u + railN;
        const double vp = 0.5 * (v + std::sqrt(v * v + knee2));
        double ip = vp * std::sqrt(vp);
        if (imax > 0.0) ip = imax * softSat(ip / imax, imaxHard);
        return ip;
    }

    void prepare(const double* params, double sampleRateOS) {
        p = params; fs = sampleRateOS;
        sens = std::max(1e-6, p[P_SENS]);
        outScale = dbToGain(p[P_MAKEUP_DB]) / sens;

        hasEmph = p[P_EMPH_HZ] > 0.0 && std::abs(p[P_EMPH_DB]) > 1e-6;
        if (hasEmph) {
            const double A = dbToGain(p[P_EMPH_DB]);
            emphPre.highShelf(fs, p[P_EMPH_HZ], A);
            emphPost.highShelf(fs, p[P_EMPH_HZ], 1.0 / A);
        }
        hasFocus = p[P_FOCUS_HZ] > 0.0 && std::abs(p[P_FOCUS_DB]) > 1e-6;
        if (hasFocus) {
            focusPre.peaking(fs, p[P_FOCUS_HZ], p[P_FOCUS_Q], p[P_FOCUS_DB]);
            focusPost.peaking(fs, p[P_FOCUS_HZ], p[P_FOCUS_Q], -p[P_FOCUS_DB]);
        }
        hasXf = p[P_XF_AMT] > 0.0;
        xfAmt = p[P_XF_AMT];
        xfDrive = std::max(1e-6, p[P_XF_DRIVE]);
        xfInvDrive = 1.0 / xfDrive;
        if (hasXf) xfInt.lowpass(fs, p[P_XF_HZ]);

        bias = p[P_BIAS];
        railP = std::max(1e-3, p[P_RAIL_POS]);
        railN = std::max(1e-3, p[P_RAIL_NEG]);
        type = p[P_TYPE] > 0.5 ? 1 : 0;
        hard = type == 0 ? clampd(p[P_HARD], 0.0, 2.0) : std::max(1e-4, p[P_HARD]);
        knee2 = hard * hard;
        imax = 0.0;
        imaxHard = clampd(p[P_IMAX_HARD], 0.0, 2.0);
        if (type == 1 && p[P_IMAX] > 0.0) {
            const double v0 = bias + railN, vp0 = 0.5 * (v0 + std::sqrt(v0 * v0 + knee2));
            imax = p[P_IMAX] * vp0 * std::sqrt(vp0);
        }
        leak = clampd(p[P_LEAK], 0.0, 0.5);
        shapeAtBias = shape(bias);
        const double e = 1e-5;
        slopeInv = 2 * e / (shape(bias + e) - shape(bias - e));

        hasClamp = p[P_CLAMP_VTH] > 0.0 && p[P_CLAMP_RATIO] > 0.0;
        vth = p[P_CLAMP_VTH];
        aLeak = 1.0 / (std::max(0.1, p[P_CLAMP_TAU_MS]) * 1e-3 * fs);
        aCharge = p[P_CLAMP_RATIO] * aLeak;

        hasPP = p[P_PP_AMT] > 0.0;
        ppAmt = clampd(p[P_PP_AMT], 0.0, 1.0);
        ppDrive = std::max(1e-6, p[P_PP_DRIVE]);
        ppInvDrive = 1.0 / ppDrive;
        ppHard = clampd(p[P_PP_HARD], 0.0, 2.0);

        hasHP = p[P_HP_HZ] > 0.0;        if (hasHP) hp.highpass(fs, p[P_HP_HZ], 0.7071);
        hasLS = p[P_LS_HZ] > 0.0;        if (hasLS) ls.lowShelf(fs, p[P_LS_HZ], p[P_LS_DB]);
        hasHS = p[P_HS_HZ] > 0.0;        if (hasHS) hs.highShelf(fs, p[P_HS_HZ], p[P_HS_DB]);
        hasLP = p[P_LP_HZ] > 0.0;        if (hasLP) lp.lowpass(fs, p[P_LP_HZ]);
    }

    void reset() {
        emphPre.reset(); emphPost.reset(); focusPre.reset(); focusPost.reset();
        xfInt.reset(); hp.reset(); ls.reset(); hs.reset(); lp.reset();
        vc = 0.0;
    }

    // `in` is the drive-scaled program signal; returns output at program scale.
    inline double process(double in) {
        double x = in * sens;
        if (hasEmph)  x = emphPre.process(x);
        if (hasFocus) x = focusPre.process(x);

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
        double y = (shape(x + bias) - shapeAtBias) * slopeInv;
        if (leak > 0.0) y += leak * (x - y);

        // Symmetric (push-pull style) output stage.
        if (hasPP) {
            const double s = softSat(y * ppDrive, ppHard) * ppInvDrive;
            y += ppAmt * (s - y);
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
        for (auto& c : ch) {
            c.core.prepare(kStyleTable[activeStyle], fsOS);
            c.core.reset();
            c.fadeFrom = c.core;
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
                c.core.prepare(kStyleTable[activeStyle], fsOS);
                c.core.reset();
            }
            fadePos = 0;
        }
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
                sEqDuck = eqDuckStep;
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

                // pre EQ: shapes what distorts
                double s = applyEq(C.eq[0], eq[0], in);
                s *= g0 + (g1 - g0) * t;

                {   // heat meter: level against the clip rail, per channel
                    const double lvl = std::abs(s) * sens * fa1;
                    double& env = heatEnv[c];
                    env = lvl > env ? lvl : env * heatDecay;
                }

                // oversampled circuit
                C.os.up(s, osBuf.data());
                for (int k = 0; k < F; ++k) {
                    double y = C.core.process(osBuf[static_cast<size_t>(k)]);
                    if (fp < styleFadeLen) {
                        const double w = static_cast<double>(fp) / styleFadeLen;
                        y = w * y + (1.0 - w) * C.fadeFrom.process(osBuf[static_cast<size_t>(k)]);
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
};

} // namespace kiln
