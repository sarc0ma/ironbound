#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
    inline float dbToGain (float dB) { return std::pow (10.0f, dB / 20.0f); }
    inline float knobDb (float v, float range) { return (v - 5.0f) / 5.0f * range; } // 0..10 knob, 5 = flat
    inline float mapR (float v, float inLo, float inHi, float outLo, float outHi)
    {
        return outLo + (v - inLo) / (inHi - inLo) * (outHi - outLo);
    }

    constexpr int maxIRSeconds = 1;   // longer impulse responses are cut here (guitar cabs are 20-500 ms): saves a lot of CPU
}

IronboundAudioProcessor::IronboundAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::mono(),   true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    irLoaded[0] = false;
    irLoaded[1] = false;

    auto ref = [this] (const char* id)
    {
        auto* r = apvts.getRawParameterValue (id);
        jassert (r != nullptr);   // a typo in a parameter ID would show up here in debug builds
        return r;
    };

    par.input = ref ("input");           par.gateOn = ref ("gateOn");         par.gateThresh = ref ("gateThresh");
    par.gateRelease = ref ("gateRelease"); par.boostOn = ref ("boostOn");     par.tight = ref ("tight");
    par.boostDrive = ref ("boostDrive"); par.boostTone = ref ("boostTone");   par.boostLevel = ref ("boostLevel");
    par.lead = ref ("lead");             par.gain = ref ("gain");             par.leadGain = ref ("leadGain");
    par.leadVol = ref ("leadVol");       par.bass = ref ("bass");             par.mid = ref ("mid");
    par.treble = ref ("treble");         par.depth = ref ("depth");           par.presence = ref ("presence");
    par.cabOn = ref ("cabOn");           par.irALevel = ref ("irALevel");     par.irALoCut = ref ("irALoCut");
    par.irBLevel = ref ("irBLevel");     par.irBLoCut = ref ("irBLoCut");     par.irBlend = ref ("irBlend");
    par.irBInvert = ref ("irBInvert");   par.loCut = ref ("loCut");           par.hiCut = ref ("hiCut");
    par.output = ref ("output");
}

juce::AudioProcessorValueTreeState::ParameterLayout IronboundAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto addF = [&] (const char* id, const char* name, NormalisableRange<float> range, float def, const char* label)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
                                                           AudioParameterFloatAttributes().withLabel (label)));
    };
    auto addB = [&] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto knob = NormalisableRange<float> (0.0f, 10.0f, 0.01f);

    addF ("input",       "Input",        { -24.0f, 24.0f, 0.1f }, 0.0f, "dB");

    addB ("gateOn",      "Gate",         true);
    addF ("gateThresh",  "Gate Thresh",  { -90.0f, -20.0f, 0.1f }, -55.0f, "dB");
    NormalisableRange<float> rel (5.0f, 300.0f, 1.0f); rel.setSkewForCentre (60.0f);
    addF ("gateRelease", "Gate Release", rel, 60.0f, "ms");

    addB ("boostOn",     "Boost",        true);
    addF ("tight",       "Tight",        knob, 6.0f, "");
    addF ("boostDrive",  "Boost Drive",  knob, 1.0f, "");
    addF ("boostTone",   "Boost Tone",   knob, 6.0f, "");
    addF ("boostLevel",  "Boost Level",  knob, 8.0f, "");

    addB ("lead",        "Lead Channel", false);
    addF ("gain",        "Rhythm Gain",  knob, 6.5f, "");
    addF ("leadGain",    "Lead Gain",    knob, 7.0f, "");
    addF ("leadVol",     "Lead Volume",  { -12.0f, 12.0f, 0.1f }, 2.0f, "dB");
    addF ("bass",        "Bass",         knob, 5.0f, "");
    addF ("mid",         "Mid",          knob, 6.5f, "");
    addF ("treble",      "Treble",       knob, 6.0f, "");
    addF ("depth",       "Depth",        knob, 4.5f, "");
    addF ("presence",    "Presence",     knob, 6.0f, "");

    addB ("cabOn",       "Cab/IR",       true);
    NormalisableRange<float> irLo (20.0f, 300.0f, 1.0f); irLo.setSkewForCentre (80.0f);
    addF ("irALevel",    "IR A Level",   { -24.0f, 6.0f, 0.1f }, 0.0f, "dB");
    addF ("irALoCut",    "IR A Lo Cut",  irLo, 20.0f, "Hz");
    addF ("irBLevel",    "IR B Level",   { -24.0f, 6.0f, 0.1f }, 0.0f, "dB");
    addF ("irBLoCut",    "IR B Lo Cut",  irLo, 20.0f, "Hz");
    addF ("irBlend",     "IR Blend A/B", { 0.0f, 100.0f, 0.1f }, 50.0f, "%");
    addB ("irBInvert",   "IR B Invert",  false);

    NormalisableRange<float> lo (20.0f, 300.0f, 1.0f);    lo.setSkewForCentre (80.0f);
    NormalisableRange<float> hi (3000.0f, 20000.0f, 1.0f); hi.setSkewForCentre (8000.0f);
    addF ("loCut",       "Lo Cut",       lo, 80.0f,   "Hz");
    addF ("hiCut",       "Hi Cut",       hi, 9000.0f, "Hz");
    addF ("output",      "Output",       { -36.0f, 12.0f, 0.1f }, -6.0f, "dB");

    return layout;
}

