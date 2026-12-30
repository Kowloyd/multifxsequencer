#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace smfx;

static std::filesystem::path presetFolder() {
    const auto f = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile("Application Support")
#endif
        .getChildFile("SequencedMultiFX").getChildFile("Presets");
    const std::string s = f.getFullPathName().toStdString();
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

juce::AudioProcessorValueTreeState::ParameterLayout SmfxProcessor::layout() {
    using namespace juce; AudioProcessorValueTreeState::ParameterLayout l;
    const auto f = [&](const String& id, const String& name, float lo, float hi, float def, const String& unit, float skewMid = 0) {
        NormalisableRange<float> r(lo, hi); if (skewMid > 0) r.setSkewForCentre(skewMid);
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel(unit).withStringFromValueFunction([](float v, int) { return String(v, std::abs(v) < 10 ? 2 : 1); })));
    };
    const auto b = [&](const String& id, const String& name, bool def) { l.add(std::make_unique<AudioParameterBool>(ParameterID { id, 1 }, name, def)); };
    f("in", "Input", -24, 24, 0, "dB"); f("out", "Output", -48, 12, 0, "dB"); f("mix", "Master Mix", 0, 100, 100, "%"); f("tail", "Tail", 0, 10, 1.5f, "s", 1.5f); f("bpm", "Internal BPM", 20, 300, 120, "BPM");
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "sync", 1 }, "Clock", StringArray { "Host", "Internal", "MIDI Clock" }, 0));
    b("play", "Internal Play", false); b("notes", "MIDI Note Trigger", true); b("limit", "Safety Limiter", true); b("bypass", "Bypass", false);
    StringArray pats { "Edit / Chain" }; for (int i = 1; i <= kPatterns; ++i) pats.add("Pattern " + String(i));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "pattern", 1 }, "Pattern Select", pats, 0));
    for (int i = 1; i <= kMacros; ++i) f("macro" + String(i), "Macro " + String(i), 0, 1, 0, "");
    for (int i = 1; i <= kSteps; ++i) b("on" + String(i), "Step " + String(i) + " On", true);
    for (int i = 1; i <= kSteps; ++i) f("level" + String(i), "Step " + String(i) + " Level", 0, 1, 1, "");
    return l;
}

SmfxProcessor::SmfxProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true).withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      params(*this, nullptr, "PARAMS", layout()), library(presetFolder()) {
    for (auto& s : slots_) { s = std::make_unique<Document>(); s->project.patterns[0] = factoryPatterns()[0].pattern; s->presetName = factoryPatterns()[0].name; }
    const auto raw = [&](const juce::String& id) { return params.getRawParameterValue(id); };
    pIn_ = raw("in"); pOut_ = raw("out"); pMix_ = raw("mix"); pTail_ = raw("tail"); pBpm_ = raw("bpm"); pSync_ = raw("sync"); pPlay_ = raw("play"); pNotes_ = raw("notes"); pLimit_ = raw("limit"); pPattern_ = raw("pattern"); pBypass_ = raw("bypass");
    for (int i = 0; i < kMacros; ++i) pMacro_[i] = raw("macro" + juce::String(i + 1));
    for (int i = 0; i < kSteps; ++i) { pOn_[i] = raw("on" + juce::String(i + 1)); pLevel_[i] = raw("level" + juce::String(i + 1)); }
    for (int i = 0; i < 128; ++i) { ccValue_[i] = -1; ccSeen_[i] = -1; }
    midi_.reserve(4096);
    engine.publish(doc().project); setLatencySamples(engine.latency());
    startTimerHz(40);
}
SmfxProcessor::~SmfxProcessor() { stopTimer(); cancelPendingUpdate(); }

void SmfxProcessor::prepareToPlay(double sr, int block) {
    const juce::ScopedLock sl(lock_);
    for (auto& b : buf_) b.assign(size_t(std::max(block, 64)), 0.0);
    engine.prepare(sr); engine.publish(doc().project);
    load.reset(sr, block);
    setLatencySamples(engine.latency());
}
bool SmfxProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet(), side = l.getChannelSet(true, 1);
    return (out == stereo || out == mono) && (in == out || (in == mono && out == stereo)) && (side.isDisabled() || side == mono || side == stereo);
}
double SmfxProcessor::getTailLengthSeconds() const { return double(pTail_->load()) + 0.2; }

