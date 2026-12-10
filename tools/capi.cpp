// C shim so tools/*.py can drive the exact engine the plugin uses (via ctypes).
#include "../source/dsp/KilnDSP.h"

extern "C" {
void* kiln_create(double sr, int maxBlock, int osStages) {
    auto* e = new kiln::Engine();
    e->prepare(sr, maxBlock, osStages);
    return e;
}
void kiln_destroy(void* p) { delete static_cast<kiln::Engine*>(p); }
void kiln_set(void* p, int style, double drive, int slam, double tone, double lowcut, int bump,
              double highcut, int steep, double mix, double outDb, int autoGain) {
    kiln::Params q;
    q.style = style; q.drive = drive; q.slam = slam != 0; q.pre.tone = tone; q.pre.lowCutHz = lowcut;
    q.pre.bump = bump != 0; q.post.highCutHz = highcut; q.post.steep = steep != 0; q.mix = mix;
    q.outputDb = outDb; q.autoGain = autoGain != 0;
    static_cast<kiln::Engine*>(p)->setParams(q);
}
void kiln_reset(void* p) { static_cast<kiln::Engine*>(p)->reset(); }
void kiln_process(void* p, float* l, float* r, int n) {
    float* io[2] = { l, r };
    static_cast<kiln::Engine*>(p)->process(io, r ? 2 : 1, n);
}
int kiln_latency(void* p) { return static_cast<kiln::Engine*>(p)->getLatency(); }
float kiln_heat(void* p) { return static_cast<kiln::Engine*>(p)->getHeatDb(); }
int kiln_param_count() { return kiln::P_COUNT; }
void kiln_set_style_param(int s, int i, double v) { kiln::kStyleTable[s][i] = v; }
double kiln_get_style_param(int s, int i) { return kiln::kStyleTable[s][i]; }
void kiln_set_auto(int s, int i, double v) { kiln::kAutoGainDb[s][i] = v; }
int kiln_auto_points() { return kiln::kAutoPoints; }
double kiln_auto_step() { return kiln::kAutoStepDb; }
}
