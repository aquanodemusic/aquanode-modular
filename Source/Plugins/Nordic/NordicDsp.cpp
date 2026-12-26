#include "NordicDsp.h"
#include "NordicMore.h"
#include "NordicFx.h"
#include "NordicSources.h"
#include "NordicControl.h"
#include "NordicManual.h"

#include <map>
#include <mutex>

namespace nordic
{
std::shared_ptr<const PitchTables> PitchTables::forRate (double fs)
{
    static std::mutex lock;
    static std::map<int, std::weak_ptr<const PitchTables>> made;
    const std::lock_guard<std::mutex> guard (lock);
    auto& slot = made[(int) (fs + 0.5)];
    auto t = slot.lock();
    if (t == nullptr)
        slot = t = std::make_shared<const PitchTables> (fs);
    return t;
}

// the numbers are the ones a patch file names its modules by
std::unique_ptr<Core> create (int type)
{
    switch (type)
    {
        case 97:  return std::make_unique<OscA>();
        case 7:   return std::make_unique<OscB>();
        case 9:   return std::make_unique<OscC>();
        case 96:  return std::make_unique<OscD>();
        case 163: return std::make_unique<OscShp> (true);
        case 8:   return std::make_unique<OscShp> (false);
        case 27:  return std::make_unique<OscMaster>();
        case 183: return std::make_unique<OscPM>();
        case 164: return std::make_unique<OscDual>();
        case 31:  return std::make_unique<Noise>();

        case 87:  return std::make_unique<FltLP>();
        case 134: return std::make_unique<FltHP>();
        case 51:  return std::make_unique<FltNordic>();
        case 92:  return std::make_unique<FltClassic>();
        case 49:  return std::make_unique<FltMulti>();
        case 54:  return std::make_unique<FltStatic>();

        case 103: return std::make_unique<Eq> (Eq::Peak);
        case 32:  return std::make_unique<Eq> (Eq::Two);
        case 33:  return std::make_unique<Eq> (Eq::Three);
        case 125: return std::make_unique<WahWah>();
        case 102: return std::make_unique<FltPhase>();
        case 162: return std::make_unique<FltComb>();
        case 45:  return std::make_unique<FltVoice>();
        case 62:  return std::make_unique<Overdrive>();

        case 61:  return std::make_unique<Shaper> (Shaper::Clip);
        case 28:  return std::make_unique<Shaper> (Shaper::Saturate);
        case 34:  return std::make_unique<Shaper> (Shaper::Exp);
        case 74:  return std::make_unique<Shaper> (Shaper::Wrap);
        case 83:  return std::make_unique<Shaper> (Shaper::Static);
        case 82:  return std::make_unique<Shaper> (Shaper::Rect);

        case 20:  return std::make_unique<Env> (Env::ADSR);
        case 55:  return std::make_unique<Env> (Env::D);
        case 41:  return std::make_unique<Env> (Env::H);
        case 46:  return std::make_unique<Env> (Env::AHD);
        case 26:  return std::make_unique<Lfo> (false);
        case 24:  return std::make_unique<Lfo> (true);

        case 184: return std::make_unique<Mixer> (Mixer::M1_1A);
        case 185: return std::make_unique<Mixer> (Mixer::M1_1S);
        case 194: return std::make_unique<Mixer> (Mixer::M2_1A);
        case 66:  return std::make_unique<Mixer> (Mixer::M2_1B);
        case 193: return std::make_unique<Mixer> (Mixer::M4_1A);
        case 19:  return std::make_unique<Mixer> (Mixer::M4_1B);
        case 123: return std::make_unique<Mixer> (Mixer::M4_1C);
        case 116: return std::make_unique<Mixer> (Mixer::M8_1A);
        case 40:  return std::make_unique<Mixer> (Mixer::M8_1B);
        case 47:  return std::make_unique<Mixer> (Mixer::Pan);
        case 18:  return std::make_unique<Mixer> (Mixer::XFade);

        case 43:  return std::make_unique<Level> (Level::Constant);
        case 112: return std::make_unique<Level> (Level::Add);
        case 81:  return std::make_unique<Level> (Level::Amp);
        case 44:  return std::make_unique<Level> (Level::Mult);
        case 157: return std::make_unique<Level> (Level::Conv);
        case 117: return std::make_unique<Level> (Level::Mod);
        case 195: return std::make_unique<Level> (Level::ModAmt);
        case 128: return std::make_unique<Level> (Level::MinMax);
        case 106: return std::make_unique<OscNoise>();
        case 29:  return std::make_unique<MetNoise>();
        case 196: return std::make_unique<OscPerc>();
        case 58:  return std::make_unique<DrumSynth>();
        case 13:  return std::make_unique<OscString>();

        case 172: return std::make_unique<Delays> (Delays::SingleA);
        case 173: return std::make_unique<Delays> (Delays::SingleB);
        case 174: return std::make_unique<Delays> (Delays::Dual);
        case 175: return std::make_unique<Delays> (Delays::Quad);
        case 181: return std::make_unique<Delays> (Delays::Eight);
        case 176: return std::make_unique<Delays> (Delays::A);
        case 177: return std::make_unique<Delays> (Delays::B);
        case 182: return std::make_unique<Delays> (Delays::Stereo);
        case 179: return std::make_unique<ShiftReg> (false);
        case 178: return std::make_unique<ShiftReg> (true);

        case 94:  return std::make_unique<Chorus>();
        case 192: return std::make_unique<Phaser>();
        case 89:  return std::make_unique<Flanger>();
        case 118: return std::make_unique<Digitizer>();
        case 98:  return std::make_unique<FreqShift>();
        case 167: return std::make_unique<PShift> (false);
        case 63:  return std::make_unique<PShift> (true);
        case 12:  return std::make_unique<Reverb>();
        case 150: return std::make_unique<Compressor>();

        case 64:  return std::make_unique<Logic> (Logic::Gate);
        case 5:   return std::make_unique<Logic> (Logic::Invert);
        case 91:  return std::make_unique<Logic> (Logic::FlipFlop);
        case 69:  return std::make_unique<Logic> (Logic::ClkDiv);
        case 38:  return std::make_unique<Logic> (Logic::Pulse);
        case 42:  return std::make_unique<Logic> (Logic::Delay);
        case 86:  return std::make_unique<Logic> (Logic::Count8);
        case 130: return std::make_unique<Logic> (Logic::CountBin);
        case 131: return std::make_unique<Logic> (Logic::ToBits);
        case 132: return std::make_unique<Logic> (Logic::FromBits);
        case 59:  return std::make_unique<Logic> (Logic::CompLev);
        case 159: return std::make_unique<Logic> (Logic::CompSig);

        case 36: case 76:  return std::make_unique<Switch> (Switch::OnOff);
        case 187: case 100: return std::make_unique<Switch> (Switch::Two1);
        case 79:  return std::make_unique<Switch> (Switch::Four1);
        case 15:  return std::make_unique<Switch> (Switch::Eight1);
        case 186: case 90: return std::make_unique<Switch> (Switch::One2);
        case 88:  return std::make_unique<Switch> (Switch::One4);
        case 78:  return std::make_unique<Switch> (Switch::One8);
        case 105: return std::make_unique<Switch> (Switch::Val21);
        case 17:  return std::make_unique<Switch> (Switch::Val12);
        case 85:  return std::make_unique<Switch> (Switch::Window);
        case 124: return std::make_unique<Switch> (Switch::Mux81);
        case 21:  return std::make_unique<Switch> (Switch::Mux18);
        case 60:  return std::make_unique<Switch> (Switch::Mux81X);
        case 53:  return std::make_unique<Switch> (Switch::SampleHold);
        case 139: return std::make_unique<Switch> (Switch::TrackHold);

        case 144: return std::make_unique<Sequencer> (Sequencer::Event);
        case 145: return std::make_unique<Sequencer> (Sequencer::Val);
        case 146: return std::make_unique<Sequencer> (Sequencer::Lev);
        case 121: return std::make_unique<Sequencer> (Sequencer::Note);
        case 154: return std::make_unique<Sequencer> (Sequencer::Ctr);

        case 75:  return std::make_unique<Quantiser> (Quantiser::Notes);
        case 152: return std::make_unique<Quantiser> (Quantiser::Keys);
        case 22:  return std::make_unique<Quantiser> (Quantiser::Partials);
        case 72:  return std::make_unique<Quantiser> (Quantiser::Scale);
        case 158: return std::make_unique<Glide>();
        case 198: return std::make_unique<Tracker> (true);
        case 160: return std::make_unique<Tracker> (false);
        case 115: return std::make_unique<LevScaler>();

        case 1:   return std::make_unique<Keys> (Keys::Keyboard);
        case 199: return std::make_unique<Keys> (Keys::Mono);
        case 156: return std::make_unique<Keys> (Keys::Detect);
        case 197: return std::make_unique<Keys> (Keys::Status);

        case 200: return std::make_unique<Random> (Random::A);
        case 202: return std::make_unique<Random> (Random::B);
        case 204: return std::make_unique<Random> (Random::ClkA);
        case 206: return std::make_unique<Random> (Random::ClkB);
        case 205: return std::make_unique<Random> (Random::Trig);
        case 208: return std::make_unique<Random> (Random::Pattern);

        case 190: return std::make_unique<LfoMore> (true);
        case 25:  return std::make_unique<LfoMore> (false);
        case 68:  return std::make_unique<ClkGen>();

        case 84:  return std::make_unique<Stages> (Stages::ADR);
        case 119: return std::make_unique<Stages> (Stages::ADDSR);
        case 52:  return std::make_unique<Stages> (Stages::Multi);
        case 169: return std::make_unique<Stages> (Stages::ModAHD);
        case 23:  return std::make_unique<Stages> (Stages::ModADSR);

        case 71:  return std::make_unique<Follower> (false);
        case 189: return std::make_unique<Follower> (true);
        case 140: return std::make_unique<MixMore> (MixMore::FourS);
        case 161: return std::make_unique<MixMore> (MixMore::Fader);
        case 48:  return std::make_unique<MixMore> (MixMore::StereoSix);
        case 113: return std::make_unique<MixMore> (MixMore::Fade12);
        case 114: return std::make_unique<MixMore> (MixMore::Fade21);
        case 188: case 50: return std::make_unique<MixMore> (MixMore::ConstSw);
        case 4:   return std::make_unique<TwoOut>();
        case 127: return std::make_unique<FxIn>();
        case 30:  return std::make_unique<Device>();
        case 180: return std::make_unique<Operator>();
        case 165: return std::make_unique<DxRouter>();
        case 108: return std::make_unique<Vocoder>();
        case 170: return std::make_unique<FromOutside> (2);
        case 171: return std::make_unique<FromOutside> (4);
        case 3:   return std::make_unique<FourOut>();
        case 1000: return std::make_unique<Patchwork>();
        case 1001: case 1002: case 1003: return std::make_unique<Counter>();
        case 1004: return std::make_unique<MorphDials>();
        default:  return nullptr;
    }
}
} // namespace nordic