template <class T> void SmfxProcessor::render(juce::AudioBuffer<T>& b, juce::MidiBuffer& mb) {
    juce::ScopedNoDenormals nd;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timer(load, b.getNumSamples());
    GlobalParams g; HostInfo h;
    const bool bypass = pBypass_->load() > 0.5f;
    g.inputGain = bypass ? 1 : dbToGain(double(pIn_->load())); g.outputGain = bypass ? 1 : dbToGain(double(pOut_->load())); g.mix = bypass ? 0 : double(pMix_->load()) * 0.01;
    g.limiter = !bypass && pLimit_->load() > 0.5f; g.tailSeconds = double(pTail_->load()); g.internalBpm = double(pBpm_->load()); g.sync = SyncSource(int(pSync_->load())); g.internalPlay = pPlay_->load() > 0.5f; g.noteTrigger = pNotes_->load() > 0.5f; g.pattern = int(pPattern_->load()) - 1;
    for (int i = 0; i < kMacros; ++i) g.macros[i] = double(pMacro_[i]->load());
    for (int i = 0; i < kSteps; ++i) { g.stepOn[i] = pOn_[i]->load() > 0.5f; g.stepLevel[i] = double(pLevel_[i]->load()); }
    if (wrapperType != wrapperType_Standalone) if (auto* ph = getPlayHead()) if (const auto pos = ph->getPosition()) {
        h.valid = true; h.playing = pos->getIsPlaying(); h.bpm = pos->getBpm().orFallback(120.0);
        if (const auto q = pos->getPpqPosition()) h.ppq = *q; else h.ppq = pos->getTimeInSeconds().orFallback(0.0) * h.bpm / 60.0;
    }
    midi_.clear();
    for (const auto m : mb) if (m.numBytes >= 1 && m.numBytes <= 3 && midi_.size() < midi_.capacity()) {
        midi_.push_back({ m.samplePosition, m.data[0], m.numBytes > 1 ? m.data[1] : uint8_t(0), m.numBytes > 2 ? m.data[2] : uint8_t(0) });
        if ((m.data[0] & 0xF0) == 0xB0 && m.numBytes == 3) { ccValue_[m.data[1] & 127].store(m.data[2] & 127); lastCC_.store(m.data[1] & 127); }
    }
    const auto in = getBusBuffer(b, true, 0); auto out = getBusBuffer(b, false, 0);
    const bool side = getBusCount(true) > 1 && getBus(true, 1)->isEnabled(); const auto sc = side ? getBusBuffer(b, true, 1) : juce::AudioBuffer<T>();
    const int total = b.getNumSamples(), cap = int(buf_[0].size()), ni = in.getNumChannels(), no = out.getNumChannels(); size_t ev = 0;
    for (int at = 0; at < total && no > 0;) { // hosts may exceed the announced block size
        const int n = std::min(cap, total - at);
        for (int c = 0; c < 2; ++c) {
            const T* s = ni > 0 ? in.getReadPointer(std::min(c, ni - 1), at) : nullptr;
            for (int i = 0; i < n; ++i) buf_[size_t(c)][size_t(i)] = s ? double(s[i]) : 0.0;
            if (side && sc.getNumChannels() > 0) { const T* k = sc.getReadPointer(std::min(c, sc.getNumChannels() - 1), at); for (int i = 0; i < n; ++i) buf_[size_t(2 + c)][size_t(i)] = double(k[i]); }
        }
        const size_t first = ev; while (ev < midi_.size() && midi_[ev].offset < at + n) { midi_[ev].offset -= at; ++ev; }
        engine.process(buf_[0].data(), buf_[1].data(), side ? buf_[2].data() : nullptr, side ? buf_[3].data() : nullptr, buf_[4].data(), buf_[5].data(), n, g, h, midi_.data() + first, int(ev - first));
        for (int c = 0; c < no; ++c) { T* d = out.getWritePointer(c, at); for (int i = 0; i < n; ++i) d[i] = T(no == 1 ? 0.5 * (buf_[4][size_t(i)] + buf_[5][size_t(i)]) : buf_[size_t(4 + std::min(c, 1))][size_t(i)]); }
        if (h.playing) h.ppq += n * h.bpm / 60.0 / getSampleRate();
        at += n;
    }
}