const std::vector<IronboundAudioProcessor::Preset>& IronboundAudioProcessor::getPresets()
{
    static const std::vector<Preset> presets
    {
        { "Thrash Rhythm", { { "gateOn", 1 }, { "gateThresh", -55 }, { "gateRelease", 60 },
                             { "boostOn", 1 }, { "tight", 6 }, { "boostDrive", 1 }, { "boostTone", 6 }, { "boostLevel", 8 },
                             { "lead", 0 }, { "gain", 6.5f }, { "bass", 5 }, { "mid", 6.5f }, { "treble", 6 },
                             { "depth", 4.5f }, { "presence", 6 }, { "loCut", 80 }, { "hiCut", 9000 } } },

        { "Modern Chug",   { { "gateOn", 1 }, { "gateThresh", -50 }, { "gateRelease", 40 },
                             { "boostOn", 1 }, { "tight", 7 }, { "boostDrive", 0.5f }, { "boostTone", 6.5f }, { "boostLevel", 9 },
                             { "lead", 0 }, { "gain", 7 }, { "bass", 5.5f }, { "mid", 5.5f }, { "treble", 6.5f },
                             { "depth", 6 }, { "presence", 6.5f }, { "loCut", 90 }, { "hiCut", 8500 } } },

        { "Singing Lead",  { { "gateOn", 1 }, { "gateThresh", -65 }, { "gateRelease", 150 },
                             { "boostOn", 1 }, { "tight", 4 }, { "boostDrive", 2 }, { "boostTone", 5 }, { "boostLevel", 7 },
                             { "lead", 1 }, { "leadGain", 7.5f }, { "leadVol", 2 }, { "bass", 5 }, { "mid", 7 }, { "treble", 5.5f },
                             { "depth", 4 }, { "presence", 5 }, { "loCut", 80 }, { "hiCut", 7500 } } },

        { "Old-School Crunch", { { "gateOn", 1 }, { "gateThresh", -60 }, { "gateRelease", 80 },
                             { "boostOn", 0 }, { "lead", 0 }, { "gain", 4.5f }, { "bass", 5.5f }, { "mid", 6 }, { "treble", 6.5f },
                             { "depth", 3 }, { "presence", 6.5f }, { "loCut", 70 }, { "hiCut", 9500 } } },

        { "Djent Tight",   { { "gateOn", 1 }, { "gateThresh", -45 }, { "gateRelease", 20 },
                             { "boostOn", 1 }, { "tight", 8.5f }, { "boostDrive", 0 }, { "boostTone", 7 }, { "boostLevel", 10 },
                             { "lead", 0 }, { "gain", 6 }, { "bass", 4.5f }, { "mid", 6 }, { "treble", 6.5f },
                             { "depth", 5 }, { "presence", 7 }, { "loCut", 100 }, { "hiCut", 8500 } } },
    };
    return presets;
}

