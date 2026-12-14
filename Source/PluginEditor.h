#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

//==============================================================================
// A knob made from a photographed knob cut-out that is rotated in real time
//==============================================================================
class PhotoKnob : public juce::Slider
{
public:
    // angleFor: normalised value (0..1) -> pointer angle in degrees (0 = 12 o'clock, clockwise)
    PhotoKnob (juce::Image sprite, float photoPointerDeg, std::function<float (double)> angleFor,
               float hitRadius, bool castShadow);

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    static constexpr int pad = 18;

private:
    juce::Image sprite, rotated;
    float baseDeg, hitR;
    bool shadow;
    std::function<float (double)> angleFn;
    float cachedDeg = 1.0e9f;
};

//==============================================================================
// Slide switch / rocker drawn into the cleaned-up slot of the photo
//==============================================================================
class PhotoSwitch : public juce::ToggleButton
{
public:
    explicit PhotoSwitch (bool isRocker) : rocker (isRocker) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool, bool) override;
private:
    bool rocker;
};

//==============================================================================
class VUNeedle : public juce::Component
{
public:
    VUNeedle();
    void setLevel (float rms, bool powered);
    void paint (juce::Graphics&) override;
private:
    float pos = -20.0f, vel = 0.0f, glow = 1.0f;
    std::vector<std::pair<float, float>> table;   // (VU dB, angle in radians)
    float angleFor (float vu) const;
};

//==============================================================================
class HD6Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 2365, H = 867;
    explicit HD6Panel (HD6AudioProcessor&);
    ~HD6Panel() override;
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    PhotoKnob& addKnob (const char* paramID, const char* imageName, int cx, int cy, float baseDeg,
                        std::function<float (double)> angleFn, float hitR, bool shadow);
    PhotoSwitch& addSwitch (const char* paramID, juce::Rectangle<int> inner, bool rocker = false);

    HD6AudioProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    juce::Image background, bgCache;
    float bgScale = 0.0f;
    juce::OwnedArray<PhotoKnob> knobs;
    juce::OwnedArray<PhotoSwitch> switches;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> bAtt;
    VUNeedle needle;
};

//==============================================================================
class HD6AudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HD6AudioProcessorEditor (HD6AudioProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    HD6Panel& getPanel() { return panel; }
private:
    HD6Panel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HD6AudioProcessorEditor)
};
