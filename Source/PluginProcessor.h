#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "HD6DSP.h"

namespace PID
{
    inline constexpr const char* hdrive  = "hdrive";   inline constexpr const char* hdriveHot  = "hdriveHot";
    inline constexpr const char* tape    = "tape";     inline constexpr const char* tapeFast   = "tapeFast";
    inline constexpr const char* trans   = "trans";    inline constexpr const char* transHeavy = "transHeavy";
    inline constexpr const char* tube    = "tube";     inline constexpr const char* tubePentode= "tubePentode";
    inline constexpr const char* dist    = "dist";     inline constexpr const char* distFuzz   = "distFuzz";
    inline constexpr const char* doubler = "doubler";  inline constexpr const char* doublerWide= "doublerWide";
    inline constexpr const char* autoGain= "autoGain";
    inline constexpr const char* eqLow   = "eqLow";    inline constexpr const char* eqMid  = "eqMid";  inline constexpr const char* eqHigh = "eqHigh";
    inline constexpr const char* output  = "output";
    inline constexpr const char* limiter = "limiter";  inline constexpr const char* os4x   = "os4x";
    inline constexpr const char* meterOut= "meterOut"; inline constexpr const char* power  = "power";
}

class HD6AudioProcessor : public juce::AudioProcessor
{
public:
    HD6AudioProcessor();
    ~HD6AudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "HD-6 Saturator"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static float doublerMs (int index) { return index <= 0 ? 0.0f : 5.0f + 5.0f * (float) index; }   // OFF,10..60

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> meterRms { 0.0f };     // RMS of the metered signal (input or output)

private:
    void updateLatency();

    static constexpr int maxCh = 2;
    std::array<hd6::HDrive, maxCh> hdrive;
    std::array<hd6::Tape, maxCh> tape;
    std::array<hd6::Trans, maxCh> trans;
    std::array<hd6::Tube, maxCh> tube;
    std::array<hd6::Distortion, maxCh> dist;
    hd6::Doubler doubler;
    std::array<std::array<hd6::Biquad, 3>, maxCh> eq;
    std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
    juce::AudioBuffer<float> dryBuffer;
    std::array<hd6::DelayLine, maxCh> bypassDelay;

    double sr = 44100.0;
    int maxBlock = 512, latency = 0;
    bool lastOs4 = false, lastPower = true;
    float eqCache[3] = { 99, 99, 99 };
    float amt[5] = {}, preE = 0, postE = 0, agc = 1, limEnv = 0, powerMix = 1.0f;
    juce::SmoothedValue<float> outSm, agcSm;

    std::atomic<float>* p[22] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HD6AudioProcessor)
};
