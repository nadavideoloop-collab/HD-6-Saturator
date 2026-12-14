#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

namespace
{
    float sweep (double v) { return -150.0f + 300.0f * (float) v; }        // printed scales span 300 degrees
    float doublerAngle (double v)
    {
        const int idx = roundToInt (v * 11.0);
        return idx == 0 ? 0.0f : 47.0f + 22.3f * (float) (idx - 1);       // OFF at 12 o'clock, 10..60 ms clockwise (12 detents)
    }
    Image loadImage (const char* name)
    {
        int size = 0;
        if (auto* data = BinaryData::getNamedResource (name, size))
            return ImageCache::getFromMemory (data, size);
        return {};
    }
    constexpr float panelToRad = MathConstants<float>::pi / 180.0f;
}

//==============================================================================
PhotoKnob::PhotoKnob (Image s, float photoPointerDeg, std::function<float (double)> fn, float hit, bool castShadow)
    : sprite (std::move (s)), baseDeg (photoPointerDeg), hitR (hit), shadow (castShadow), angleFn (std::move (fn))
{
    setSliderStyle (Slider::RotaryVerticalDrag);
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity (260);
    setMouseCursor (MouseCursor::PointingHandCursor);
    setPaintingIsUnclipped (true);
}

bool PhotoKnob::hitTest (int x, int y)
{
    return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= hitR;
}

void PhotoKnob::paint (Graphics& g)
{
    const float deg = angleFn (valueToProportionOfLength (getValue())) - baseDeg;
    if (std::abs (deg - cachedDeg) > 0.05f || rotated.isNull())
    {
        cachedDeg = deg;
        rotated = Image (Image::ARGB, getWidth(), getHeight(), true);
        Graphics rg (rotated);
        rg.setImageResamplingQuality (Graphics::highResamplingQuality);
        rg.drawImageTransformed (sprite, AffineTransform::rotation (deg * panelToRad, sprite.getWidth() * 0.5f, sprite.getHeight() * 0.5f)
                                            .translated ((float) pad, (float) pad));
    }
    if (shadow)
        DropShadow (Colours::black.withAlpha (0.55f), 16, { 7, 11 }).drawForImage (g, rotated);
    g.setOpacity (1.0f);                    // the shadow call leaves a translucent colour selected
    g.drawImageAt (rotated, 0, 0);
}

//==============================================================================
void PhotoSwitch::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();

    if (! rocker)
    {
        // slot depth
        g.setGradientFill (ColourGradient (Colour (0xff050505), r.getX(), r.getY(), Colour (0xff1a1a1a), r.getX(), r.getBottom(), false));
        g.fillRect (r);
        auto lever = r.reduced (2.0f, 2.5f);
        lever = on ? lever.withTrimmedLeft (lever.getWidth() * 0.48f) : lever.withTrimmedRight (lever.getWidth() * 0.48f);
        // shadow the lever casts into the empty half
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (lever.translated (on ? -4.0f : 4.0f, 1.5f), 2.5f);
        g.setGradientFill (ColourGradient (Colour (0xff3a3a38), lever.getX(), lever.getY(),
                                           Colour (0xff0d0d0c), lever.getX(), lever.getBottom(), false));
        g.fillRoundedRectangle (lever, 2.5f);
        // finger ridges
        const int ridges = 4;
        for (int i = 0; i < ridges; ++i)
        {
            const float x = lever.getX() + lever.getWidth() * (0.25f + 0.5f * (float) i / (float) (ridges - 1));
            g.setColour (Colours::black.withAlpha (0.7f));
            g.drawLine (x, lever.getY() + 4, x, lever.getBottom() - 4, 1.6f);
            g.setColour (Colours::white.withAlpha (0.09f));
            g.drawLine (x + 1.5f, lever.getY() + 4, x + 1.5f, lever.getBottom() - 4, 1.0f);
        }
        g.setColour (Colours::white.withAlpha (over || down ? 0.22f : 0.14f));
        g.drawLine (lever.getX() + 3, lever.getY() + 1.2f, lever.getRight() - 3, lever.getY() + 1.2f, 1.2f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (lever, 2.5f, 1.0f);
        return;
    }

    // rocker: the pressed half sits deeper
    g.setColour (Colour (0xff050505));
    g.fillRect (r);
    auto body = r.reduced (3.0f);
    auto top = body.withHeight (body.getHeight() * 0.5f), bottom = body.withTrimmedTop (body.getHeight() * 0.5f);
    auto& raised = on ? bottom : top;
    auto& pressed = on ? top : bottom;
    g.setGradientFill (ColourGradient (Colour (0xff141414), pressed.getX(), pressed.getY(), Colour (0xff0a0a0a), pressed.getX(), pressed.getBottom(), false));
    g.fillRect (pressed);
    g.setGradientFill (ColourGradient (Colour (0xff3b3b39), raised.getX(), on ? raised.getBottom() : raised.getY(),
                                       Colour (0xff121212), raised.getX(), on ? raised.getY() : raised.getBottom(), false));
    g.fillRect (raised);
    g.setColour (Colours::white.withAlpha (over ? 0.2f : 0.12f));
    g.drawLine (raised.getX() + 2, on ? raised.getBottom() - 1.5f : raised.getY() + 1.5f,
                raised.getRight() - 2, on ? raised.getBottom() - 1.5f : raised.getY() + 1.5f, 1.2f);
    // small white "I" on the upper half
    g.setColour (Colours::white.withAlpha (0.55f));
    g.fillRect (Rectangle<float> (2.5f, top.getHeight() * 0.35f).withCentre (top.getCentre()));
}

