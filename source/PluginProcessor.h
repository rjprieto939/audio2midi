#pragma once

#include "AudioAnalysisThread.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <memory>

class PluginProcessor : public juce::AudioProcessor,
                        public juce::ChangeBroadcaster
{
public:
    enum class AnalysisState
    {
        idle,
        processing,
        ready,
        error
    };

    // Copia del estado para la UI (se lee en el hilo de mensajes)
    struct AnalysisStatus
    {
        AnalysisState state = AnalysisState::idle;
        juce::File audioFile;
        juce::File midiFile;
        juce::String message;
    };

    PluginProcessor();
    ~PluginProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // API para el editor (llamar SOLO desde el hilo de mensajes)

    // Lanza el análisis en segundo plano. Cancela uno anterior si lo hay.
    void loadAudioFile (const juce::File& file);

    bool canReadAudioFile (const juce::File& file) const;
    juce::String getSupportedExtensionsWildcard() const;

    AnalysisStatus getAnalysisStatus() const;
    bool isAnalysing() const noexcept { return analysisState.load() == AnalysisState::processing; }

    // Bloquea hasta que termine el análisis en curso (útil en tests)
    bool waitForAnalysisToFinish (int timeoutMs);

    juce::AudioFormatManager& getFormatManager() noexcept { return formatManager; }

private:
    static BusesProperties makeBusesProperties();
    void stopAnalysisThread();
    void handleAnalysisFinished (const audio2midi::AudioAnalysisThread::Result& result, int jobId);

    juce::AudioFormatManager formatManager;
    std::unique_ptr<audio2midi::AudioAnalysisThread> analysisThread;

    // Estado compartido entre el hilo de análisis y el hilo de mensajes.
    // processBlock NO lo toca, así que el lock nunca bloquea el audio.
    mutable juce::CriticalSection statusLock;
    AnalysisStatus status;
    std::atomic<AnalysisState> analysisState { AnalysisState::idle };
    std::atomic<int> currentJobId { 0 };
    juce::WaitableEvent analysisFinishedEvent { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
