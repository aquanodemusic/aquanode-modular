#pragma once

#include "../../Core/ModuleCore.h"
#include "../../Shared/VintageDSP.h"
#include "../../Shared/NoteValues.h"

// Cross Delay - a stereo / cross delay: two delay lines with
// their own time and (bipolar) feedback; in Cross mode each repeat feeds the
// opposite line, so echoes ping-pong. High and Low Damp filter the repeats,
// Spread narrows the echo image toward the centre. Times glide when changed.
// (7.5.3) Sync: Free (the times in ms) or Tempo (note values 1/48 .. 4/1 with
// the dotted and triplet ones, Shared/NoteValues.h, at the tempo or Tempo In).
// Global. Input: 0 = Audio In. Output: 0 = Audio Out.
class CrossDelayModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pTimeL = 0, pTimeR, pFeedbackL, pFeedbackR, pMode, pHighDamp, pLowDamp, pSpread, pDryWet,
                      pSync, pNoteL, pNoteR };

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        fx.prepare (sr, 20.0);   // (4/1 down to 48 BPM; longer values halve to fit)
    }

    void reset() override { fx.reset(); }

    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override
    {
        float timeL = param (pTimeL), timeR = param (pTimeR);
        if (param (pSync) > 0.5f)
        {
            const double bpm = tempoBpm > 1.0 ? tempoBpm : 120.0, sr = sampleRate > 0.0 ? sampleRate : 48000.0;
            const double maxS = fx.maxDelaySamples();
            timeL = (float) (aquanode::notevalues::delaySamples ((int) std::lround (param (pNoteL)), bpm, sr, maxS) * 1000.0 / sr);
            timeR = (float) (aquanode::notevalues::delaySamples ((int) std::lround (param (pNoteR)), bpm, sr, maxS) * 1000.0 / sr);
        }
        const auto o = fx.process (inputs[0][0], inputs[0][1], timeL, timeR,
                                   param (pFeedbackL) * 0.01f, param (pFeedbackR) * 0.01f,
                                   (int) param (pMode) == 1, param (pHighDamp), param (pLowDamp),
                                   param (pSpread) * 0.01f, 1.0f, param (pDryWet) * 0.01f);
        outputs[0] = { o[0], o[1] };
    }

private:
    vintagedsp::CrossDelay fx;
};
