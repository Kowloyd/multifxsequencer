#pragma once
#include "smfx/Engine.h"
#include "smfx/Presets.h"
#include <juce_audio_utils/juce_audio_utils.h>

// Bridges the framework-independent engine to JUCE: buses, host parameters, transport, state.
class SmfxProcessor final : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer, private juce::AsyncUpdater {
public:
    SmfxProcessor();
    ~SmfxProcessor() override;

    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { render(b, m); }
    void processBlock(juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { render(b, m); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sequenced Multi-FX"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return params.getParameter("bypass"); }

    // ---- Document access, message thread ----
    const smfx::Document& doc() const { return *slots_[active_]; }
    smfx::Pattern& pattern(smfx::Document& d) const { return d.project.patterns[d.project.current]; }
    const smfx::Pattern& pattern() const { return doc().project.patterns[doc().project.current]; }
    void snapshot();                                            // push an undo point
    void edit(const std::function<void(smfx::Document&)>&, bool undoable = true);
    void undo(); void redo();
    bool canUndo() const { return history_.canUndo(); }
    bool canRedo() const { return history_.canRedo(); }
    void switchAB(); void copyAB();
    bool isB() const { return active_ == 1; }

    // ---- MIDI learn ----
    void learn(const juce::String& paramId);                    // the next CC is bound to this parameter
    void unlearn(const juce::String& paramId);
    int learnedCC(const juce::String& paramId) const;
    juce::String learning() const { return learnId_; }

    juce::AudioProcessorValueTreeState params;
    smfx::Engine engine;
    smfx::PresetLibrary library;
    juce::AudioProcessLoadMeasurer load;
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    template <class T> void render(juce::AudioBuffer<T>&, juce::MidiBuffer&);
    void publish();
    void timerCallback() override;
    void handleAsyncUpdate() override;

    juce::CriticalSection lock_;                                // guards the documents; never taken on the audio thread
    std::unique_ptr<smfx::Document> slots_[2]; int active_ = 0;
    smfx::UndoHistory<smfx::Document> history_ { 30 };
    std::vector<double> buf_[6]; std::vector<smfx::MidiEvent> midi_;
    std::atomic<float>*pIn_, *pOut_, *pMix_, *pTail_, *pBpm_, *pSync_, *pPlay_, *pNotes_, *pLimit_, *pPattern_, *pBypass_, *pMacro_[smfx::kMacros], *pOn_[smfx::kSteps], *pLevel_[smfx::kSteps];
    std::atomic<int> ccValue_[128], lastCC_ { -1 }; int ccSeen_[128]; juce::String ccMap_[128], learnId_;
};