//==============================================================================
// VU needle.  The needle must pass through the printed ticks of the photo,
// so the angles are measured from the photo (panel coordinates).
//==============================================================================
namespace { const Point<float> pivotPanel (1250.0f, 770.0f); const Rectangle<int> faceRect (978, 514, 438, 160); }

VUNeedle::VUNeedle()
{
    const std::pair<float, Point<float>> ticks[] = {
        { -20.f, { 1032.5f, 587.5f } }, { -10.f, { 1081.f, 579.f } }, { -7.f, { 1107.5f, 572.5f } }, { -5.f, { 1132.5f, 569.f } },
        { -3.f, { 1170.f, 566.f } }, { -2.f, { 1194.f, 565.f } }, { -1.f, { 1220.f, 564.5f } }, { 0.f, { 1248.5f, 565.f } },
        { 1.f, { 1277.5f, 568.5f } }, { 2.f, { 1322.5f, 576.f } }, { 3.f, { 1367.5f, 587.5f } } };
    for (auto& t : ticks)
        table.push_back ({ t.first, std::atan2 (t.second.x - pivotPanel.x, pivotPanel.y - t.second.y) });
    setBounds (faceRect);
    setInterceptsMouseClicks (false, false);
}

float VUNeedle::angleFor (float vu) const
{
    if (vu <= table.front().first)
        return table[0].second - (table[0].first - vu) * (table[1].second - table[0].second) / (table[1].first - table[0].first) * 0.5f;
    for (size_t i = 1; i < table.size(); ++i)
        if (vu <= table[i].first)
        {
            const float t = (vu - table[i - 1].first) / (table[i].first - table[i - 1].first);
            return table[i - 1].second + t * (table[i].second - table[i - 1].second);
        }
    auto& a = table[table.size() - 2]; auto& b = table.back();
    return b.second + (vu - b.first) * (b.second - a.second) / (b.first - a.first);
}

void VUNeedle::setLevel (float rms, bool powered)
{
    const float target = jlimit (-23.0f, 3.8f, 20.0f * std::log10 (jmax (rms, 1.0e-6f)) + 18.0f);   // 0 VU = -18 dBFS
    const float prev = pos;
    const float dt = 1.0f / 120.0f;
    for (int i = 0; i < 4; ++i)                // ~300 ms VU ballistics with a little overshoot
    {
        const float acc = 90.0f * (target - pos) - 15.0f * vel;
        vel += acc * dt;
        pos += vel * dt;
    }
    pos = jlimit (-23.5f, 4.0f, pos);
    const float g = powered ? 1.0f : 0.0f;
    const float pg = glow;
    glow += (g - glow) * 0.2f;
    if (std::abs (pos - prev) > 0.01f || std::abs (glow - pg) > 0.002f) repaint();
}

void VUNeedle::paint (Graphics& g)
{
    const auto pivot = pivotPanel - faceRect.getPosition().toFloat();
    const float a = angleFor (pos);
    const Point<float> dir (std::sin (a), -std::cos (a));
    const float len = 236.0f;
    const auto tip = pivot + dir * len;
    const auto base = pivot + dir * 120.0f;

    // lamp: the face darkens when the unit is switched off
    if (glow < 0.999f)
    {
        g.setColour (Colours::black.withAlpha (0.38f * (1.0f - glow)));
        g.fillRect (getLocalBounds());
    }
    g.setColour (Colours::black.withAlpha (0.20f));
    g.drawLine (Line<float> (base + Point<float> (3.0f, 4.0f), tip + Point<float> (3.0f, 4.0f)), 2.4f);
    Path needle;
    const Point<float> perp (dir.y, -dir.x);
    needle.startNewSubPath (base + perp * 1.6f);
    needle.lineTo (tip + perp * 0.6f);
    needle.lineTo (tip - perp * 0.6f);
    needle.lineTo (base - perp * 1.6f);
    needle.closeSubPath();
    g.setColour (Colour (0xff121110));
    g.fillPath (needle);
}

