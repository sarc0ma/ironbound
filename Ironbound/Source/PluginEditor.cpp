#include "PluginEditor.h"

namespace
{
    const juce::Colour bg      { 0xff121214 };
    const juce::Colour panel   { 0xff1d1d21 };
    const juce::Colour accent  { 0xffd8342b };
    const juce::Colour textCol { 0xffe8e8e8 };
    const juce::Colour ledOn   { 0xff3ad16b };
    const char* sectionNames[4] = { "GATE / BOOST", "AMP  (RHYTHM / LEAD)", "DUAL IR LOADER", "OUTPUT" };
}

IronboundEditor::IronboundEditor (IronboundAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    lnf.setColour (juce::Slider::rotarySliderFillColourId, accent);
    lnf.setColour (juce::Slider::thumbColourId, textCol);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::TextButton::buttonColourId, panel.brighter (0.15f));
    lnf.setColour (juce::ToggleButton::tickColourId, accent);
    lnf.setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.1f));
    setLookAndFeel (&lnf);

    // Row 0: gate / boost
    addToggle ("gateOn", "Gate", 0);
    addToggle ("boostOn", "Boost", 0);
    addKnob ("input", "Input", 0);
    addKnob ("gateThresh", "Gate Thr", 0);
    addKnob ("gateRelease", "Gate Rel", 0);
    addKnob ("tight", "Tight", 0);
    addKnob ("boostDrive", "Drive", 0);
    addKnob ("boostTone", "Tone", 0);
    addKnob ("boostLevel", "Level", 0);

    // Row 1: amp
    addToggle ("lead", "Lead ch.", 1);
    addKnob ("gain", "Rhythm Gain", 1);
    addKnob ("leadGain", "Lead Gain", 1);
    addKnob ("leadVol", "Lead Vol", 1);
    addKnob ("bass", "Bass", 1);
    addKnob ("mid", "Mid", 1);
    addKnob ("treble", "Treble", 1);
    addKnob ("depth", "Depth", 1);
    addKnob ("presence", "Presence", 1);

    // Row 2: dual IR
    addToggle ("irBInvert", "Invert B", 2);
    addKnob ("irALevel", "A Level", 2);
    addKnob ("irALoCut", "A Lo Cut", 2);
    addKnob ("irBlend", "Blend A/B", 2);
    addKnob ("irBLoCut", "B Lo Cut", 2);
    addKnob ("irBLevel", "B Level", 2);
    setupSlot (0);
    setupSlot (1);

    // Row 3: output
    addToggle ("cabOn", "Cab / IR on", 3);
    addKnob ("loCut", "Lo Cut", 3);
    addKnob ("hiCut", "Hi Cut", 3);
    addKnob ("output", "Output", 3);

    // Presets
    const auto& presets = IronboundAudioProcessor::getPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
        presetBox.addItem (presets[(size_t) i].name, i + 1);
    presetBox.setTextWhenNothingSelected ("Factory presets...");
    presetBox.onChange = [this]
    {
        const int i = presetBox.getSelectedItemIndex();
        if (i >= 0)
            proc.applyPreset (i);
    };
    addAndMakeVisible (presetBox);

    setOpaque (true);
    refreshIRLabels();
    setSize (1000, 720);
    startTimerHz (30);
}

IronboundEditor::~IronboundEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void IronboundEditor::addKnob (const juce::String& id, const juce::String& name, int row)
{
    auto k = std::make_unique<Knob>();
    k->row = row;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
    k->label.setText (name, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setColour (juce::Label::textColourId, textCol);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->attach = std::make_unique<SliderAttachment> (proc.apvts, id, k->slider);
    knobs.push_back (std::move (k));
}

void IronboundEditor::addToggle (const juce::String& id, const juce::String& name, int row)
{
    auto t = std::make_unique<Toggle>();
    t->row = row;
    t->button.setButtonText (name);
    addAndMakeVisible (t->button);
    t->attach = std::make_unique<ButtonAttachment> (proc.apvts, id, t->button);
    toggles.push_back (std::move (t));
}

void IronboundEditor::setupSlot (int index)
{
    auto& s = slots[index];
    const juce::String letter = index == 0 ? "A" : "B";
    s.load.setButtonText ("Load IR " + letter + "...");
    s.clear.setButtonText ("Clear " + letter);
    s.name.setJustificationType (juce::Justification::centred);
    s.name.setColour (juce::Label::textColourId, textCol);
    s.name.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (s.load);
    addAndMakeVisible (s.clear);
    addAndMakeVisible (s.name);

    s.load.onClick = [this, index]
    {
        chooser = std::make_unique<juce::FileChooser> ("Select an impulse response for slot " + juce::String (index == 0 ? "A" : "B"),
                                                       juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                                       "*.wav;*.aif;*.aiff");

        // SafePointer: if the editor is closed while the dialog is still open, the callback must not touch a dead editor
        juce::Component::SafePointer<IronboundEditor> safeThis (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis, index] (const juce::FileChooser& fc)
                              {
                                  auto* ed = safeThis.getComponent();
                                  const auto f = fc.getResult();
                                  if (ed == nullptr || ! f.existsAsFile())
                                      return;

                                  if (ed->proc.loadIR (index, f))
                                      ed->refreshIRLabels();
                                  else
                                      ed->slots[index].name.setText ("Could not read that audio file", juce::dontSendNotification);
                              });
    };

    s.clear.onClick = [this, index] { proc.clearIR (index); refreshIRLabels(); };
}

