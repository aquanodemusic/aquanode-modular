// Aquanode Modular - Reflex
#include "Randomizer.h"
#include <cmath>
#include <algorithm>

namespace rfx { namespace randomizer {

enum class Cls { Cont, Disc, Lock };

static Cls classOf(int i) {
  switch (i) {

    case dummy1: case dummy2: case dummy6: case dummy7: case dummy8: case dummy9: case dummy10: case dummy11:
    case dummy12: case dummy14: case dummy15: case dummy16: case dummy17: case dummy18: case dummy19: case dummy20:
    case TGpat2: case OSCage: case AMPvol:
      return Cls::Lock;

    case OSC1: case OSC2: case OSC3: case FLTtp: case OSC1sm: case OSC2sm: case OSC3sm:
    case LFO1trg: case LFO2trg: case LFO3trg: case DLYtme: case ARPsta: case ARPtrg: case ARPmod: case ARPtme:
    case ARPgte: case ARPoct: case GLDst: case PBrng: case Voices: case TGspd: case TGpat: case TGstr:
    case TGstat: case DLYsta: case DLYmod: case REVsta: case OSCtrg: case FATvcs: case dummy13:
      return Cls::Disc;
    default:
      return Cls::Cont;
  }
}

static bool mutateLocked(int i) {
  switch (i) {
    case OSC1sm: case OSC2sm: case OSC3sm: case EG2Ptc: case EGDet: case LFO1De: case LFO2De: case LFO3De:
    case VIBspd: case VIBdpt: case PBrng: case GLDst: case GLDspd: case Voices: case dummy13:
    case ARPsta: case ARPmod: case ARPtme: case ARPoct: case ARPtrg: case TGstat: case TGspd: case DLYtme:
    case AMPvol: case OSCtrg:
      return true;
    default:
      return classOf(i) == Cls::Lock;
  }
}

static float uni(std::mt19937& r) { return std::uniform_real_distribution<float>(0.f, 1.f)(r); }
static float gauss(std::mt19937& r) { return std::normal_distribution<float>(0.f, 1.f)(r); }
static int pick(std::mt19937& r, int n) { return std::uniform_int_distribution<int>(0, std::max(0, n - 1))(r); }
static float clamp01(float v) { return std::min(1.f, std::max(0.f, v)); }
static bool chance(std::mt19937& r, float p) { return uni(r) < p; }

static float waveV(int w) { return ((float)w + 0.5f) / 32.f; }
static float semisV(int st) { return ((float)st + 36.f + 0.5f) / 72.f; }
static float cutV(float hz) { return std::sqrt(std::min(22050.f, std::max(20.f, hz)) / 22050.f); }
static float msV(float ms) { return std::cbrt(std::min(4000.f, std::max(0.f, ms)) / 4000.f); }
static float lfoV(float hz) { return std::cbrt(std::min(60.f, std::max(0.f, hz)) / 60.f); }
static float filterV(int t) { return ((float)t + 0.5f) / 13.f; }
static float signedV(float x) { return clamp01(0.5f + 0.5f * x); }
static float voicesV(int n) { return ((float)n - 1.f + 0.5f) / 32.f; }
static float rateV(int idx) { return (float)idx / 20.f; }

static const int kClassic[] = { 3, 3, 1, 11, 22, 10, 2 };
static const int kRich[] = { 16, 17, 18, 15, 24, 25, 6, 7, 8, 12, 13, 14, 19, 20, 9 };
static const int kSoft[] = { 10, 22, 23, 1, 11 };
static const int kNoise[] = { 29, 30, 31, 28 };

template <size_t N> static int from(std::mt19937& r, const int (&a)[N]) { return a[(size_t)pick(r, (int)N)]; }

struct Ctx {
  std::mt19937& r; float var;
  float around(float c, float spread) { return clamp01(c + (uni(r) * 2.f - 1.f) * spread * (0.35f + 0.65f * var)); }
  float in(float a, float b) { const float m = 0.5f * (a + b), h = 0.5f * (b - a); return clamp01(m + (uni(r) * 2.f - 1.f) * h * (0.4f + 0.6f * var)); }
};

static void baseOscs(Patch& p, Ctx& c, int w1, int w2, int w3, int st2, int st3) {
  p[OSC1] = waveV(w1); p[OSC2] = w2 >= 0 ? waveV(w2) : 0.f; p[OSC3] = w3 >= 0 ? waveV(w3) : 0.f;
  p[OSC1sm] = semisV(0); p[OSC2sm] = semisV(st2); p[OSC3sm] = semisV(st3);
  p[OSC1vl] = c.in(0.7f, 0.9f); p[OSC2vl] = w2 >= 0 ? c.in(0.5f, 0.85f) : 0.f; p[OSC3vl] = w3 >= 0 ? c.in(0.3f, 0.7f) : 0.f;
}

static void amp(Patch& p, Ctx& c, float aMs, float dMs, float s, float rMs) {
  p[Attack] = msV(aMs * (0.6f + 0.8f * uni(c.r))); p[Decay] = msV(dMs * (0.6f + 0.8f * uni(c.r)));
  p[Sustain] = c.around(s, 0.15f); p[Release] = msV(rMs * (0.6f + 0.8f * uni(c.r))); p[EGVol] = 1.f;
}

static void filterEnv(Patch& p, Ctx& c, float amount, float dMs, float s) {
  p[Attack2] = msV(c.in(0.f, 15.f)); p[Decay2] = msV(dMs * (0.6f + 0.8f * uni(c.r)));
  p[Sustain2] = c.around(s, 0.15f); p[Release2] = msV(c.in(80.f, 400.f));
  p[EG2Flt] = signedV(amount * (0.7f + 0.6f * uni(c.r)));
}

static void space(Patch& p, Ctx& c, float delay, float reverb) {
  if (delay > 0.f && chance(c.r, 0.75f)) {
    p[DLYmix] = c.around(delay, 0.1f); p[DLYtme] = (float)pick(c.r, 3) / 26.f + 3.f / 26.f;
    p[DLYfbk] = c.in(0.25f, 0.55f); p[DLYdmp] = c.in(0.2f, 0.6f); p[DLYmod] = (float)pick(c.r, 4) / 3.99f;
  } else p[DLYmix] = 0.f;
  if (reverb > 0.f && chance(c.r, 0.7f)) {
    p[REVmix] = c.around(reverb, 0.08f); p[REVroo] = c.in(0.4f, 0.9f); p[REVdmp] = c.in(0.2f, 0.6f);
    p[REVpdl] = c.in(0.0f, 0.3f); p[REVwdt] = c.in(0.6f, 1.0f);
  } else p[REVmix] = 0.f;
}

static const char* const kCategoryNames[] = { "Lead", "Bass", "Acid", "Arp", "Gate", "Pad", "Synth & Keys", "Atmosphere", "FX", "Drums & Perc" };
static const char* const kCatWord[] = { "LD", "BS", "ACD", "ARP", "GAT", "PAD", "SYN", "ATM", "FX", "DRM" };
constexpr int kNumCategories = 10;

static Patch fromRecipe(int cat, float var, std::mt19937& r) {
  Patch p; initPatch(p.data());
  Ctx c { r, var };
  const bool rich = chance(r, 0.25f + 0.5f * var);
  auto wave = [&](void) { return rich ? from(r, kRich) : from(r, kClassic); };
  switch (cat) {
    case 0: {
      baseOscs(p, c, wave(), wave(), chance(r, 0.5f) ? wave() : -1, chance(r, 0.5f) ? 0 : 12, chance(r, 0.5f) ? -12 : 7);
      p[OSCfat] = c.in(0.15f, 0.6f); p[FATvcs] = (float)pick(r, 6) / 9.f;
      p[FLTtp] = filterV(chance(r, 0.7f) ? 2 : 1); p[FLTf] = cutV(c.in(1500.f, 9000.f)); p[FLTQ] = c.in(0.1f, 0.45f);
      amp(p, c, 5.f, 600.f, 0.85f, 250.f); filterEnv(p, c, 0.35f, 400.f, 0.4f);
      p[GLDst] = chance(r, 0.35f) ? 1.f : 0.f; p[GLDspd] = c.in(0.05f, 0.25f);
      p[VIBspd] = c.in(0.2f, 0.35f); p[VIBdpt] = chance(r, 0.4f) ? c.in(0.05f, 0.2f) : 0.f;
      p[Voices] = voicesV(chance(r, 0.4f) ? 1 : 8);
      space(p, c, 0.25f, 0.15f);
      break;
    }
    case 1: {
      baseOscs(p, c, from(r, kClassic), chance(r, 0.7f) ? from(r, kClassic) : -1, chance(r, 0.4f) ? 10 : -1, chance(r, 0.5f) ? -12 : 0, -12);
      p[OSCfat] = c.in(0.0f, 0.35f);
      p[FLTtp] = filterV(chance(r, 0.6f) ? 2 : 1); p[FLTf] = cutV(c.in(250.f, 1400.f)); p[FLTQ] = c.in(0.05f, 0.4f);
      amp(p, c, 1.f, 400.f, 0.8f, 90.f); filterEnv(p, c, 0.5f, 220.f, 0.15f);
      p[Voices] = voicesV(1); p[GLDst] = chance(r, 0.3f) ? 1.f : 0.f; p[GLDspd] = c.in(0.05f, 0.15f);
      p[AMPdrv] = chance(r, 0.5f) ? c.in(0.1f, 0.4f) : 0.f;
      space(p, c, 0.f, 0.f);
      break;
    }
    case 2: {
      baseOscs(p, c, chance(r, 0.6f) ? 3 : 1, -1, -1, 0, 0);
      p[FLTtp] = filterV(2); p[FLTf] = cutV(c.in(300.f, 1200.f)); p[FLTQ] = c.in(0.6f, 0.85f);
      amp(p, c, 1.f, 300.f, 0.7f, 60.f); filterEnv(p, c, 0.7f, 180.f, 0.0f);
      p[VelCut] = c.in(0.55f, 0.75f); p[Voices] = voicesV(1); p[GLDst] = 1.f; p[GLDspd] = c.in(0.06f, 0.14f);
      p[AMPdrv] = c.in(0.15f, 0.5f);
      space(p, c, 0.2f, 0.f);
      break;
    }
    case 3: {
      baseOscs(p, c, wave(), wave(), -1, chance(r, 0.5f) ? 12 : 7, 0);
      p[FLTtp] = filterV(2); p[FLTf] = cutV(c.in(800.f, 4000.f)); p[FLTQ] = c.in(0.15f, 0.5f);
      amp(p, c, 1.f, 250.f, 0.2f, 150.f); filterEnv(p, c, 0.45f, 200.f, 0.1f);
      p[ARPsta] = 1.f; p[ARPmod] = (float)pick(r, 5) / 4.99f; p[ARPtme] = rateV(pick(r, 3) + 10);
      p[ARPgte] = c.in(0.3f, 0.7f); p[ARPoct] = (float)pick(r, 3) / 3.99f; p[ARPtrg] = 1.f;
      space(p, c, 0.3f, 0.15f);
      break;
    }
    case 4: {
      baseOscs(p, c, 3, 3, chance(r, 0.5f) ? 3 : -1, 0, 12);
      p[OSCfat] = c.in(0.3f, 0.7f); p[FATvcs] = (float)(3 + pick(r, 5)) / 9.f;
      p[FLTtp] = filterV(chance(r, 0.6f) ? 2 : 1); p[FLTf] = cutV(c.in(1500.f, 8000.f)); p[FLTQ] = c.in(0.1f, 0.4f);
      amp(p, c, 10.f, 800.f, 0.9f, 300.f);
      p[TGstat] = 1.f; p[TGspd] = rateV(pick(r, 2) + 10); p[TGcont] = c.in(0.1f, 0.5f); p[TGmix] = 1.f;
      { unsigned m = 0; for (int s = 0; s < 16; ++s) if (chance(r, 0.55f) || (s % 4) == 0) m |= 1u << s; p[TGpat] = (float)(m / 65535.0); }
      space(p, c, 0.25f, 0.2f);
      break;
    }
    case 5: {
      baseOscs(p, c, chance(r, 0.6f) ? 3 : wave(), chance(r, 0.5f) ? from(r, kSoft) : wave(), chance(r, 0.5f) ? from(r, kSoft) : -1,
               chance(r, 0.5f) ? 12 : 7, chance(r, 0.5f) ? -12 : 0);
      p[OSCfat] = c.in(0.3f, 0.75f); p[FATvcs] = (float)(3 + pick(r, 6)) / 9.f;
      p[FLTtp] = filterV(chance(r, 0.7f) ? 2 : 1); p[FLTf] = cutV(c.in(700.f, 4000.f)); p[FLTQ] = c.in(0.05f, 0.35f);
      amp(p, c, 600.f, 1500.f, 0.85f, 1500.f); filterEnv(p, c, 0.25f, 1500.f, 0.5f);
      p[LFO1frq] = lfoV(c.in(0.1f, 0.6f)); p[LFO1Fl] = signedV(c.in(0.05f, 0.25f));
      space(p, c, 0.2f, 0.4f);
      break;
    }
    case 6: {
      baseOscs(p, c, wave(), wave(), -1, chance(r, 0.5f) ? 12 : 0, 0);
      p[OSCfat] = c.in(0.05f, 0.4f);
      p[FLTtp] = filterV(chance(r, 0.6f) ? 2 : 1); p[FLTf] = cutV(c.in(900.f, 5000.f)); p[FLTQ] = c.in(0.05f, 0.35f);
      amp(p, c, 2.f, 700.f, 0.35f, 350.f); filterEnv(p, c, 0.4f, 500.f, 0.25f);
      p[VelCut] = c.in(0.55f, 0.75f); p[VelVol] = c.in(0.55f, 0.75f);
      space(p, c, 0.15f, 0.25f);
      break;
    }
    case 7: {
      baseOscs(p, c, from(r, kRich), from(r, kSoft), chance(r, 0.6f) ? from(r, kNoise) : -1, 7, 12);
      p[OSCfat] = c.in(0.3f, 0.8f); p[FATvcs] = (float)(2 + pick(r, 7)) / 9.f;
      { static const int kAtmosFilters[] = { 2, 6, 7, 8, 1 }; p[FLTtp] = filterV(from(r, kAtmosFilters)); } p[FLTf] = cutV(c.in(500.f, 5000.f)); p[FLTQ] = c.in(0.2f, 0.6f);
      amp(p, c, 1200.f, 2500.f, 0.8f, 2500.f);
      for (int l = 0; l < 3; ++l) { p[(size_t)(LFO1frq + 5 * l)] = lfoV(c.in(0.05f, 1.5f)); p[(size_t)(LFO1Fl + 5 * l)] = signedV(c.in(-0.3f, 0.3f)); p[(size_t)(LFO1PW + 5 * l)] = signedV(c.in(-0.4f, 0.4f)); }
      space(p, c, 0.35f, 0.55f);
      break;
    }
    case 8: {
      baseOscs(p, c, chance(r, 0.5f) ? from(r, kNoise) : from(r, kRich), from(r, kRich), -1, pick(r, 25) - 12, 0);
      p[FLTtp] = filterV(pick(r, 9)); p[FLTf] = cutV(c.in(400.f, 9000.f)); p[FLTQ] = c.in(0.3f, 0.85f);
      amp(p, c, 20.f, 1200.f, 0.5f, 900.f); filterEnv(p, c, chance(r, 0.5f) ? 0.8f : -0.6f, 900.f, 0.2f);
      p[EG2Ptc] = signedV(c.in(-0.5f, 0.5f));
      p[LFO1frq] = lfoV(c.in(2.f, 20.f)); p[LFO1De] = signedV(c.in(-0.3f, 0.3f));
      space(p, c, 0.4f, 0.35f);
      break;
    }
    default: {
      const bool tonal = chance(r, 0.5f);
      baseOscs(p, c, tonal ? from(r, kSoft) : from(r, kNoise), tonal ? -1 : from(r, kNoise), -1, 0, 0);
      p[FLTtp] = filterV(tonal ? 2 : pick(r, 2) * 4 + 2); p[FLTf] = cutV(c.in(tonal ? 400.f : 2000.f, tonal ? 2000.f : 12000.f)); p[FLTQ] = c.in(0.1f, 0.5f);
      amp(p, c, 0.f, tonal ? 220.f : 120.f, 0.f, tonal ? 160.f : 80.f);
      p[EG2Ptc] = signedV(tonal ? c.in(0.15f, 0.45f) : 0.f); p[Decay2] = msV(c.in(20.f, 120.f)); p[Sustain2] = 0.f;
      p[Voices] = voicesV(8);
      space(p, c, 0.f, 0.1f);
      break;
    }
  }

  p[EGDet] = 0.5f; p[OSCtrg] = chance(r, 0.5f) ? 1.f : 0.f;
  return p;
}

static void guard(Patch& p, std::mt19937& r) {
  bool audible = false;
  for (int o = 0; o < 3; ++o)
    if (Map::wave(p[(size_t)(OSC1 + o)]) != 0 && p[(size_t)(OSC1vl + o)] > 0.25f) audible = true;
  if (!audible) {
    p[OSC1] = waveV(from(r, kClassic));
    p[OSC1vl] = std::max(p[OSC1vl], 0.7f);
  }
  p[AMPvol] = std::min(0.95f, std::max(0.3f, p[AMPvol]));
  p[dummy7] = 1.f; p[dummy8] = 1.f;
  if (p[DLYmix] > 0.6f) p[DLYmix] = 0.6f;
  if (p[DLYfbk] > 0.85f) p[DLYfbk] = 0.85f;
  if (p[REVmix] > 0.6f) p[REVmix] = 0.6f;
  if (p[EGVol] < 0.5f && p[Sustain] < 0.05f && p[Decay] < 0.05f) p[EGVol] = 1.f;
}

static const char* adjectives[] = { "Neon", "Liquid", "Silver", "Dusty", "Hollow", "Bright", "Velvet", "Rusty", "Frozen", "Golden",
  "Wired", "Glassy", "Vintage", "Electric", "Lunar", "Solar", "Acid", "Smooth", "Gritty", "Floating", "Deep", "Distant",
  "Hyper", "Dirty", "Crystal", "Analog", "Shiny", "Wobbly", "Rising", "Stormy", "Toxic", "Cosmic", "Soft", "Heavy" };
static const char* nouns[] = { "Pulse", "Signal", "Circuit", "Orbit", "Engine", "Wave", "Comet", "Mirror", "Voltage", "Echo",
  "Ribbon", "Beacon", "Horizon", "Prism", "Rotor", "Spark", "Vector", "Drift", "Machine", "Vapor", "Relay", "Nova",
  "Static", "Saucer", "Phaser", "Cascade", "Sector", "Motion", "Reactor", "Mantra" };

static std::string makeName(std::mt19937& r, const char* prefix) {
  std::string n = prefix;
  n += " "; n += adjectives[pick(r, (int)(sizeof(adjectives) / sizeof(*adjectives)))];
  n += " "; n += nouns[pick(r, (int)(sizeof(nouns) / sizeof(*nouns)))];
  return n;
}

static Patch fromCategory(int cat, float var, std::mt19937& r) {
  Patch p = fromRecipe(cat, var, r);
  guard(p, r);
  return p;
}

static Patch superRandom(std::mt19937& r) {
  Patch p; initPatch(p.data());
  for (int k = 0; k < NumParams; ++k) {
    if (classOf(k) == Cls::Lock) continue;
    p[(size_t)k] = uni(r);
  }
  for (int o = 0; o < 3; ++o) p[(size_t)(OSC1 + o)] = uni(r) < 0.25f && o > 0 ? 0.f : waveV(1 + pick(r, 31));
  for (int o = 0; o < 3; ++o) p[(size_t)(OSC1sm + o)] = semisV((pick(r, 3) - 1) * 12);
  p[PBrng] = 2.f / 24; p[Voices] = 15.5f / 32; p[dummy13] = 0.f;
  p[Attack] *= 0.6f; p[Release] *= 0.7f; p[Attack2] *= 0.7f;
  p[ARPsta] = uni(r) < 0.2f ? 1.f : 0.f; p[TGstat] = uni(r) < 0.25f ? 1.f : 0.f; p[GLDst] = uni(r) < 0.15f ? 1.f : 0.f;
  p[DLYmix] *= 0.5f; p[REVmix] *= 0.5f; p[AMPdrv] *= 0.7f; p[EGVol] = 0.75f + 0.25f * uni(r);
  p[LFO1De] = p[LFO2De] = p[LFO3De] = 0.5f + (uni(r) - 0.5f) * 0.3f;
  p[EG2Ptc] = 0.5f + (uni(r) - 0.5f) * 0.2f;
  guard(p, r);
  return p;
}

static Patch mutate(const Patch& cur, float var, std::mt19937& r) {
  Patch p = cur;
  const float amt = 0.05f + 0.95f * var;
  for (int k = 0; k < NumParams; ++k) {
    if (mutateLocked(k)) continue;
    if (classOf(k) == Cls::Cont) p[(size_t)k] = clamp01(cur[(size_t)k] + gauss(r) * amt * 0.08f);
  }

  for (int o = 0; o < 3; ++o)
    if (Map::wave(cur[(size_t)(OSC1 + o)]) != 0 && uni(r) < 0.15f * amt)
      p[(size_t)(OSC1 + o)] = waveV(chance(r, 0.5f) ? from(r, kClassic) : from(r, kRich));
  if (uni(r) < 0.1f * amt) p[FLTtp] = filterV(pick(r, 13));
  if (Map::onOff(cur[TGstat])) {
    unsigned m = Map::tgPattern(cur[TGpat]);
    for (int s = 0; s < 16; ++s) if (uni(r) < 0.12f * amt) m ^= 1u << s;
    p[TGpat] = (float)(m / 65535.0);
  }
  guard(p, r);
  p[AMPvol] = cur[AMPvol];
  return p;
}

static Patch blend(std::mt19937& r) {
  const Patch a = fromRecipe(pick(r, kNumCategories), 0.5f, r), b = fromRecipe(pick(r, kNumCategories), 0.5f, r);
  const float w = 0.3f + 0.4f * uni(r);
  Patch p = a;
  for (int k = 0; k < NumParams; ++k) {
    const float x = a[(size_t)k], y = b[(size_t)k];
    switch (classOf(k)) {
      case Cls::Lock: break;
      case Cls::Cont: p[(size_t)k] = x + w * (y - x); break;
      case Cls::Disc: p[(size_t)k] = uni(r) < w ? y : x; break;
    }
  }
  guard(p, r);
  return p;
}

const std::vector<MenuEntry>& menu() {
  static const std::vector<MenuEntry> m = [] {
    std::vector<MenuEntry> v;
    for (int c = 0; c < kNumCategories; ++c) v.push_back({ kCategoryNames[c], Kind::Category, c, c == 0 ? "Common Preset Type" : "" });
    v.push_back({ "Anything", Kind::Anything, -1, "Surprise" });
    v.push_back({ "Super Random", Kind::SuperRandom, -1, "" });
    v.push_back({ "Mutate current", Kind::Mutate, -1, "Variations" });
    v.push_back({ "Blend two new sounds", Kind::Blend, -1, "" });
    return v;
  }();
  return m;
}

Patch generate(int menuIndex, const Patch& current, float variation, std::mt19937& rng, std::string& name) {
  const auto& m = menu();
  menuIndex = std::min((int)m.size() - 1, std::max(0, menuIndex));
  variation = std::min(1.f, std::max(0.f, variation));
  const auto& e = m[(size_t)menuIndex];
  switch (e.kind) {
    case Kind::Category: name = makeName(rng, kCatWord[e.category]); return fromCategory(e.category, variation, rng);
    case Kind::Anything: { const int c = pick(rng, kNumCategories); name = makeName(rng, kCatWord[c]); return fromCategory(c, variation, rng); }
    case Kind::SuperRandom: name = makeName(rng, "RND"); return superRandom(rng);
    case Kind::Mutate: name.clear(); return mutate(current, variation, rng);
    case Kind::Blend: name = makeName(rng, "MIX"); return blend(rng);
  }
  return current;
}

} }
