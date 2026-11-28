#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <vector>

namespace audio2midi
{
    // Basic Pitch trabaja con audio mono a 22050 Hz
    constexpr double kAnalysisSampleRate = 22050.0;

    // Tempo con el que se escriben los ticks del .mid. Basic Pitch devuelve
    // tiempos en segundos; a 120 BPM 1 negra = 0,5 s.
    constexpr double kExportBpm = 120.0;
    constexpr int kTicksPerQuarterNote = 960;

    // Una nota detectada (formato equivalente a la salida de Basic Pitch)
    struct NoteEvent
    {
        int midiNote = 60;           // 0..127
        double startSeconds = 0.0;
        double endSeconds = 0.0;
        float velocity = 0.8f;       // 0..1
    };

    // Analiza audio mono a kAnalysisSampleRate y devuelve las notas detectadas.
    // PLACEHOLDER: por ahora devuelve un acorde de Do mayor (C4, E4, G4).
    // Aquí se integrará el modelo ONNX de Basic Pitch en la siguiente fase.
    std::vector<NoteEvent> analyzeAudioToMidi (const juce::AudioBuffer<float>& monoAudio,
                                               double sampleRate);

    // Construye un juce::MidiFile (tipo 1, una pista) a partir de las notas
    juce::MidiFile createMidiFile (const std::vector<NoteEvent>& notes,
                                   const juce::String& trackName);

    // Escribe las notas en un archivo .mid (sobrescribe si existe)
    bool writeMidiFile (const std::vector<NoteEvent>& notes,
                        const juce::File& destination,
                        const juce::String& trackName);
}