void IronboundAudioProcessor::applyPreset (int index)
{
    const auto& presets = getPresets();
    if (! juce::isPositiveAndBelow (index, (int) presets.size()))
        return;

    for (const auto& [id, value] : presets[(size_t) index].values)
    {
        if (auto* param = apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
    }
}

bool IronboundAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool inOk  = in  == juce::AudioChannelSet::mono() || in  == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk;
}

void IronboundAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    const int maxBlock = juce::jmax (1, samplesPerBlock);

    // Oversampling adapts to the host sample rate so the internal rate stays around 176-192 kHz:
    // 44.1/48 kHz -> 4x, 88.2/96 kHz -> 2x, 176.4 kHz and above -> off. Higher host rates already
    // push aliasing out of the audible band, so there's no point burning CPU on it.
    osStages = sr < 70000.0 ? 2 : (sr < 150000.0 ? 1 : 0);

    if (osStages > 0)
    {
        os = std::make_unique<juce::dsp::Oversampling<float>> (
            1, (size_t) osStages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) maxBlock);
        osRate = sr * (double) os->getOversamplingFactor();
        setLatencySamples ((int) std::round (os->getLatencyInSamples()));
    }
    else
    {
        os.reset();
        osRate = sr;
        setLatencySamples (0);
    }

    mono.setSize (1, maxBlock);
    monoB.setSize (1, maxBlock);
    gateGainBuf.assign ((size_t) maxBlock, 1.0f);

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 1 };
    conv[0].prepare (spec);
    conv[1].prepare (spec);

    // Gate timings
    const float fsr = (float) sr;
    detAtk      = std::exp (-1.0f / (0.0002f * fsr));
    detRel      = std::exp (-1.0f / (0.015f  * fsr));
    gateAtkCoef = std::exp (-1.0f / (0.0005f * fsr));
    holdSamples = (int) (0.010 * sr);
    gateEnv = 0.0f; gateGainState = 1.0f; gateHold = 0; gateIsOpen = true;

    inGain.reset (sr, 0.02);
    outGain.reset (sr, 0.02);
    blendSm.reset (sr, 0.03);
    inGain.setCurrentAndTargetValue (dbToGain (par.input->load()));
    outGain.setCurrentAndTargetValue (dbToGain (par.output->load()));
    blendSm.setCurrentAndTargetValue (par.irBlend->load() * 0.01f);

    rhythmAmp.prepare (osRate, false);
    leadAmp.prepare (osRate, true);
    chMix = par.lead->load() > 0.5f ? 1.0f : 0.0f;
    leadVolCur = dbToGain (par.leadVol->load());

    // Fixed filters
    bMid.peak (osRate, 720.0, 0.7, 4.0);

    // Built-in cab voicing (closed-back 4x12-ish curve)
    cHp.highPass (sr, 80.0, 0.707);
    cPeak.peak   (sr, 2500.0, 1.4, 3.0);
    cNotch.peak  (sr, 6000.0, 2.0, -6.0);
    cLp1.lowPass (sr, 5000.0, 0.707);
    cLp2.lowPass (sr, 6500.0, 0.6);

    resetFilters();
    filtersDirty = true;
    updateFilters();
    prepared = true;
}

void IronboundAudioProcessor::reset()
{
    resetFilters();
    if (os != nullptr)
        os->reset();
    if (prepared)
    {
        conv[0].reset();
        conv[1].reset();
    }
    gateEnv = 0.0f; gateGainState = 1.0f; gateHold = 0; gateIsOpen = true;
}

