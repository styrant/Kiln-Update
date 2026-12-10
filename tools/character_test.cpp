// Measures what CHARACTER does. Build: g++ -O2 -std=c++17 -I source/dsp tools/character_test.cpp -o character_test
// (At release, CHARACTER 0 was also checked bit-identical against v1.0.0's engine for every circuit and oversampling setting.)
#include "KilnDSP.h"
#include <cstdio>
#include <random>
#include <complex>
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); } } while (0)
static const char* names[] = {"TAPE","DESK","GERM","TRIODE","PENTODE"};

static double rmsDb(const std::vector<float>& v, size_t a = 0) { double s=0; for (size_t i=a;i<v.size();++i) s+=double(v[i])*v[i]; return 10*std::log10(s/(v.size()-a)+1e-30); }
static double toneDb(const std::vector<float>& v, double fs, double f, size_t a) {
  std::complex<double> acc=0; size_t n=0; for (size_t i=a;i<v.size();++i,++n) acc += double(v[i])*std::polar(1.0,-2*M_PI*f*i/fs);
  return 20*std::log10(2*std::abs(acc)/n + 1e-30); }

int main() {
  const double fs = 48000;
  std::mt19937 rng(1); std::uniform_real_distribution<float> u(-0.5f,0.5f);
  std::printf("1. noise floor at CHARACTER 100%%, drive 3, silence in (output dBFS)\n");
  for (int style=0; style<5; ++style) {
    kiln::Engine e; e.prepare(fs,512,2); kiln::Params p; p.style=style; p.drive=3; p.character=1.0; p.serial=472; e.setParams(p); e.reset();
    std::vector<float> L(fs*6), R(fs*6);
    for (size_t s=0; s<L.size(); s+=512) { float* io[2]={L.data()+s,R.data()+s}; e.process(io,2,(int)std::min<size_t>(512,L.size()-s)); }
    const size_t a = fs*2;
    std::printf("  %-8s total %6.1f dBFS   hum 60 Hz %6.1f   120 Hz %6.1f\n", names[style], rmsDb(L,a), toneDb(L,fs,60,a), toneDb(L,fs,120,a));
    CHECK(rmsDb(L,a) < -60 && rmsDb(L,a) > -110, "noise floor out of range");
  }
  {
    kiln::Engine e; e.prepare(fs,512,2); kiln::Params p; p.style=0; p.drive=10; p.slam=true; p.character=1.0; p.serial=472; e.setParams(p); e.reset();
    std::vector<float> L(fs*4), R(fs*4); for (size_t s=0; s<L.size(); s+=512) { float* io[2]={L.data()+s,R.data()+s}; e.process(io,2,(int)std::min<size_t>(512,L.size()-s)); }
    std::printf("  TAPE at drive 10 + slam (no auto): %.1f dBFS, the input stage's hiss amplified by the drive\n", rmsDb(L,fs*2));
  }

  std::printf("2. the two channels of one unit, same signal in, CHARACTER 100%%\n");
  for (int style=0; style<5; ++style) {
    kiln::Engine e; e.prepare(fs,512,2); kiln::Params p; p.style=style; p.drive=6; p.character=1.0; p.serial=472; e.setParams(p); e.reset();
    std::vector<float> L(fs*3), R(fs*3);
    for (size_t i=0;i<L.size();++i) L[i]=R[i]=0.3f*std::sin(2*M_PI*220*i/fs);
    for (size_t s=0; s<L.size(); s+=512) { float* io[2]={L.data()+s,R.data()+s}; e.process(io,2,(int)std::min<size_t>(512,L.size()-s)); }
    const size_t a=fs; const double dl=rmsDb(L,a), dr=rmsDb(R,a);
    double h2l = toneDb(L,fs,440,a)-toneDb(L,fs,220,a), h2r = toneDb(R,fs,440,a)-toneDb(R,fs,220,a);
    auto ds = kiln::describeUnit(472, style, 1.0, kiln::kStyleTable[style]);
    std::printf("  %-8s level L-R %+5.2f dB   2nd harmonic L %6.1f / R %6.1f dB   (tag: drive d %+.2f dB, sag %.1f%%)\n", names[style], dl-dr, h2l, h2r, ds.driveDeltaDb, ds.sagPct);
    CHECK(std::abs(dl-dr) < 2.0, "channel mismatch too large");
  }
  std::printf("3. different serial numbers are different units\n");
  { double prev=1e9; int distinct=0;
    for (uint32_t ser : {1u, 2u, 1969u, 8888u}) { auto d = kiln::describeUnit(ser, 3, 1.0, kiln::kStyleTable[3]); if (std::abs(d.driveDeltaDb-prev)>1e-6) ++distinct; prev=d.driveDeltaDb;
      std::printf("  unit %4u: drive L-R %+.2f dB, out L-R %+.2f dB, bias L-R %+.1f%%\n", ser, d.driveDeltaDb, d.outDeltaDb, d.biasDeltaPct); }
    CHECK(distinct==4, "serials should differ"); }

  std::printf("4. drift over 60 s (TRIODE, steady sine, gain wander)\n");
  { kiln::Engine e; e.prepare(fs,512,1); kiln::Params p; p.style=3; p.drive=5; p.character=1.0; p.serial=7; e.setParams(p); e.reset();
    double lo=1e9, hi=-1e9; std::vector<float> L(fs/2), R(fs/2); size_t n=0;
    for (int sec=0; sec<120; ++sec) { for (size_t i=0;i<L.size();++i,++n) L[i]=R[i]=0.2f*std::sin(2*M_PI*330*n/fs);
      for (size_t s=0;s<L.size();s+=512){ float* io[2]={L.data()+s,R.data()+s}; e.process(io,2,(int)std::min<size_t>(512,L.size()-s)); }
      if (sec>4) { double d=rmsDb(L); lo=std::min(lo,d); hi=std::max(hi,d);} }
    std::printf("  level wandered over %.2f dB peak to peak\n", hi-lo);
    CHECK(hi-lo > 0.02 && hi-lo < 1.5, "drift range odd"); }

  std::printf("5. supply sag (TRIODE, drive 7): a loud burst after silence vs after 2 s of loud signal\n");
  for (double ch : {0.0, 1.0}) {
    kiln::Engine e; e.prepare(fs,512,2); kiln::Params p; p.style=3; p.drive=7; p.character=ch; p.serial=7; e.setParams(p); e.reset();
    std::vector<float> L(fs*3), R(fs*3); for (size_t i=0;i<L.size();++i) { double t=i/fs; float env = (t<0.5)?0.0f:0.5f; L[i]=R[i]=env*std::sin(2*M_PI*110*t); }
    for (size_t s=0;s<L.size();s+=512){ float* io[2]={L.data()+s,R.data()+s}; e.process(io,2,(int)std::min<size_t>(512,L.size()-s)); }
    auto seg=[&](double a,double b){ double s=0; for(size_t i=a*fs;i<b*fs;++i) s+=L[i]*L[i]; return 10*std::log10(s/((b-a)*fs)); };
    std::printf("  CHARACTER %3.0f%%: first 10 ms %6.2f dB, after 2 s %6.2f dB  (drop %.2f dB)\n", ch*100, seg(0.5,0.51), seg(2.5,2.6), seg(0.5,0.51)-seg(2.5,2.6));
  }

  std::printf("6. stability: random settings, all sample rates, CHARACTER sweeps\n");
  { bool ok=true; double pk=0;
    for (double sr : {44100.0, 96000.0, 192000.0}) for (int os=0; os<4; ++os) {
      kiln::Engine e; e.prepare(sr,256,os); std::uniform_real_distribution<double> U(0,1);
      for (int it=0; it<80; ++it) { kiln::Params p; p.style=it%5; p.drive=10*U(rng); p.slam=U(rng)>0.7; p.character=U(rng); p.serial=(uint32_t)(U(rng)*9999); p.mainsHz=U(rng)>0.5?50:60; p.tone=2*U(rng)-1; e.setParams(p);
        std::vector<float> l(256), r(256); for(int i=0;i<256;++i){l[i]=u(rng);r[i]=u(rng);} float* io[2]={l.data(),r.data()}; e.process(io,2,256);
        for(int i=0;i<256;++i){ ok&=std::isfinite(l[i])&&std::isfinite(r[i]); pk=std::max(pk,(double)std::abs(l[i])); } } }
    std::printf("  finite %s, peak %.2f\n", ok?"yes":"NO", pk); CHECK(ok,"non-finite"); }
  std::printf(fails? "\n%d FAILURE(S)\n" : "\nALL PASSED\n", fails);
  return fails?1:0;
}
