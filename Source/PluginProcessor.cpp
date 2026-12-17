#include "PluginProcessor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using NR = juce::NormalisableRange<float>;

juce::AudioProcessorValueTreeState::ParameterLayout VoiceEnhancerProcessor::createLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* name, float lo, float hi, float def, const char* unit = "") {
        p.push_back(std::make_unique<APF>(juce::ParameterID{id, 1}, name, NR(lo, hi, 0.01f), def, juce::AudioParameterFloatAttributes().withLabel(unit)));
    };
    auto B = [&](const char* id, const char* name, bool def) { p.push_back(std::make_unique<APB>(juce::ParameterID{id, 1}, name, def)); };
    F("hpf", "Low Cut (20 = off)", 20, 300, 80, "Hz");
    B("nr_on", "Denoise On", true);      F("nr_amount", "Denoise Amount", 0, 30, 12, "dB"); F("nr_sens", "Denoise Sensitivity", 0.5f, 3.f, 1.2f);
    B("db_on", "DeBreath On", true);     F("db_energy", "DeBreath Energy", -64, 0, -45, "dB"); F("db_sens", "DeBreath Sensitivity", 0, 100, 50);
    F("db_red", "DeBreath Reduction", -80, 0, -18, "dB"); F("db_look", "DeBreath Lookahead (latency)", 20, 250, 150, "ms");
    F("db_fin", "DeBreath Fade In", 1, 100, 15, "ms"); F("db_fout", "DeBreath Fade Out", 5, 200, 40, "ms");
    B("ds_on", "DeEss On", true);        F("ds_freq", "DeEss Frequency", 3000, 12000, 6500, "Hz");
    F("ds_thr", "DeEss Threshold", -50, -5, -30, "dB"); F("ds_range", "DeEss Max Reduction", 0, 20, 8, "dB");
    B("lv_on", "Auto Leveler On", true); F("lv_target", "Leveler Target", -40, -6, -22, "dB"); F("lv_range", "Leveler Range", 0, 18, 9, "dB");
    B("cp_on", "Compressor On", true);   F("cp_thr", "Comp Threshold", -50, 0, -20, "dB"); F("cp_ratio", "Comp Ratio", 1, 10, 3);
    F("cp_att", "Comp Attack", 1, 100, 8, "ms"); F("cp_rel", "Comp Release", 20, 1000, 150, "ms"); F("cp_mk", "Comp Makeup", -12, 24, 3, "dB");
    F("lim", "Limiter Ceiling", -6, 0, -1, "dB"); F("gain", "Output Gain", -24, 24, 0, "dB");
    return {p.begin(), p.end()};
}

VoiceEnhancerProcessor::VoiceEnhancerProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout()) {}

bool VoiceEnhancerProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void VoiceEnhancerProcessor::prepareToPlay(double sr, int) { engine.prepare(sr); lastLatency = -1; }

void VoiceEnhancerProcessor::processBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer&) {
    juce::ScopedNoDenormals nd;
    vfx::Params p;
    p.hpf = v("hpf");
    p.nrOn = b("nr_on"); p.nrAmount = v("nr_amount"); p.nrSens = v("nr_sens");
    p.dbOn = b("db_on"); p.dbEnergy = v("db_energy"); p.dbSens = v("db_sens"); p.dbRed = v("db_red");
    p.dbLookMs = v("db_look"); p.dbFadeIn = v("db_fin"); p.dbFadeOut = v("db_fout");
    p.dsOn = b("ds_on"); p.dsFreq = v("ds_freq"); p.dsThr = v("ds_thr"); p.dsRange = v("ds_range");
    p.lvOn = b("lv_on"); p.lvTarget = v("lv_target"); p.lvRange = v("lv_range");
    p.cpOn = b("cp_on"); p.cpThr = v("cp_thr"); p.cpRatio = v("cp_ratio"); p.cpAtt = v("cp_att"); p.cpRel = v("cp_rel"); p.cpMakeup = v("cp_mk");
    p.limCeil = v("lim"); p.outGain = v("gain");
    const int lat = engine.latency(p);
    if (lat != lastLatency) { setLatencySamples(lat); lastLatency = lat; }
    const int nch = std::min(2, buf.getNumChannels());
    if (nch > 0) engine.process(buf.getArrayOfWritePointers(), nch, buf.getNumSamples(), p);
}

void VoiceEnhancerProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}
void VoiceEnhancerProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size)) if (xml->hasTagName(apvts.state.getType())) apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VoiceEnhancerProcessor(); }
