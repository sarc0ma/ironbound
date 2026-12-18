#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class IronboundEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit IronboundEditor (IronboundAudioProcessor&);
    ~IronboundEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob   { juce::Slider slider; juce::Label label; std::unique_ptr<SliderAttachment> attach; int row = 0; };
    struct Toggle { juce::ToggleButton button; std::unique_ptr<ButtonAttachment> attach; int row = 0; };
    struct IRSlot { juce::TextButton load, clear; juce::Label name; };

    void addKnob   (const juce::String& id, const juce::String& name, int row);
    void addToggle (const juce::String& id, const juce::String& name, int row);
    void setupSlot (int index);
    void refreshIRLabels();
    void timerCallback() override;

    juce::LookAndFeel_V4 lnf;
    IronboundAudioProcessor& proc;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Toggle>> toggles;
    IRSlot slots[2];
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ComboBox presetBox;

    juce::Rectangle<int> sections[4], ledArea;
    float ledLevel = 1.0f;
    int lastIRRevision = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IronboundEditor)
};
