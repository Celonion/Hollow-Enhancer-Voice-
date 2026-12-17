#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "VoiceFX.h"

class VoiceEnhancerProcessor : public juce::AudioProcessor {
public:
    VoiceEnhancerProcessor();
    const juce::String getName() const override { return "Voice Enhancer"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float v(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    bool b(const char* id) const { return v(id) > 0.5f; }
    juce::AudioProcessorValueTreeState apvts;
    vfx::Engine engine;
    int lastLatency = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoiceEnhancerProcessor)
};