void IronboundAudioProcessor::resetFilters()
{
    for (auto* f : { &bTight, &bMid, &bTone, &tBass, &tMid, &tTreble, &pDepth, &pPresence,
                     &cHp, &cPeak, &cNotch, &cLp1, &cLp2, &irALo, &irBLo, &loCut, &hiCut })
        f->reset();
    rhythmAmp.reset();
    leadAmp.reset();
}

void IronboundAudioProcessor::updateFilters()
{
    // Coefficients involve sin/cos/pow, so only recompute the ones whose knob actually changed.
    const bool force = filtersDirty;
    filtersDirty = false;

    const float tight = par.tight->load();
    if (force || tight != last.tight)
    {
        last.tight = tight;
        bTight.highPass (osRate, mapR (tight, 0.0f, 10.0f, 80.0f, 700.0f), 0.707);
    }

    const float boostTone = par.boostTone->load();
    if (force || boostTone != last.boostTone)
    {
        last.boostTone = boostTone;
        bTone.lowPass (osRate, mapR (boostTone, 0.0f, 10.0f, 1500.0f, 8000.0f), 0.707);
    }

    const float bass = par.bass->load();
    if (force || bass != last.bass)
    {
        last.bass = bass;
        tBass.lowShelf (sr, 120.0, 0.707, knobDb (bass, 10.0f));
    }

    const float mid = par.mid->load();
    if (force || mid != last.mid)
    {
        last.mid = mid;
        tMid.peak (sr, 750.0, 0.8, knobDb (mid, 10.0f));
    }

    const float treble = par.treble->load();
    if (force || treble != last.treble)
    {
        last.treble = treble;
        tTreble.highShelf (sr, 2800.0, 0.707, knobDb (treble, 10.0f));
    }

    const float depth = par.depth->load();
    if (force || depth != last.depth)
    {
        last.depth = depth;
        pDepth.peak (sr, 90.0, 1.1, depth * 0.9f);
    }

    const float presence = par.presence->load();
    if (force || presence != last.presence)
    {
        last.presence = presence;
        pPresence.highShelf (sr, 4500.0, 0.707, knobDb (presence, 8.0f));
    }

    const float irALoCut = par.irALoCut->load();
    if (force || irALoCut != last.irALo)
    {
        last.irALo = irALoCut;
        irALo.highPass (sr, irALoCut, 0.707);
    }

    const float irBLoCut = par.irBLoCut->load();
    if (force || irBLoCut != last.irBLo)
    {
        last.irBLo = irBLoCut;
        irBLo.highPass (sr, irBLoCut, 0.707);
    }

    const float lo = par.loCut->load();
    if (force || lo != last.loCut)
    {
        last.loCut = lo;
        loCut.highPass (sr, lo, 0.707);
    }

    const float hi = par.hiCut->load();
    if (force || hi != last.hiCut)
    {
        last.hiCut = hi;
        hiCut.lowPass (sr, hi, 0.707);
    }
}

