// Offline test: DSP sanity in mono and stereo + UI snapshot to PNG
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static void setP (HD6AudioProcessor& p, const char* id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

// returns output RMS (dB) for a -18 dBFS sine
static float run (HD6AudioProcessor& p, const String& name, int channels, double sr, int block, bool& ok)
{
    if (channels == 1)
        p.setBusesLayout ({ { AudioChannelSet::mono() }, { AudioChannelSet::mono() } });
    else
        p.setBusesLayout ({ { AudioChannelSet::stereo() }, { AudioChannelSet::stereo() } });
    p.prepareToPlay (sr, block);
    AudioBuffer<float> buf (channels, block);
    MidiBuffer midi;
    const int total = (int) (sr * 2.0);
    double sum = 0; long cnt = 0; float peak = 0; bool finite = true;
    const auto t0 = Time::getHighResolutionTicks();
    for (int pos = 0; pos < total; pos += block)
    {
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < block; ++i)
                buf.setSample (c, i, 0.1259f * 1.414f * (float) std::sin (2.0 * MathConstants<double>::pi * 220.0 * (pos + i) / sr + c));
        p.processBlock (buf, midi);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < block; ++i)
            {
                const float v = buf.getSample (c, i);
                if (! std::isfinite (v)) finite = false;
                peak = jmax (peak, std::abs (v));
                if (pos > total / 2) { sum += v * v; ++cnt; }
            }
    }
    const double secs = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
    const float rmsDb = (float) Decibels::gainToDecibels (std::sqrt (sum / jmax (1L, cnt)));
    std::printf ("%-34s ch=%d sr=%6.0f finite=%d peak=%.3f outRMS=%6.1f dBFS latency=%d cpu=%.1f%%\n",
                 name.toRawUTF8(), channels, sr, finite, peak, rmsDb, p.getLatencySamples(), 100.0 * secs / 2.0);
    ok &= finite && peak < 4.0f;
    return rmsDb;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    bool ok = true;
    {
        HD6AudioProcessor p;
        setP (p, PID::hdrive, 0.0f);
        run (p, "all off (should be ~-18 dBFS)", 2, 48000, 512, ok);
        setP (p, PID::hdrive, 0.35f);
        run (p, "H Drive 35% (default)", 2, 48000, 512, ok);
        setP (p, PID::hdrive, 1.0f); setP (p, PID::hdriveHot, 1);
        run (p, "H Drive max hot", 1, 44100, 256, ok);
        setP (p, PID::hdrive, 0.0f);
        for (auto [id, sw, name] : { std::tuple { PID::tape, PID::tapeFast, "Tape" }, { PID::trans, PID::transHeavy, "Trans" },
                                     { PID::tube, PID::tubePentode, "Tube" }, { PID::dist, PID::distFuzz, "Distortion" } })
        {
            for (int mode = 0; mode < 2; ++mode)
            {
                setP (p, id, 1.0f); setP (p, sw, (float) mode);
                run (p, String (name) + (mode ? " max HI" : " max LOW"), 2, 48000, 512, ok);
            }
            setP (p, id, 0.0f);
        }
        setP (p, PID::hdrive, 0.6f); setP (p, PID::tape, 0.5f); setP (p, PID::trans, 0.5f); setP (p, PID::tube, 0.5f); setP (p, PID::dist, 0.3f);
        run (p, "everything 50%", 2, 96000, 1024, ok);
        setP (p, PID::autoGain, 1);
        run (p, "everything 50% + auto gain", 2, 96000, 1024, ok);
        setP (p, PID::doubler, 4); setP (p, PID::doublerWide, 1); setP (p, PID::os4x, 1);
        setP (p, PID::eqLow, 6); setP (p, PID::eqMid, -4); setP (p, PID::eqHigh, 9); setP (p, PID::output, 12); setP (p, PID::limiter, 1);
        run (p, "+doubler wide, EQ, 4x, limiter", 2, 44100, 333, ok);
        run (p, "same, mono track", 1, 44100, 64, ok);
        setP (p, PID::power, 0);
        const float byp = run (p, "power off (bypass) ~-18", 2, 48000, 512, ok);
        ok &= std::abs (byp + 18.0f) < 0.5f;
        MemoryBlock mb; p.getStateInformation (mb);
        HD6AudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool st = std::abs (q.apvts.getRawParameterValue (PID::eqHigh)->load() - 9.0f) < 0.01f;
        std::printf ("state restore: %s\n", st ? "ok" : "FAIL");
        ok &= st;
    }

    // ---- UI snapshots
    {
        HD6AudioProcessor p;
        const float vals[][2] = { { 0, 0 }, { 1, 1 } };
        for (int shot = 0; shot < 3; ++shot)
        {
            if (shot == 1)
            {
                setP (p, PID::hdrive, 0.0f); setP (p, PID::tape, 0.25f); setP (p, PID::trans, 0.5f); setP (p, PID::tube, 0.75f); setP (p, PID::dist, 1.0f);
                setP (p, PID::doubler, 3); setP (p, PID::eqLow, -12); setP (p, PID::eqMid, 0); setP (p, PID::eqHigh, 12); setP (p, PID::output, 18);
                setP (p, PID::hdriveHot, 1); setP (p, PID::tubePentode, 1); setP (p, PID::autoGain, 1); setP (p, PID::limiter, 1); setP (p, PID::meterOut, 0);
            }
            if (shot == 2)
            {
                setP (p, PID::hdrive, 0.5f); setP (p, PID::tape, 0.5f); setP (p, PID::trans, 0.5f); setP (p, PID::tube, 0.5f); setP (p, PID::dist, 0.5f);
                setP (p, PID::doubler, 11); setP (p, PID::eqLow, 0); setP (p, PID::eqMid, 0); setP (p, PID::eqHigh, 0); setP (p, PID::output, 0);
            }
            p.setBusesLayout ({ { AudioChannelSet::stereo() }, { AudioChannelSet::stereo() } });
            p.prepareToPlay (48000, 512);
            std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
            auto& panel = dynamic_cast<HD6AudioProcessorEditor&> (*ed).getPanel();
            AudioBuffer<float> buf (2, 512); MidiBuffer midi;
            const float amp = shot == 0 ? 0.0f : (shot == 1 ? 0.18f : 0.5f);
            for (int b = 0; b < 60; ++b)
            {
                for (int i = 0; i < 512; ++i) { float x = amp * std::sin (0.03f * (b * 512 + i)); buf.setSample (0, i, x); buf.setSample (1, i, x); }
                p.processBlock (buf, midi);
                MessageManager::getInstance()->runDispatchLoopUntil (35);
            }
            auto img = panel.createComponentSnapshot (panel.getLocalBounds(), true, shot == 0 ? 1.0f : 0.5f);
            File out = File::getCurrentWorkingDirectory().getChildFile ("ui" + String (shot) + ".png");
            out.deleteFile();
            FileOutputStream fos (out);
            PNGImageFormat().writeImageToStream (img, fos);
            std::printf ("wrote %s (%dx%d)\n", out.getFileName().toRawUTF8(), img.getWidth(), img.getHeight());
        }
        ignoreUnused (vals, argc, argv);
    }
    std::printf (ok ? "ALL OK\n" : "FAILED\n");
    return ok ? 0 : 1;
}
