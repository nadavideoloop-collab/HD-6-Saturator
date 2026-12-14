#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    enum P { HDRIVE, HDRIVEHOT, TAPE, TAPEFAST, TRANS, TRANSHEAVY, TUBE, TUBEPENT, DIST, DISTFUZZ,
             DOUBLER, DOUBLERWIDE, AUTOGAIN, EQLOW, EQMID, EQHIGH, OUTPUT, LIMITER, OS4X, METEROUT, POWER, NUM };
    const char* const ids[NUM] = { PID::hdrive, PID::hdriveHot, PID::tape, PID::tapeFast, PID::trans, PID::transHeavy,
                                   PID::tube, PID::tubePentode, PID::dist, PID::distFuzz, PID::doubler, PID::doublerWide,
                                   PID::autoGain, PID::eqLow, PID::eqMid, PID::eqHigh, PID::output, PID::limiter,
                                   PID::os4x, PID::meterOut, PID::power };
}

AudioProcessorValueTreeState::ParameterLayout HD6AudioProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> v;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return String (roundToInt (x * 100.0f)) + " %"; });
    auto db  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return (x > 0.05f ? "+" : "") + String (x, 1) + " dB"; });

    auto amount = [&] (const char* id, const char* name, float def)
    { v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, pct)); };
    auto toggle = [&] (const char* id, const char* name, bool def, const char* off, const char* on)
    {
        v.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def,
            AudioParameterBoolAttributes().withStringFromValueFunction ([off, on] (bool b, int) { return String (b ? on : off); })));
    };

    amount (PID::hdrive, "H Drive", 0.35f);   toggle (PID::hdriveHot,  "H Drive Bias", false, "Low (Warm)", "High (Hot)");
    amount (PID::tape,   "Tape", 0.0f);       toggle (PID::tapeFast,   "Tape Speed", false, "7.5 ips", "15 ips");
    amount (PID::trans,  "Trans", 0.0f);      toggle (PID::transHeavy, "Trans Iron", false, "Light", "Heavy");
    amount (PID::tube,   "Tube", 0.0f);       toggle (PID::tubePentode,"Tube Stage", false, "Triode", "Pentode");
    amount (PID::dist,   "Distortion", 0.0f); toggle (PID::distFuzz,   "Distortion Gain", false, "Overdrive", "Fuzz");

    StringArray dbl { "OFF" };
    for (int i = 1; i <= 11; ++i) dbl.add (String ((int) doublerMs (i)) + " ms");
    v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { PID::doubler, 1 }, "Doubler", dbl, 0));
    toggle (PID::doublerWide, "Doubler Width", false, "Narrow", "Wide");

    toggle (PID::autoGain, "Auto Gain", false, "Off", "On");
    v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { PID::eqLow, 1 },  "Low",  NormalisableRange<float> (-12.0f, 12.0f), 0.0f, db));
    v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { PID::eqMid, 1 },  "Mid",  NormalisableRange<float> (-12.0f, 12.0f), 0.0f, db));
    v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { PID::eqHigh, 1 }, "High", NormalisableRange<float> (-12.0f, 12.0f), 0.0f, db));
    v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { PID::output, 1 }, "Output", NormalisableRange<float> (-18.0f, 18.0f), 0.0f, db));
    toggle (PID::limiter,  "Limiting", false, "Off", "On");
    toggle (PID::os4x,     "Oversampling", false, "2x", "4x");
    toggle (PID::meterOut, "Meter", true, "Input", "Output");
    toggle (PID::power,    "Power", true, "Off (Bypass)", "On");
    return { v.begin(), v.end() };
}

HD6AudioProcessor::HD6AudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HD6", createLayout())
{
    for (int i = 0; i < NUM; ++i) p[i] = apvts.getRawParameterValue (ids[i]);
}

bool HD6AudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return in == out || (in == AudioChannelSet::mono() && out == AudioChannelSet::stereo());
}

void HD6AudioProcessor::updateLatency()
{
    auto& o = lastOs4 ? *os4 : *os2;
    latency = roundToInt (o.getLatencyInSamples());
    setLatencySamples (latency);
}