// Boost -> rhythm / lead preamp, at the oversampled rate. Channel switching crossfades over 30 ms.
void IronboundAudioProcessor::runAmp (float* x, size_t num, const AmpCtl& a) noexcept
{
    float mix = chMix, lv = leadVolCur;   // local copies: keeps the hot loops free of memory round-trips

    auto boostStage = [this, &a] (float v) noexcept
    {
        if (! a.boostOn)
            return v;
        float b = bTight.process (v);
        b = bMid.process (b);
        b = fastTanh (b * a.bDrive);
        b = bTone.process (b);
        return b * a.bLevel;
    };

    if (mix <= 0.0f && a.chTarget <= 0.0f)            // steady state: rhythm channel only
    {
        for (size_t j = 0; j < num; ++j)
            x[j] = rhythmAmp.process (boostStage (x[j]), a.g1R, a.g2R);
        lv = a.leadVolTarget;
    }
    else if (mix >= 1.0f && a.chTarget >= 1.0f)       // steady state: lead channel only
    {
        for (size_t j = 0; j < num; ++j)
        {
            lv += (a.leadVolTarget - lv) * 0.0005f;
            x[j] = leadAmp.process (boostStage (x[j]), a.g1L, a.g2L) * lv;
        }
    }
    else                                              // switching channels: run both and crossfade
    {
        if (mix <= 0.0f)      leadAmp.reset();        // the idle channel starts from a clean state
        else if (mix >= 1.0f) rhythmAmp.reset();

        for (size_t j = 0; j < num; ++j)
        {
            const float v = boostStage (x[j]);

            if (mix < a.chTarget)      mix = std::min (a.chTarget, mix + a.chStep);
            else if (mix > a.chTarget) mix = std::max (a.chTarget, mix - a.chStep);
            lv += (a.leadVolTarget - lv) * 0.0005f;

            const float r = rhythmAmp.process (v, a.g1R, a.g2R);
            const float l = leadAmp.process (v, a.g1L, a.g2L) * lv;
            x[j] = r + mix * (l - r);
        }
    }

    chMix = mix;
    leadVolCur = lv;
}

void IronboundAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int total    = buffer.getNumSamples();
    const int numIn    = getTotalNumInputChannels();
    const int numOut   = getTotalNumOutputChannels();
    const int maxBlock = mono.getNumSamples();
    if (! prepared || total == 0 || maxBlock == 0)
        return;

    updateFilters();

    const bool gateOn  = par.gateOn->load()    > 0.5f;
    const bool boostOn = par.boostOn->load()   > 0.5f;
    const bool cabOn   = par.cabOn->load()     > 0.5f;
    const bool leadOn  = par.lead->load()      > 0.5f;
    const bool invertB = par.irBInvert->load() > 0.5f;

    inGain.setTargetValue  (dbToGain (par.input->load()));
    outGain.setTargetValue (dbToGain (par.output->load()));
    blendSm.setTargetValue (par.irBlend->load() * 0.01f);

    AmpCtl amp;
    amp.boostOn = boostOn;
    amp.bDrive  = dbToGain (par.boostDrive->load() * 3.0f);         // 0..30 dB
    amp.bLevel  = dbToGain (par.boostLevel->load() * 1.5f - 3.0f);  // -3..+12 dB

    const float gain = par.gain->load(), leadGain = par.leadGain->load();
    amp.g1R = dbToGain (10.0f + gain * 2.6f);
    amp.g2R = dbToGain (4.0f  + gain * 1.6f);
    amp.g1L = dbToGain (14.0f + leadGain * 2.6f);
    amp.g2L = dbToGain (6.0f  + leadGain * 1.8f);
    amp.leadVolTarget = dbToGain (par.leadVol->load());
    amp.chTarget = leadOn ? 1.0f : 0.0f;
    amp.chStep   = (float) (1.0 / (0.03 * osRate));   // 30 ms channel crossfade

    const float thOpen  = dbToGain (par.gateThresh->load());
    const float thClose = thOpen * 0.5f;                     // 6 dB hysteresis: no chatter
    const float gateRelCoef = std::exp (-1.0f / (par.gateRelease->load() * 0.001f * (float) sr));

    const float levA = dbToGain (par.irALevel->load());
    const float levB = dbToGain (par.irBLevel->load()) * (invertB ? -1.0f : 1.0f);
    const bool irA = cabOn && irLoaded[0].load();
    const bool irB = cabOn && irLoaded[1].load();

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);
        float* m = mono.getWritePointer (0);

        // Sum input(s) to mono, apply input gain
        if (numIn > 0)
        {
            const float scale = 1.0f / (float) numIn;
            const float* in0 = buffer.getReadPointer (0) + start;
            for (int i = 0; i < n; ++i)
                m[i] = in0[i];
            for (int c = 1; c < numIn; ++c)
            {
                const float* inc = buffer.getReadPointer (c) + start;
                for (int i = 0; i < n; ++i)
                    m[i] += inc[i];
            }

            if (inGain.isSmoothing())
                for (int i = 0; i < n; ++i)
                    m[i] *= scale * inGain.getNextValue();
            else
                juce::FloatVectorOperations::multiply (m, scale * inGain.getTargetValue(), n);
        }
        else
        {
            juce::FloatVectorOperations::clear (m, n);
        }

        // ---- Gate detector on the clean signal ----
        float* gg = gateGainBuf.data();
        if (gateOn)
        {
            for (int i = 0; i < n; ++i)
            {
                const float a = std::abs (m[i]);
                gateEnv = a > gateEnv ? a + detAtk * (gateEnv - a) : a + detRel * (gateEnv - a);

                if (gateEnv > thOpen)       { gateIsOpen = true; gateHold = holdSamples; }
                else if (gateEnv < thClose) { if (gateHold > 0) --gateHold; else gateIsOpen = false; }

                const float t = gateIsOpen ? 1.0f : 0.0f;
                const float c = t > gateGainState ? gateAtkCoef : gateRelCoef;
                gateGainState = t + c * (gateGainState - t);
                gg[i] = gateGainState;
            }
        }
        else
        {
            gateIsOpen = true; gateGainState = 1.0f; gateEnv = 0.0f;
        }

        juce::dsp::AudioBlock<float> block (mono.getArrayOfWritePointers(), 1, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> ctx (block);

        // ---- Boost -> rhythm / lead preamp (oversampled when the sample rate calls for it) ----
        if (os != nullptr)
        {
            auto up = os->processSamplesUp (block);
            runAmp (up.getChannelPointer (0), up.getNumSamples(), amp);
            os->processSamplesDown (block);
        }
        else
        {
            runAmp (m, (size_t) n, amp);
        }

        // ---- Gate is applied after the amp, so amp noise is cut too ----
        if (gateOn)
            juce::FloatVectorOperations::multiply (m, gg, n);

        // ---- Tone stack + power amp ----
        for (int i = 0; i < n; ++i)
        {
            float v = m[i];
            v = tBass.process (v);
            v = tMid.process (v);
            v = tTreble.process (v);
            v = pDepth.process (v);
            v = pPresence.process (v);
            v = fastTanh (v * 1.4f) * 0.8f;
            m[i] = v;
        }

        // ---- Cab: dual IR / single IR / built-in ----
        if (cabOn)
        {
            if (irA && irB)
            {
                monoB.copyFrom (0, 0, mono, 0, 0, n);
                juce::dsp::AudioBlock<float> blockB (monoB.getArrayOfWritePointers(), 1, (size_t) n);
                juce::dsp::ProcessContextReplacing<float> ctxB (blockB);
                conv[0].process (ctx);
                conv[1].process (ctxB);
                const float* mb = monoB.getReadPointer (0);
                for (int i = 0; i < n; ++i)
                {
                    const float bl = blendSm.getNextValue();
                    const float va = irALo.process (m[i])  * levA;
                    const float vb = irBLo.process (mb[i]) * levB;
                    m[i] = va + bl * (vb - va);
                }
            }
            else if (irA)
            {
                conv[0].process (ctx);
                for (int i = 0; i < n; ++i) m[i] = irALo.process (m[i]) * levA;
                blendSm.skip (n);
            }
            else if (irB)
            {
                conv[1].process (ctx);
                for (int i = 0; i < n; ++i) m[i] = irBLo.process (m[i]) * levB;
                blendSm.skip (n);
            }
            else
            {
                for (int i = 0; i < n; ++i)
                {
                    float v = cHp.process (m[i]);
                    v = cPeak.process (v);
                    v = cNotch.process (v);
                    v = cLp1.process (v);
                    m[i] = cLp2.process (v);
                }
                blendSm.skip (n);
            }
        }

        // ---- Post EQ + output ----
        for (int i = 0; i < n; ++i)
            m[i] = hiCut.process (loCut.process (m[i]));

        if (outGain.isSmoothing())
            for (int i = 0; i < n; ++i)
                m[i] *= outGain.getNextValue();
        else
            juce::FloatVectorOperations::multiply (m, outGain.getTargetValue(), n);

        // ---- Safety net: if a NaN/Inf ever gets in, the IIR filters would stay poisoned forever. Mute and reset. ----
        float checksum = 0.0f;
        for (int i = 0; i < n; ++i)
            checksum += m[i];

        if (! std::isfinite (checksum))
        {
            juce::FloatVectorOperations::clear (m, n);
            reset();
        }

        for (int c = 0; c < numOut; ++c)
            buffer.copyFrom (c, start, mono, 0, 0, n);
    }

    gateMeter.store (gateOn ? gateGainState : 1.0f);
}

