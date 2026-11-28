#include "AudioAnalysisThread.h"

#include <array>
#include <cmath>
#include <memory>

namespace audio2midi
{
    namespace
    {
        // Límite de seguridad de memoria (~20 min de audio)
        constexpr double kMaxDurationSeconds = 20.0 * 60.0;
        constexpr int kReadChunkSize = 65536;
    }

    AudioAnalysisThread::AudioAnalysisThread (juce::AudioFormatManager& manager,
                                              juce::File fileToAnalyse,
                                              juce::File outputDir,
                                              CompletionCallback callback)
        : juce::Thread ("Audio2Midi analysis"),
          formatManager (manager),
          audioFile (std::move (fileToAnalyse)),
          outputDirectory (std::move (outputDir)),
          onComplete (std::move (callback))
    {
    }

    AudioAnalysisThread::~AudioAnalysisThread()
    {
        // Pide salir y espera; el propietario debería haberlo hecho ya
        stopThread (10000);
    }

    juce::File AudioAnalysisThread::getDefaultOutputDirectory()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Audio2Midi");
    }

    void AudioAnalysisThread::run()
    {
        const auto result = process();

        if (threadShouldExit())
            return;

        if (onComplete)
            onComplete (result);
    }

    AudioAnalysisThread::Result AudioAnalysisThread::process()
    {
        Result result;

        // 1) Leer y mezclar a mono
        juce::AudioBuffer<float> mono;
        double sourceRate = 0.0;
        juce::String error;

        if (! readFileAsMono (mono, sourceRate, error))
        {
            result.message = error;
            return result;
        }

        if (threadShouldExit())
            return result;

        // 2) Remuestrear a 22050 Hz (formato de Basic Pitch)
        auto analysisAudio = resample (mono, sourceRate, kAnalysisSampleRate);
        mono.setSize (0, 0); // liberar memoria cuanto antes

        if (threadShouldExit())
            return result;

        result.durationSeconds = analysisAudio.getNumSamples() / kAnalysisSampleRate;

        // 3) Análisis (placeholder; aquí irá Basic Pitch / ONNX Runtime)
        const auto notes = analyzeAudioToMidi (analysisAudio, kAnalysisSampleRate);

        if (threadShouldExit())
            return result;

        // 4) Escribir el .mid temporal con el nombre del audio
        const auto baseName = juce::File::createLegalFileName (audioFile.getFileNameWithoutExtension());
        const auto midiFile = outputDirectory.getChildFile (baseName + ".mid");

        if (! writeMidiFile (notes, midiFile, baseName))
        {
            result.message = "No se pudo escribir el archivo MIDI en " + midiFile.getFullPathName();
            return result;
        }

        result.success = true;
        result.midiFile = midiFile;
        result.numNotes = static_cast<int> (notes.size());
        result.message = juce::String (result.numNotes) + " notas detectadas";
        return result;
    }

    bool AudioAnalysisThread::readFileAsMono (juce::AudioBuffer<float>& destination,
                                              double& sampleRate,
                                              juce::String& error)
    {
        if (! audioFile.existsAsFile())
        {
            error = "El archivo no existe";
            return false;
        }

        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (audioFile));

        if (reader == nullptr)
        {
            error = "Formato de audio no soportado";
            return false;
        }

        sampleRate = reader->sampleRate;
        const auto numChannels = static_cast<int> (reader->numChannels);
        const auto totalSamples = reader->lengthInSamples;

        if (sampleRate <= 0.0 || numChannels <= 0 || totalSamples <= 0)
        {
            error = juce::String::fromUTF8 ("El archivo de audio está vacío o dañado");
            return false;
        }

        if (static_cast<double> (totalSamples) / sampleRate > kMaxDurationSeconds)
        {
            error = juce::String::fromUTF8 ("El audio es demasiado largo (máximo 20 minutos)");
            return false;
        }

        destination.setSize (1, static_cast<int> (totalSamples));
        destination.clear();

        juce::AudioBuffer<float> chunk (numChannels, kReadChunkSize);
        const float channelGain = 1.0f / static_cast<float> (numChannels);

        for (juce::int64 position = 0; position < totalSamples; position += kReadChunkSize)
        {
            if (threadShouldExit())
                return false;

            const auto numToRead = static_cast<int> (juce::jmin<juce::int64> (kReadChunkSize, totalSamples - position));

            chunk.clear();

            if (! reader->read (&chunk, 0, numToRead, position, true, true))
            {
                error = "Error leyendo el archivo de audio";
                return false;
            }

            for (int ch = 0; ch < numChannels; ++ch)
                destination.addFrom (0, static_cast<int> (position), chunk, ch, 0, numToRead, channelGain);
        }

        return true;
    }

    juce::AudioBuffer<float> AudioAnalysisThread::mixToMono (const juce::AudioBuffer<float>& input)
    {
        const int numChannels = input.getNumChannels();
        const int numSamples = input.getNumSamples();

        juce::AudioBuffer<float> mono (1, numSamples);
        mono.clear();

        if (numChannels == 0)
            return mono;

        const float gain = 1.0f / static_cast<float> (numChannels);

        for (int ch = 0; ch < numChannels; ++ch)
            mono.addFrom (0, 0, input, ch, 0, numSamples, gain);

        return mono;
    }

    juce::AudioBuffer<float> AudioAnalysisThread::resample (const juce::AudioBuffer<float>& monoInput,
                                                            double sourceRate,
                                                            double targetRate)
    {
        jassert (monoInput.getNumChannels() >= 1);

        const int numInput = monoInput.getNumSamples();

        if (numInput == 0 || sourceRate <= 0.0 || targetRate <= 0.0)
            return juce::AudioBuffer<float> (1, 0);

        if (std::abs (sourceRate - targetRate) < 1.0e-6)
        {
            juce::AudioBuffer<float> copy (1, numInput);
            copy.copyFrom (0, 0, monoInput, 0, 0, numInput);
            return copy;
        }

        const double ratio = sourceRate / targetRate; // muestras de entrada por muestra de salida
        constexpr int padding = 256;                  // cola para el kernel del interpolador

        juce::AudioBuffer<float> work (1, numInput + padding);
        work.clear();
        work.copyFrom (0, 0, monoInput, 0, 0, numInput);

        // Anti-aliasing al bajar de frecuencia: Butterworth de 8º orden
        // (4 biquads en cascada) con corte al 45 % de la nueva frecuencia
        if (ratio > 1.0)
        {
            const double cutoff = targetRate * 0.45;
            constexpr std::array<double, 4> butterworthQ { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };

            for (const auto q : butterworthQ)
            {
                juce::IIRFilter filter;
                filter.setCoefficients (juce::IIRCoefficients::makeLowPass (sourceRate, cutoff, q));
                filter.processSamples (work.getWritePointer (0), numInput);
            }
        }

        const int numOutput = juce::jmax (1, static_cast<int> (std::floor (numInput / ratio)));

        juce::AudioBuffer<float> output (1, numOutput);
        output.clear();

        juce::WindowedSincInterpolator interpolator;
        interpolator.reset();
        interpolator.process (ratio, work.getReadPointer (0), output.getWritePointer (0), numOutput);

        return output;
    }
}