void HD6AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = jmax (1, samplesPerBlock);
    os2 = std::make_unique<dsp::Oversampling<float>> (2, 1, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os4 = std::make_unique<dsp::Oversampling<float>> (2, 2, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os2->initProcessing ((size_t) maxBlock);
    os4->initProcessing ((size_t) maxBlock);
    lastOs4 = p[OS4X]->load() > 0.5f;
    const double osr = sr * (lastOs4 ? 4.0 : 2.0);
    for (int c = 0; c < maxCh; ++c)
    {
        hdrive[(size_t) c].prepare (osr); tape[(size_t) c].prepare (osr); trans[(size_t) c].prepare (osr);
        tube[(size_t) c].prepare (osr); dist[(size_t) c].prepare (osr);
        for (auto& b : eq[(size_t) c]) b.reset();
        bypassDelay[(size_t) c].prepare ((int) (sr * 0.02) + 64);
    }
    doubler.prepare (sr);
    dryBuffer.setSize (2, maxBlock, false, true, true);
    for (int i = 0; i < 5; ++i) amt[i] = p[HDRIVE + 2 * i]->load();
    eqCache[0] = eqCache[1] = eqCache[2] = 99.0f;
    preE = postE = 0; agc = 1; limEnv = 0;
    outSm.reset (sr, 0.03); outSm.setCurrentAndTargetValue (hd6::dbToGain (p[OUTPUT]->load()));
    agcSm.reset (sr, 0.15); agcSm.setCurrentAndTargetValue (1.0f);
    lastPower = p[POWER]->load() > 0.5f;
    updateLatency();
}

void HD6AudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int numCh = jmin (numOut, maxCh);
    if (n == 0) return;
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, n);
    if (numIn == 1 && numOut > 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    // the host may hand us a bigger block than announced: process in slices
    if (n > maxBlock)
    {
        for (int start = 0; start < n; start += maxBlock)
        {
            const int len = jmin (maxBlock, n - start);
            AudioBuffer<float> slice (buffer.getArrayOfWritePointers(), numOut, start, len);
            MidiBuffer dummy;
            processBlock (slice, dummy);
        }
        return;
    }

    for (int c = 0; c < numCh; ++c) dryBuffer.copyFrom (c, 0, buffer, c, 0, n);

    // ---- oversampling factor change
    const bool want4 = p[OS4X]->load() > 0.5f;
    if (want4 != lastOs4)
    {
        lastOs4 = want4;
        const double osr = sr * (want4 ? 4.0 : 2.0);
        for (int c = 0; c < maxCh; ++c)
        {
            hdrive[(size_t) c].prepare (osr); tape[(size_t) c].prepare (osr); trans[(size_t) c].prepare (osr);
            tube[(size_t) c].prepare (osr); dist[(size_t) c].prepare (osr);
        }
        os2->reset(); os4->reset();
        updateLatency();
    }

    // ---- input energy (auto gain reference) + input meter
    float sumIn = 0;
    for (int c = 0; c < numCh; ++c)
    {
        auto* d = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i) sumIn += d[i] * d[i];
    }
    sumIn /= (float) (n * numCh);

    // ---- drive chain, oversampled
    const float tgt[5] = { p[HDRIVE]->load(), p[TAPE]->load(), p[TRANS]->load(), p[TUBE]->load(), p[DIST]->load() };
    const bool hot = p[HDRIVEHOT]->load() > 0.5f, fast = p[TAPEFAST]->load() > 0.5f, heavy = p[TRANSHEAVY]->load() > 0.5f,
               pent = p[TUBEPENT]->load() > 0.5f, fuzz = p[DISTFUZZ]->load() > 0.5f;
    {
        auto& o = lastOs4 ? *os4 : *os2;
        dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
        auto up = o.processSamplesUp (block);
        const int un = (int) up.getNumSamples();
        const float smooth = 1.0f - std::exp (-1.0f / (0.02f * (float) (sr * (lastOs4 ? 4 : 2))));
        for (int c = 0; c < numCh; ++c)
        {
            tape[(size_t) c].update (tgt[1], fast);
            trans[(size_t) c].update (tgt[2], heavy);
            tube[(size_t) c].update (tgt[3]);
        }
        float* ch[2] = { up.getChannelPointer (0), numCh > 1 ? up.getChannelPointer (1) : nullptr };
        for (int i = 0; i < un; ++i)
        {
            for (int k = 0; k < 5; ++k) amt[k] += (tgt[k] - amt[k]) * smooth;
            for (int c = 0; c < numCh; ++c)
            {
                float x = ch[c][i];
                x = hdrive[(size_t) c].process (x, amt[0], hot);
                x = tape[(size_t) c].process (x, amt[1]);
                x = trans[(size_t) c].process (x, amt[2], heavy);
                x = tube[(size_t) c].process (x, amt[3], pent);
                x = dist[(size_t) c].process (x, amt[4], fuzz);
                ch[c][i] = x;
            }
        }
        o.processSamplesDown (block);
    }

    // ---- auto gain (matches the drive section's loudness to the input)
    float sumPost = 0;
    for (int c = 0; c < numCh; ++c)
    {
        auto* d = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i) sumPost += d[i] * d[i];
    }
    sumPost /= (float) (n * numCh);
    const float k = std::exp (-(float) n / (0.4f * (float) sr));
    preE = sumIn + k * (preE - sumIn);
    postE = sumPost + k * (postE - sumPost);
    if (preE > 1.0e-8f && postE > 1.0e-10f)
        agc = jlimit (0.0631f, 3.98f, std::sqrt (preE / postE));     // -24 .. +12 dB
    agcSm.setTargetValue (p[AUTOGAIN]->load() > 0.5f ? agc : 1.0f);
    if (agcSm.isSmoothing() || std::abs (agcSm.getCurrentValue() - 1.0f) > 1.0e-4f)
        for (int i = 0; i < n; ++i)
        {
            const float g = agcSm.getNextValue();
            for (int c = 0; c < numCh; ++c) buffer.getWritePointer (c)[i] *= g;
        }
    else
        agcSm.skip (n);

    // ---- doubler
    doubler.process (buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr, n,
                     doublerMs ((int) p[DOUBLER]->load()), p[DOUBLERWIDE]->load() > 0.5f);

    // ---- EQ
    const float eqv[3] = { p[EQLOW]->load(), p[EQMID]->load(), p[EQHIGH]->load() };
    for (int b = 0; b < 3; ++b)
        if (std::abs (eqv[b] - eqCache[b]) > 0.001f)
        {
            eqCache[b] = eqv[b];
            for (int c = 0; c < maxCh; ++c)
            {
                auto& f = eq[(size_t) c][(size_t) b];
                if (b == 0) f.shelf (sr, 100.0, eqv[0], false);
                if (b == 1) f.peak (sr, 1200.0, 0.8, eqv[1]);
                if (b == 2) f.shelf (sr, 8000.0, eqv[2], true);
            }
        }
    for (int c = 0; c < numCh; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int b = 0; b < 3; ++b)
        {
            if (std::abs (eqCache[b]) < 0.01f) continue;
            auto& f = eq[(size_t) c][(size_t) b];
            for (int i = 0; i < n; ++i) d[i] = f.process (d[i]);
        }
    }

    // ---- output level, limiter, power (bypass) crossfade
    outSm.setTargetValue (hd6::dbToGain (p[OUTPUT]->load()));
    const bool lim = p[LIMITER]->load() > 0.5f;
    const bool power = p[POWER]->load() > 0.5f;
    const float ceiling = 0.966f;                                   // -0.3 dBFS
    const float limRel = std::exp (-1.0f / (0.06f * (float) sr));
    const float fadeStep = 1.0f / (0.01f * (float) sr);
    float sumOut = 0;
    for (int i = 0; i < n; ++i)
    {
        const float g = outSm.getNextValue();
        float peak = 0;
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = buffer.getWritePointer (c);
            d[i] *= g;
            peak = jmax (peak, std::abs (d[i]));
        }
        if (lim)
        {
            limEnv = peak > limEnv ? peak : peak + limRel * (limEnv - peak);
            const float lg = limEnv > ceiling ? ceiling / limEnv : 1.0f;
            for (int c = 0; c < numCh; ++c)
            {
                auto* d = buffer.getWritePointer (c);
                d[i] = jlimit (-ceiling, ceiling, d[i] * lg);
            }
        }
        powerMix = jlimit (0.0f, 1.0f, powerMix + (power ? fadeStep : -fadeStep));
        for (int c = 0; c < numCh; ++c)
        {
            auto& dl = bypassDelay[(size_t) c];
            dl.push (dryBuffer.getSample (c, i));
            const float dry = latency > 0 ? dl.read ((float) latency) : dryBuffer.getSample (c, i);
            auto* d = buffer.getWritePointer (c);
            d[i] = dry + powerMix * (d[i] - dry);
            sumOut += d[i] * d[i];
        }
    }
    sumOut /= (float) (n * numCh);

    const float rms = std::sqrt (p[METEROUT]->load() > 0.5f ? sumOut : sumIn);
    meterRms.store (rms);
}

AudioProcessorEditor* HD6AudioProcessor::createEditor() { return new HD6AudioProcessorEditor (*this); }

void HD6AudioProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void HD6AudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

#ifndef HD6_TEST_BUILD
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HD6AudioProcessor(); }
#endif