bool IronboundAudioProcessor::loadIR (int slot, const juce::File& file)
{
    if (! juce::isPositiveAndBelow (slot, 2) || ! file.existsAsFile())
        return false;

    // Make sure it really is readable audio before touching the slot (a bad file must not leave the slot "loaded but silent")
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const juce::int64 cap = (juce::int64) (reader->sampleRate * (double) maxIRSeconds);
    const size_t useSamples = (size_t) juce::jmin (reader->lengthInSamples, cap);
    reader.reset();

    conv[slot].loadImpulseResponse (file,
                                    juce::dsp::Convolution::Stereo::no,
                                    juce::dsp::Convolution::Trim::yes,
                                    useSamples,
                                    juce::dsp::Convolution::Normalise::yes);
    {
        const juce::ScopedLock sl (irLock);
        irFile[slot] = file;
    }
    irLoaded[slot] = true;
    ++irRevision;
    return true;
}

void IronboundAudioProcessor::clearIR (int slot)
{
    if (! juce::isPositiveAndBelow (slot, 2))
        return;
    irLoaded[slot] = false;
    {
        const juce::ScopedLock sl (irLock);
        irFile[slot] = juce::File();
    }
    ++irRevision;
}

juce::String IronboundAudioProcessor::getIRName (int slot) const
{
    if (! juce::isPositiveAndBelow (slot, 2))
        return {};
    if (irLoaded[slot].load())
    {
        const juce::ScopedLock sl (irLock);
        return irFile[slot].getFileName();
    }
    return (! irLoaded[0].load() && ! irLoaded[1].load()) ? "Empty (built-in cab active)" : "Empty";
}

void IronboundAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::String paths[2];
    {
        const juce::ScopedLock sl (irLock);
        for (int s = 0; s < 2; ++s)
            if (irLoaded[s].load())
                paths[s] = irFile[s].getFullPathName();
    }

    auto state = apvts.copyState();
    state.setProperty ("irPathA", paths[0], nullptr);
    state.setProperty ("irPathB", paths[1], nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void IronboundAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto vt = juce::ValueTree::fromXml (*xml);
    if (! vt.isValid())
        return;

    const juce::String paths[2] = { vt.getProperty ("irPathA").toString(), vt.getProperty ("irPathB").toString() };
    vt.removeProperty ("irPathA", nullptr);
    vt.removeProperty ("irPathB", nullptr);
    apvts.replaceState (vt);

    for (int s = 0; s < 2; ++s)
    {
        // A missing / unreadable IR must clear the slot, otherwise the previous project's IR would stay loaded
        if (paths[s].isEmpty() || ! juce::File::isAbsolutePath (paths[s]) || ! loadIR (s, juce::File (paths[s])))
            clearIR (s);
    }
}

juce::AudioProcessorEditor* IronboundAudioProcessor::createEditor()
{
    return new IronboundEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new IronboundAudioProcessor();
}
