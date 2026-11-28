#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// En la app independiente (.exe / .app) no hace falta entrada de audio: el
// audio llega como archivo. Sin entrada, JUCE no pide micrófono ni muestra
// el aviso de "entrada silenciada para evitar realimentación".
PluginProcessor::BusesProperties PluginProcessor::makeBusesProperties()
{
    const bool isStandalone = juce::PluginHostType::getPluginLoadedAs()
                              == juce::AudioProcessor::wrapperType_Standalone;

    auto buses = BusesProperties();

    if (! isStandalone)
        buses = buses.withInput ("Input", juce::AudioChannelSet::stereo(), true);

    return buses.withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

PluginProcessor::PluginProcessor()
    : AudioProcessor (makeBusesProperties())
{
    // WAV, AIFF, FLAC, Ogg y (con JUCE_USE_MP3AUDIOFORMAT=1) MP3
    formatManager.registerBasicFormats();

    // Sin análisis en curso: cualquier espera debe volver inmediatamente
    analysisFinishedEvent.signal();
}

PluginProcessor::~PluginProcessor()
{
    stopAnalysisThread();
    removeAllChangeListeners();
}

//==============================================================================
const juce::String PluginProcessor::getName() const
{
    return JucePlugin_Name;
}

bool PluginProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool PluginProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool PluginProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double PluginProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int PluginProcessor::getNumPrograms()
{
    return 1; // algunos hosts fallan con 0 programas
}

int PluginProcessor::getCurrentProgram()
{
    return 0;
}

void PluginProcessor::setCurrentProgram (int index)
{
    juce::ignoreUnused (index);
}

const juce::String PluginProcessor::getProgramName (int index)
{
    juce::ignoreUnused (index);
    // El validador VST3 de Steinberg falla si el programa no tiene nombre
    return "Default";
}

void PluginProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

//==============================================================================
void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (sampleRate, samplesPerBlock);
}

void PluginProcessor::releaseResources()
{
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    // Sin entrada (app independiente): cualquier salida mono/estéreo vale
    const auto mainIn = layouts.getMainInputChannelSet();

    if (mainIn.isDisabled())
        return true;

    // Entrada y salida con el mismo layout (passthrough)
    return mainOut == mainIn;
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    // El análisis ocurre fuera de este hilo: aquí solo dejamos pasar el audio.
    juce::ScopedNoDenormals noDenormals;

    const auto totalNumInputChannels = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    // De momento no emitimos MIDI en tiempo real; el MIDI se entrega como archivo
    midiMessages.clear();
}

//==============================================================================
bool PluginProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

//==============================================================================
void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto current = getAnalysisStatus();

    juce::ValueTree state ("Audio2MidiState");
    state.setProperty ("audioFile", current.audioFile.getFullPathName(), nullptr);
    state.setProperty ("midiFile", current.state == AnalysisState::ready ? current.midiFile.getFullPathName() : juce::String(), nullptr);

    juce::MemoryOutputStream stream (destData, false);
    state.writeToStream (stream);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const auto state = juce::ValueTree::readFromData (data, static_cast<size_t> (sizeInBytes));

    if (! state.isValid() || ! state.hasType ("Audio2MidiState"))
        return;

    const auto audioPath = state.getProperty ("audioFile").toString();
    const auto midiPath = state.getProperty ("midiFile").toString();

    // Solo restauramos rutas absolutas válidas; el .mid temporal puede haberse borrado
    if (! juce::File::isAbsolutePath (midiPath))
        return;

    const juce::File midiFile (midiPath);

    if (! midiFile.existsAsFile() || isAnalysing())
        return;

    {
        const juce::ScopedLock sl (statusLock);
        status.state = AnalysisState::ready;
        status.audioFile = juce::File::isAbsolutePath (audioPath) ? juce::File (audioPath) : juce::File();
        status.midiFile = midiFile;
        status.message = juce::String::fromUTF8 ("MIDI restaurado de la sesión");
    }

    analysisState = AnalysisState::ready;
    sendChangeMessage();
}

//==============================================================================
bool PluginProcessor::canReadAudioFile (const juce::File& file) const
{
    if (! file.existsAsFile())
        return false;

    for (int i = 0; i < formatManager.getNumKnownFormats(); ++i)
        if (auto* format = formatManager.getKnownFormat (i))
            if (format->canHandleFile (file))
                return true;

    return false;
}

juce::String PluginProcessor::getSupportedExtensionsWildcard() const
{
    return formatManager.getWildcardForAllFormats();
}

PluginProcessor::AnalysisStatus PluginProcessor::getAnalysisStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return status;
}

void PluginProcessor::loadAudioFile (const juce::File& file)
{
    stopAnalysisThread();

    const int jobId = ++currentJobId;

    {
        const juce::ScopedLock sl (statusLock);
        status.state = AnalysisState::processing;
        status.audioFile = file;
        status.midiFile = juce::File();
        status.message = "Analizando...";
    }

    analysisState = AnalysisState::processing;
    analysisFinishedEvent.reset();
    sendChangeMessage();

    analysisThread = std::make_unique<audio2midi::AudioAnalysisThread> (
        formatManager,
        file,
        audio2midi::AudioAnalysisThread::getDefaultOutputDirectory(),
        [this, jobId] (const audio2midi::AudioAnalysisThread::Result& result) {
            handleAnalysisFinished (result, jobId);
        });

    if (! analysisThread->startThread())
    {
        audio2midi::AudioAnalysisThread::Result failed;
        failed.message = juce::String::fromUTF8 ("No se pudo iniciar el hilo de análisis");
        handleAnalysisFinished (failed, jobId);
    }
}

bool PluginProcessor::waitForAnalysisToFinish (int timeoutMs)
{
    return analysisFinishedEvent.wait (timeoutMs);
}

void PluginProcessor::stopAnalysisThread()
{
    if (analysisThread == nullptr)
        return;

    analysisThread->signalThreadShouldExit();
    analysisThread->stopThread (10000);
    analysisThread.reset();

    // Si un trabajo se canceló a medias, no dejamos la UI en "Analizando..."
    if (analysisState.load() == AnalysisState::processing)
    {
        {
            const juce::ScopedLock sl (statusLock);
            status.state = AnalysisState::idle;
            status.message = juce::String::fromUTF8 ("Análisis cancelado");
        }

        analysisState = AnalysisState::idle;
        analysisFinishedEvent.signal();
    }
}

// Se llama desde el hilo de análisis
void PluginProcessor::handleAnalysisFinished (const audio2midi::AudioAnalysisThread::Result& result, int jobId)
{
    if (jobId != currentJobId.load())
        return; // resultado de un trabajo antiguo

    const auto newState = result.success ? AnalysisState::ready : AnalysisState::error;

    {
        const juce::ScopedLock sl (statusLock);
        status.state = newState;
        status.midiFile = result.success ? result.midiFile : juce::File();
        status.message = result.message;
    }

    analysisState = newState;
    analysisFinishedEvent.signal();

    // Asíncrono y seguro desde cualquier hilo: el editor se entera en el hilo de mensajes
    sendChangeMessage();
}

//==============================================================================
// Punto de entrada que usan los wrappers de JUCE (VST3, Standalone...)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
