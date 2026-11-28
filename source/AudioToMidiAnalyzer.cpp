#include "AudioToMidiAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace audio2midi
{
    namespace
    {
        int secondsToTicks (double seconds)
        {
            const double quarterNotes = seconds * (kExportBpm / 60.0);
            return juce::roundToInt (quarterNotes * kTicksPerQuarterNote);
        }
    }

    std::vector<NoteEvent> analyzeAudioToMidi (const juce::AudioBuffer<float>& monoAudio,
                                               double sampleRate)
    {
        juce::ignoreUnused (sampleRate);

        // PLACEHOLDER — acorde de Do mayor de un compás (4 negras a 120 BPM = 2 s).
        // Si el audio es más corto, ajustamos la duración para que las notas
        // no sobrepasen el final del archivo.
        double durationSeconds = 2.0;

        if (sampleRate > 0.0 && monoAudio.getNumSamples() > 0)
        {
            const double audioSeconds = monoAudio.getNumSamples() / sampleRate;
            durationSeconds = std::clamp (audioSeconds, 0.25, 2.0);
        }

        return {
            { 60, 0.0, durationSeconds, 0.8f }, // C4
            { 64, 0.0, durationSeconds, 0.8f }, // E4
            { 67, 0.0, durationSeconds, 0.8f }, // G4
        };
    }

    juce::MidiFile createMidiFile (const std::vector<NoteEvent>& notes,
                                   const juce::String& trackName)
    {
        constexpr int channel = 1;

        juce::MidiMessageSequence track;

        // Metadatos: nombre de pista, tempo y compás 4/4
        auto nameEvent = juce::MidiMessage::textMetaEvent (3, trackName);
        nameEvent.setTimeStamp (0.0);
        track.addEvent (nameEvent);

        auto tempoEvent = juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / kExportBpm));
        tempoEvent.setTimeStamp (0.0);
        track.addEvent (tempoEvent);

        auto timeSigEvent = juce::MidiMessage::timeSignatureMetaEvent (4, 4);
        timeSigEvent.setTimeStamp (0.0);
        track.addEvent (timeSigEvent);

        int lastTick = 0;

        for (const auto& note : notes)
        {
            const int noteNumber = juce::jlimit (0, 127, note.midiNote);
            const int startTick = std::max (0, secondsToTicks (note.startSeconds));
            const int endTick = std::max (startTick + 1, secondsToTicks (note.endSeconds));
            const auto velocity = static_cast<juce::uint8> (juce::jlimit (1, 127, juce::roundToInt (note.velocity * 127.0f)));

            auto noteOn = juce::MidiMessage::noteOn (channel, noteNumber, velocity);
            noteOn.setTimeStamp (static_cast<double> (startTick));

            auto noteOff = juce::MidiMessage::noteOff (channel, noteNumber);
            noteOff.setTimeStamp (static_cast<double> (endTick));

            track.addEvent (noteOn);
            track.addEvent (noteOff);

            lastTick = std::max (lastTick, endTick);
        }

        track.updateMatchedPairs();

        auto endOfTrack = juce::MidiMessage::endOfTrack();
        endOfTrack.setTimeStamp (static_cast<double> (lastTick));
        track.addEvent (endOfTrack);

        juce::MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (kTicksPerQuarterNote);
        midiFile.addTrack (track);
        return midiFile;
    }

    bool writeMidiFile (const std::vector<NoteEvent>& notes,
                        const juce::File& destination,
                        const juce::String& trackName)
    {
        if (! destination.getParentDirectory().createDirectory())
            return false;

        if (destination.existsAsFile() && ! destination.deleteFile())
            return false;

        const auto midiFile = createMidiFile (notes, trackName);

        juce::FileOutputStream stream (destination);

        if (! stream.openedOk())
            return false;

        if (! midiFile.writeTo (stream, 1))
            return false;

        stream.flush();
        return stream.getStatus().wasOk();
    }
}