//==============================================================================
HD6Panel::HD6Panel (HD6AudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    lnf.setColour (BubbleComponent::backgroundColourId, Colour (0xffece3c8));
    lnf.setColour (BubbleComponent::outlineColourId, Colour (0xff5a4c30));
    lnf.setColour (TooltipWindow::textColourId, Colour (0xff1c1a16));
    setSize (W, H);
    background = loadImage ("panel_jpg");

    // top unit: the five drive stages + doubler
    addKnob (PID::hdrive, "knob_hdrive_png", 312, 221, -68.3f, sweep, 96, true);
    addKnob (PID::tape,   "knob_tape_png",   605, 222, -75.4f, sweep, 96, true);
    addKnob (PID::trans,  "knob_trans_png",  897, 224, -69.0f, sweep, 96, true);
    addKnob (PID::tube,   "knob_tube_png",  1186, 224, -83.0f, sweep, 96, true);
    addKnob (PID::dist,   "knob_dist_png",  1476, 224, -85.5f, sweep, 96, true);
    addKnob (PID::doubler,"knob_doubler_png",1765, 222, 0.0f, doublerAngle, 112, true);

    // bottom unit: EQ + output.  Scales: 0..10 (centre 5 = flat), HIGH 0..20 (centre 10 = flat)
    addKnob (PID::eqLow,  "knob_low_png",    437, 612, 5.0f,  sweep, 82, false);
    addKnob (PID::eqMid,  "knob_mid_png",    770, 612, -3.6f, sweep, 82, false);
    addKnob (PID::eqHigh, "knob_high_png",  1627, 612, 3.0f,  sweep, 82, false);
    addKnob (PID::output, "knob_output_png",1957, 612, 14.0f, sweep, 82, false);

    addSwitch (PID::hdriveHot,   { 252, 343, 118, 45 });
    addSwitch (PID::tapeFast,    { 546, 343, 118, 45 });
    addSwitch (PID::transHeavy,  { 839, 343, 117, 45 });
    addSwitch (PID::tubePentode, { 1128, 343, 117, 45 });
    addSwitch (PID::distFuzz,    { 1418, 343, 117, 45 });
    addSwitch (PID::doublerWide, { 1706, 343, 118, 45 });
    addSwitch (PID::autoGain,    { 2030, 174, 52, 96 }, true);
    addSwitch (PID::limiter,     { 275, 750, 118, 44 });
    addSwitch (PID::os4x,        { 605, 749, 117, 44 });
    addSwitch (PID::meterOut,    { 1672, 747, 114, 44 });
    addSwitch (PID::power,       { 1994, 747, 116, 44 });

    addAndMakeVisible (needle);
    startTimerHz (30);
}

HD6Panel::~HD6Panel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

PhotoKnob& HD6Panel::addKnob (const char* id, const char* img, int cx, int cy, float baseDeg,
                              std::function<float (double)> fn, float hitR, bool shadow)
{
    auto sprite = loadImage (img);
    auto* k = knobs.add (new PhotoKnob (sprite, baseDeg, std::move (fn), hitR, shadow));
    const int w = sprite.getWidth() + 2 * PhotoKnob::pad, h = sprite.getHeight() + 2 * PhotoKnob::pad;
    k->setBounds (Rectangle<int> (w, h).withCentre ({ cx, cy }));
    k->setPopupDisplayEnabled (true, true, this, 1000);
    addAndMakeVisible (k);
    sAtt.push_back (std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *k));
    if (auto* prm = proc.apvts.getParameter (id))
        k->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    return *k;
}

PhotoSwitch& HD6Panel::addSwitch (const char* id, Rectangle<int> inner, bool rocker)
{
    auto* s = switches.add (new PhotoSwitch (rocker));
    s->setBounds (inner);
    addAndMakeVisible (s);
    bAtt.push_back (std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *s));
    if (auto* prm = proc.apvts.getParameter (id))
        s->setTooltip (prm->getName (64));
    return *s;
}

void HD6Panel::timerCallback()
{
    needle.setLevel (proc.meterRms.load(), proc.apvts.getRawParameterValue (PID::power)->load() > 0.5f);
}

void HD6Panel::paint (Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (bgCache.isNull() || std::abs (scale - bgScale) > 0.01f)
    {
        bgScale = scale;
        if (scale >= 0.99f)
            bgCache = background;
        else
            bgCache = background.rescaled (roundToInt (W * scale), roundToInt (H * scale), Graphics::highResamplingQuality);
    }
    g.drawImage (bgCache, getLocalBounds().toFloat());
}

//==============================================================================
HD6AudioProcessorEditor::HD6AudioProcessorEditor (HD6AudioProcessor& p)
    : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (HD6Panel::W * 35 / 100, HD6Panel::H * 35 / 100, HD6Panel::W, HD6Panel::H);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) HD6Panel::W / (double) HD6Panel::H);
    setSize (HD6Panel::W / 2, HD6Panel::H / 2);
}

void HD6AudioProcessorEditor::resized()
{
    panel.setTransform (AffineTransform::scale ((float) getWidth() / (float) HD6Panel::W));
}
