#pragma once

#include "AudioToMidiAnalyzer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <functional>

namespace audio2midi
{
    // Hilo de trabajo: lee el archivo, lo pasa a mono 22050 Hz, ejecuta el
    // análisis y escribe el .mid temporal. Nunca toca el hilo de audio.
    class AudioAnalysisThread : public juce::Thread
    {
    public:
        struct Result
        {
            bool success = false;
            juce::String message;
            juce::File midiFile;
            int numNotes = 0;
            double durationSeconds = 0.0;
        };

        // Se invoca desde ESTE hilo al terminar (no desde el hilo de mensajes)
        using CompletionCallback = std::function<void (const Result&)>;

        AudioAnalysisThread (juce::AudioFormatManager& formatManager,
                             juce::File audioFile,
                             juce::File outputDirectory,
                             CompletionCallback onComplete);
        ~AudioAnalysisThread() override;

        void run() override;

        // Carpeta temporal donde se guardan los .mid generados
        static juce::File getDefaultOutputDirectory();

        // Utilidades públicas para poder testearlas por separado
        static juce::AudioBuffer<float> mixToMono (const juce::AudioBuffer<float>& input);
        static juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& monoInput,
                                                  double sourceRate,
                                                  double targetRate);

    private:
        bool readFileAsMono (juce::AudioBuffer<float>& destination, double& sampleRate, juce::String& error);
        Result process();

        juce::AudioFormatManager& formatManager;
        const juce::File audioFile;
        const juce::File outputDirectory;
        CompletionCallback onComplete;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioAnalysisThread)
    };
}
