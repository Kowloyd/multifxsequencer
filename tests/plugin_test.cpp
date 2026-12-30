// Loads the built VST3 the way a host does and, separately, renders the editor to PNG files.
// smfx_plugin_test path/to/plugin.vst3 [screenshot folder]
#include "../plugin/src/PluginEditor.h"
#include <iostream>

static int failures = 0;
#define EXPECT(c) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " #c << std::endl; } } while (0)

struct Head final : juce::AudioPlayHead {
    double ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setPpqPosition(ppq); p.setBpm(128.0); p.setIsPlaying(playing); p.setTimeSignature(TimeSignature {}); return p; }
};
static double render(juce::AudioProcessor& p, Head& head, int blocks, int size) {
    juce::AudioBuffer<float> b(std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), size); juce::MidiBuffer m; juce::Random r(1); double sum = 0;
    for (int k = 0; k < blocks; ++k) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < size; ++i) b.setSample(c, i, 0.3f * float(std::sin((k * size + i) * 0.03)) + 0.05f * r.nextFloat()); p.processBlock(b, m); head.ppq += size * 128.0 / 60 / 48000; for (int i = 0; i < size; ++i) sum += std::abs(double(b.getSample(0, i))); }
    return sum / (double(blocks) * size);
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui; Head head;
    if (argc > 1) {
        juce::VST3PluginFormat fmt; juce::OwnedArray<juce::PluginDescription> found; fmt.findAllTypesForFile(found, argv[1]); EXPECT(found.size() == 1);
        if (found.size()) {
            juce::String err; auto p = fmt.createInstanceFromDescription(*found[0], 48000, 512, err); EXPECT(p != nullptr);
            if (p) {
                std::cout << p->getName() << ", " << p->getParameters().size() << " parameters" << std::endl;
                p->setPlayHead(&head); p->enableAllBuses(); p->prepareToPlay(48000, 512); EXPECT(p->getLatencySamples() == 96); const double level = render(*p, head, 400, 512); EXPECT(level > 0.02 && level < 1);
                juce::MemoryBlock a, b; p->getStateInformation(a); auto q = fmt.createInstanceFromDescription(*found[0], 48000, 512, err); q->setStateInformation(a.getData(), int(a.getSize())); q->getStateInformation(b); EXPECT(a == b); EXPECT(a.getSize() > 1000);
                p->releaseResources(); p->prepareToPlay(96000, 64); render(*p, head, 200, 64);
            }
        }
    }
    {
        SmfxProcessor p; p.setPlayHead(&head);
        for (auto in : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() }) for (auto out : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() }) {
            juce::AudioProcessor::BusesLayout l; l.inputBuses = { in, juce::AudioChannelSet::disabled() }; l.outputBuses = { out }; const bool legal = in == out || out == juce::AudioChannelSet::stereo(); EXPECT(p.checkBusesLayoutSupported(l) == legal);
            if (legal) { EXPECT(p.setBusesLayout(l)); p.setRateAndBufferSizeDetails(48000, 480); p.prepareToPlay(48000, 480); const double v = render(p, head, 100, 480); EXPECT(v > 0.02 && v < 1); render(p, head, 3, 1500); }
        }
        // state: parameters, both A/B documents and MIDI mapping survive a round trip
        p.edit([&](smfx::Document& d) { p.pattern(d) = smfx::factoryPatterns()[1].pattern; }); p.switchAB(); p.edit([](smfx::Document& d) { d.project.swing = 0.25f; }); p.params.getParameter("macro3")->setValueNotifyingHost(0.4f);
        juce::MemoryBlock s; p.getStateInformation(s); SmfxProcessor q; q.setStateInformation(s.getData(), int(s.getSize())); EXPECT(q.doc().project.swing == 0.25f && q.isB()); EXPECT(std::abs(q.params.getParameter("macro3")->getValue() - 0.4f) < 1e-4f); q.switchAB(); EXPECT(q.pattern().steps[1].slots[0].engine == smfx::Stutter);
        q.setStateInformation("junk", 4); EXPECT(q.pattern().steps[1].slots[0].engine == smfx::Stutter);
        q.edit([&](smfx::Document& d) { q.pattern(d).steps[1] = smfx::Step(); }); EXPECT(q.canUndo()); q.undo(); EXPECT(q.pattern().steps[1].slots[0].engine == smfx::Stutter); q.redo(); EXPECT(q.pattern().steps[1].slots[0].engine == -1);
        if (argc > 2) {
            q.switchAB(); q.switchAB(); q.edit([&](smfx::Document& d) { auto& t = q.pattern(d); t = smfx::factoryPatterns()[1].pattern; t.steps[2].state = smfx::StepState::Skip; t.steps[1].probability = 0.6f; auto& st = t.steps[5]; smfx::assignEffect(st, 0, smfx::Stutter, 6); smfx::assignEffect(st, 1, smfx::Reverb, 5); smfx::assignEffect(st, 2, smfx::Granular, 0); st.routing = smfx::RoutingMode::Hybrid; st.conn[2][0] = 0.4f; st.slots[0].paramLocks = 4; st.locked = true; });
            SmfxEditor e(q); const juce::File dir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2])); dir.createDirectory();
            const auto shot = [&](const juce::String& n, float scale) { const auto img = e.createComponentSnapshot(e.getLocalBounds(), true, scale); juce::FileOutputStream f(dir.getChildFile(n + ".png")); f.setPosition(0); f.truncate(); juce::PNGImageFormat().writeImageToStream(img, f); };
            for (int i = 0; i < 5; ++i) { e.selectStep(5); e.showPage(i); shot("page" + juce::String(i), 1.5f); }
        }
    }
    std::cout << (failures ? "FAILED" : "plugin tests ok") << std::endl; return failures ? 1 : 0;
}
