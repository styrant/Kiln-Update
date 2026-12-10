// Kiln style definitions: the five circuit models as parameter sets.
// The numbers here are fitted by tools/fit_styles.py against published bench
// measurements (see DESIGN.md). Edit by hand only if you know what you're doing;
// re-run the fitter and tools/make_autogain.py after any change.
#pragma once

namespace kiln {

enum StyleId : int { kTape = 0, kDesk, kGerm, kTriode, kPentode, kNumStyles };

enum StyleParam : int {
    P_SENS = 0,        // input sensitivity into the circuit (linear)
    P_MAKEUP_DB,       // static output trim
    P_EMPH_HZ,         // pre/de-emphasis shelf corner (Hz), 0 = off
    P_EMPH_DB,         // pre-emphasis amount (dB); the inverse is applied after the circuit
    P_FOCUS_HZ,        // mid-focus peak (Hz), 0 = off
    P_FOCUS_DB,        // mid-focus amount (dB); inverse applied after the circuit
    P_FOCUS_Q,
    P_XF_AMT,          // transformer core saturation amount (0..1)
    P_XF_HZ,           // flux integrator corner (Hz): lower = only deep bass saturates
    P_XF_DRIVE,        // flux scaling: higher = core saturates earlier
    P_BIAS,            // static operating-point offset (even harmonics)
    P_RAIL_POS,        // positive clip rail
    P_RAIL_NEG,        // negative clip rail
    P_HARD,            // knee hardness 0 (soft, p=2) .. 1 (p=4) .. 2 (p=8)
    P_CLAMP_VTH,       // grid/base conduction threshold, 0 = clamp off
    P_CLAMP_RATIO,     // conduction vs leak conductance ratio (how hard the coupling cap clamps)
    P_CLAMP_TAU_MS,    // coupling cap recovery time (ms)
    P_PP_AMT,          // symmetric (push-pull style) output stage amount (0..1)
    P_PP_DRIVE,        // output stage drive
    P_PP_HARD,         // output stage knee hardness
    P_HP_HZ,           // voicing: 2nd-order high-pass (Hz), 0 = off
    P_LS_HZ,           // voicing: low shelf corner (Hz), 0 = off
    P_LS_DB,
    P_HS_HZ,           // voicing: high shelf corner (Hz), 0 = off
    P_HS_DB,
    P_LP_HZ,           // voicing: 1st-order low-pass (Hz), 0 = off
    P_TYPE,            // gain stage law: 0 = soft saturator, 1 = valve (Child's 3/2 law), 2 = bipolar transistor (Ebers-Moll, degenerated)
    P_IMAX,            // class-A: current ceiling as a multiple of the idle current (0 = none)
    P_IMAX_HARD,       // class-A: ceiling knee hardness
    P_LEAK,            // linear leakage past the knee: the stage never fully squares off (germanium: collector leakage)
    P_NFB,             // global negative feedback round the stage: open-loop gain = 1 + NFB, closed-loop gain stays 1
    P_VT,              // transistor law: thermal voltage in input units (smaller = sharper exponential, more 2nd harmonic)
    P_COUNT
};

// Short names and one-line descriptions used by the UI.
static constexpr const char* kStyleNames[kNumStyles] = { "TAPE", "DESK", "GERM", "TRIODE", "PENTODE" };
static constexpr const char* kStyleBlurbs[kNumStyles] = {
    "Ampex 350 preamp: pentodes, single-ended output, feedback",
    "EMI TG channel: silicon class A, transformer weight",
    "Neve 1057: germanium class A into a gapped transformer",
    "Culture Vulture T: 6AS6 as a triode, even harmonics",
    "Culture Vulture P1: 6AS6 as a pentode, breaks up"
};

// Parameter table [style][param]. Mutable so the measurement harness can fit it;
// the plugin treats it as constant.
inline double kStyleTable[kNumStyles][P_COUNT] = {
    // SENS | MAKEUP_DB | EMPH_HZ | EMPH_DB | FOCUS_HZ | FOCUS_DB | FOCUS_Q | XF_AMT | XF_HZ | XF_DRIVE | BIAS | RAIL_POS | RAIL_NEG | HARD | CLAMP_VTH | CLAMP_RATIO | CLAMP_TAU_MS | PP_AMT | PP_DRIVE | PP_HARD | HP_HZ | LS_HZ | LS_DB | HS_HZ | HS_DB | LP_HZ | TYPE | IMAX | IMAX_HARD | LEAK | NFB | VT
    // TAPE (Ampex 350: 12SJ7 pentodes into a single-ended 6F6 output, resistor feedback, transformers)
    { 0.919225, -1.5, 0, 0, 0, 0, 0.7, 0.5, 40, 0.972197,
      -0.706606, 0.108447, 1.6193, 0.0760459, 0.706606, 1.29641, 36.4025, 0, 1, 1,
      0, 0, 0, 14000, 3, 0, 1, 1.7027, 0.0698148, 0.00448448,
      3.46648, 0.05 },
    // DESK (EMI TG12345: BC109 silicon class A, transformer coupled)
    { 0.905603, 0, 0, 0, 0, 0, 0.7, 0.8, 30, 1.5,
      -0.129642, 1, 0.533905, 0.2, 0.522491, 2.66257, 25, 0, 1, 1,
      0, 80, 0.8, 9000, 2.85, 0, 2, 2.94251, 0.235494, 0,
      0, 0.0322175 },
    // GERM (Neve 1057: B100 germanium input, class A output into the gapped LO1166)
    { 0.603457, 0, 0, 0, 0, 0, 0.7, 1, 50, 1.117,
      -0.147009, 1, 0.286019, 0.2, 0, 0, 30, 0, 1, 1,
      0, 0, 0, 0, 0, 17700, 2, 2.6748, 0.954863, 0.00685856,
      0, 0.0800821 },
    // TRIODE (Culture Vulture T: EF86 in, 6AS6 triode-connected, 5963 out)
    { 1.14373, 0, 0, 0, 0, 0, 0.7, 0, 30, 1,
      -0.885383, 0.0340332, 1.86879, 0.120532, 0.885383, 4.41718, 98.6746, 0.000267773, 0.966903, 1,
      20, 0, 0, 10000, 2, 0, 1, 0, 1, 0,
      0, 0.05 },
    // PENTODE (Culture Vulture P1: EF86 in, 6AS6 pentode, 5963 out)
    { 0.665438, 0, 0, 0, 0, 0, 0.7, 0, 30, 1,
      -0.360095, 0.114125, 1.05314, 0.12, 0.360095, 4.59544, 30, 0.22275, 0.493287, 1,
      26.5, 0, 0, 0, 0, 0, 1, 2.34027, 0.948434, 0,
      0, 0.05 },
};

// Loudness-matched Auto compensation (dB) per style, indexed by total drive gain
// in steps of kAutoStepDb starting at 0 dB. Generated by tools/make_autogain.py.
static constexpr int kAutoPoints = 17;
static constexpr double kAutoStepDb = 4.0;
inline double kAutoGainDb[kNumStyles][kAutoPoints] = {
    { 1.09, -2.84, -6.60, -9.77, -12.03, -13.48, -14.37, -14.99, -15.50, -16.07, -16.82, -17.87, -19.36, -21.34, -23.83, -26.77, -30.05 },  // TAPE
    { -0.71, -4.53, -7.95, -10.67, -12.67, -14.14, -15.26, -16.07, -16.65, -17.04, -17.29, -17.45, -17.55, -17.61, -17.64, -17.67, -17.68 },  // DESK
    { 0.87, -2.78, -5.99, -8.55, -10.42, -11.70, -12.56, -13.16, -13.61, -13.99, -14.41, -14.96, -15.74, -16.85, -18.40, -20.44, -22.97 },  // GERM
    { -0.42, -4.41, -8.31, -11.50, -13.56, -14.76, -15.41, -15.74, -15.89, -15.96, -15.98, -16.00, -16.00, -16.00, -16.00, -16.00, -16.00 },  // TRIODE
    { 0.16, -3.69, -7.27, -10.19, -12.19, -13.35, -13.96, -14.25, -14.37, -14.42, -14.43, -14.43, -14.43, -14.43, -14.43, -14.43, -14.42 },  // PENTODE
};

} // namespace kiln