// ---- Document ----
void SmfxProcessor::publish() { engine.publish(doc().project); triggerAsyncUpdate(); }
void SmfxProcessor::handleAsyncUpdate() { if (engine.latency() != getLatencySamples()) setLatencySamples(engine.latency()); sendChangeMessage(); }
void SmfxProcessor::snapshot() { history_.push(doc()); }
void SmfxProcessor::edit(const std::function<void(Document&)>& f, bool undoable) {
    const juce::ScopedLock sl(lock_); if (undoable) snapshot();
    f(*slots_[active_]); sanitise(slots_[active_]->project); publish();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}
void SmfxProcessor::undo() { const juce::ScopedLock sl(lock_); if (history_.undo(*slots_[active_])) publish(); }
void SmfxProcessor::redo() { const juce::ScopedLock sl(lock_); if (history_.redo(*slots_[active_])) publish(); }
void SmfxProcessor::switchAB() { const juce::ScopedLock sl(lock_); active_ ^= 1; publish(); }
void SmfxProcessor::copyAB() { const juce::ScopedLock sl(lock_); *slots_[active_ ^ 1] = *slots_[active_]; }

void SmfxProcessor::getStateInformation(juce::MemoryBlock& mb) {
    const juce::ScopedLock sl(lock_);
    juce::ValueTree root("SMFX"); root.setProperty("version", 1, nullptr); root.setProperty("active", active_, nullptr);
    root.appendChild(params.copyState(), nullptr);
    for (int i = 0; i < 2; ++i) { juce::ValueTree d("DOC"); d.setProperty("text", juce::String::fromUTF8(saveDocument(*slots_[i]).c_str()), nullptr); root.appendChild(d, nullptr); }
    for (int i = 0; i < 128; ++i) if (ccMap_[i].isNotEmpty()) { juce::ValueTree c("CC"); c.setProperty("n", i, nullptr); c.setProperty("id", ccMap_[i], nullptr); root.appendChild(c, nullptr); }
    if (auto xml = root.createXml()) copyXmlToBinary(*xml, mb);
}
void SmfxProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size); if (!xml) return;
    const auto root = juce::ValueTree::fromXml(*xml); if (!root.hasType("SMFX")) return;
    if (const auto p = root.getChildWithName(params.state.getType()); p.isValid()) params.replaceState(p.createCopy());
    const juce::ScopedLock sl(lock_); int n = 0;
    for (auto& m : ccMap_) m.clear();
    for (const auto c : root) {
        if (c.hasType("DOC") && n < 2) loadDocument(c["text"].toString().toStdString(), *slots_[n++]);
        if (c.hasType("CC")) if (const int i = c["n"]; i >= 0 && i < 128) ccMap_[i] = c["id"].toString();
    }
    active_ = juce::jlimit(0, 1, int(root["active"])); publish();
}

// ---- MIDI learn: the audio thread only stores CC values, parameters move on the message thread ----
void SmfxProcessor::learn(const juce::String& id) { lastCC_ = -1; learnId_ = id; }
void SmfxProcessor::unlearn(const juce::String& id) { const juce::ScopedLock sl(lock_); for (auto& m : ccMap_) if (m == id) m.clear(); if (learnId_ == id) learnId_.clear(); }
int SmfxProcessor::learnedCC(const juce::String& id) const { for (int i = 0; i < 128; ++i) if (ccMap_[i] == id) return i; return -1; }
void SmfxProcessor::timerCallback() {
    if (learnId_.isNotEmpty()) if (const int cc = lastCC_.exchange(-1); cc >= 0) { const auto id = learnId_; unlearn(id); const juce::ScopedLock sl(lock_); ccMap_[cc] = id; learnId_.clear(); }
    for (int i = 0; i < 128; ++i) if (const int v = ccValue_[i].load(); v != ccSeen_[i]) { ccSeen_[i] = v; if (v >= 0 && ccMap_[i].isNotEmpty()) if (auto* p = params.getParameter(ccMap_[i])) p->setValueNotifyingHost(float(v) / 127.0f); }
}

juce::AudioProcessorEditor* SmfxProcessor::createEditor() { return new SmfxEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SmfxProcessor(); }