void IronboundEditor::refreshIRLabels()
{
    for (int i = 0; i < 2; ++i)
        slots[i].name.setText (proc.getIRName (i), juce::dontSendNotification);
}

void IronboundEditor::timerCallback()
{
    // IR slots can change without a click here (project loaded by the host), so keep the labels in sync
    const int rev = proc.getIRRevision();
    if (rev != lastIRRevision)
    {
        lastIRRevision = rev;
        refreshIRLabels();
    }

    const float g = proc.gateMeter.load();
    if (std::abs (g - ledLevel) > 0.02f)
    {
        ledLevel = g;
        repaint (ledArea);
    }
}

void IronboundEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    g.setColour (accent);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("IRONBOUND", 18, 10, 300, 36, juce::Justification::centredLeft);
    g.setColour (textCol.withAlpha (0.6f));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("high-gain thrash amp + dual IR loader", 230, 14, 400, 30, juce::Justification::centredLeft);

    for (int i = 0; i < 4; ++i)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (sections[i].toFloat(), 8.0f);
        g.setColour (textCol.withAlpha (0.5f));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (sectionNames[i], sections[i].reduced (10, 4).removeFromTop (16), juce::Justification::centredLeft);
    }

    // Gate light: green = open, dark = closed
    auto led = ledArea.toFloat();
    auto dot = led.removeFromLeft (led.getHeight()).reduced (3.0f);
    g.setColour (juce::Colour (0xff2a2a2e));
    g.fillEllipse (dot);
    g.setColour (ledOn.withAlpha (juce::jlimit (0.0f, 1.0f, ledLevel)));
    g.fillEllipse (dot);
    g.setColour (textCol.withAlpha (0.7f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("gate open", led.toNearestInt().withTrimmedLeft (4), juce::Justification::centredLeft);
}

void IronboundEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto header = area.removeFromTop (44);
    presetBox.setBounds (header.removeFromRight (260).reduced (0, 8));

    const int rowH = area.getHeight() / 4;

    for (int row = 0; row < 4; ++row)
    {
        auto r = area.removeFromTop (rowH).reduced (0, 4);
        sections[row] = r;
        r = r.reduced (8);
        r.removeFromTop (18);

        if (row == 2)
        {
            auto colA = r.removeFromLeft (190).reduced (4, 2);
            auto colB = r.removeFromRight (190).reduced (4, 2);
            for (int i = 0; i < 2; ++i)
            {
                auto& col = (i == 0) ? colA : colB;
                slots[i].load.setBounds (col.removeFromTop (28).reduced (2));
                slots[i].clear.setBounds (col.removeFromTop (28).reduced (2));
                if (i == 1)
                    for (auto& t : toggles)
                        if (t->row == 2)
                            t->button.setBounds (col.removeFromTop (24));
                slots[i].name.setBounds (col);
            }
        }
        else
        {
            bool hasToggles = false;
            for (auto& t : toggles) if (t->row == row) hasToggles = true;
            if (hasToggles)
            {
                auto tcol = r.removeFromLeft (110);
                tcol.removeFromTop (10);
                for (auto& t : toggles)
                    if (t->row == row)
                        t->button.setBounds (tcol.removeFromTop (28));
                if (row == 0)
                    ledArea = tcol.removeFromTop (20);
            }
        }

        int count = 0;
        for (auto& k : knobs) if (k->row == row) ++count;
        const int w = r.getWidth() / juce::jmax (1, count);

        for (auto& k : knobs)
        {
            if (k->row != row) continue;
            auto kr = r.removeFromLeft (w);
            k->label.setBounds (kr.removeFromTop (18));
            k->slider.setBounds (kr.reduced (4, 0));
        }
    }
}
