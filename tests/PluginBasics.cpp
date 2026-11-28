#include <AudioAnalysisThread.h>
#include <AudioToMidiAnalyzer.h>
#include <PluginEditor.h>
#include <PluginProcessor.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <memory>

namespace
{
    // Escribe un WAV estéreo de prueba con un seno de 440 Hz
    juce::File writeTestWav (const juce::File& destination, double sampleRate, double seconds)
    {
        destination.deleteFile();

        const int numSamples = static_cast<int> (sampleRate * seconds);
        juce::AudioBuffer<float> buffer (2, numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto sample = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 440.0f * static_cast<float> (i) / static_cast<float> (sampleRate));
            buffer.setSample (0, i, sample);
            buffer.setSample (1, i, sample);
        }

        juce::WavAudioFormat wav;
        auto fileStream = std::make_unique<juce::FileOutputStream> (destination);
        REQUIRE (fileStream->openedOk());

        std::unique_ptr<juce::OutputStream> stream (std::move (fileStream));
        const auto options = juce::AudioFormatWriterOptions{}
                                 .withSampleRate (sampleRate)
                                 .withNumChannels (2)
                                 .withBitsPerSample (16);

        // Si tiene éxito, el writer pasa a ser el dueño del stream
        auto writer = wav.createWriterFor (stream, options);
        REQUIRE (writer != nullptr);

        REQUIRE (writer->writeFromAudioSampleBuffer (buffer, 0, numSamples));
        return destination;
    }

    juce::File testDirectory()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Audio2MidiTests");
        dir.createDirectory();
        return dir;
    }
}

TEST_CASE ("Plugin instance", "[instance]")
{
    PluginProcessor testPlugin;

    SECTION ("name")
    {
        CHECK_THAT (testPlugin.getName().toStdString(), Catch::Matchers::Equals ("Audio 2 MIDI"));
    }

    SECTION ("MIDI configuration")
    {
        CHECK_FALSE (testPlugin.acceptsMidi());
        CHECK (testPlugin.producesMidi());
        CHECK_FALSE (testPlugin.isMidiEffect());
    }

    SECTION ("program name")
    {
        CHECK (testPlugin.getProgramName (0).isNotEmpty());
    }

    SECTION ("MP3 support is compiled in")
    {
        CHECK (testPlugin.getSupportedExtensionsWildcard().containsIgnoreCase ("mp3"));
        CHECK (testPlugin.getSupportedExtensionsWildcard().containsIgnoreCase ("wav"));
        CHECK (testPlugin.getSupportedExtensionsWildcard().containsIgnoreCase ("aif"));
    }
}

TEST_CASE ("Editor can be created", "[editor]")
{
    PluginProcessor testPlugin;
    std::unique_ptr<juce::AudioProcessorEditor> editor (testPlugin.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() > 0);
    testPlugin.editorBeingDeleted (editor.get());
}

TEST_CASE ("Placeholder analysis creates a C major chord", "[analysis]")
{
    juce::AudioBuffer<float> audio (1, static_cast<int> (audio2midi::kAnalysisSampleRate * 3.0));
    audio.clear();

    const auto notes = audio2midi::analyzeAudioToMidi (audio, audio2midi::kAnalysisSampleRate);

    REQUIRE (notes.size() == 3);
    CHECK (notes[0].midiNote == 60);
    CHECK (notes[1].midiNote == 64);
    CHECK (notes[2].midiNote == 67);
}

TEST_CASE ("MIDI file export", "[midi]")
{
    const auto notes = audio2midi::analyzeAudioToMidi (juce::AudioBuffer<float> (1, 44100), audio2midi::kAnalysisSampleRate);
    const auto file = testDirectory().getChildFile ("export_test.mid");

    REQUIRE (audio2midi::writeMidiFile (notes, file, "export_test"));
    REQUIRE (file.existsAsFile());

    juce::FileInputStream input (file);
    REQUIRE (input.openedOk());

    juce::MidiFile midi;
    REQUIRE (midi.readFrom (input));
    REQUIRE (midi.getNumTracks() == 1);
    CHECK (midi.getTimeFormat() == audio2midi::kTicksPerQuarterNote);

    int noteOns = 0;
    const auto* track = midi.getTrack (0);

    for (const auto* event : *track)
        if (event->message.isNoteOn())
            ++noteOns;

    CHECK (noteOns == 3);
    file.deleteFile();
}

TEST_CASE ("Resampling to 22050 Hz", "[dsp]")
{
    juce::AudioBuffer<float> stereo (2, 44100);
    stereo.clear();

    for (int i = 0; i < stereo.getNumSamples(); ++i)
    {
        stereo.setSample (0, i, 1.0f);
        stereo.setSample (1, i, 0.0f);
    }

    const auto mono = audio2midi::AudioAnalysisThread::mixToMono (stereo);
    REQUIRE (mono.getNumChannels() == 1);
    CHECK (mono.getSample (0, 100) == Catch::Approx (0.5f));

    const auto resampled = audio2midi::AudioAnalysisThread::resample (mono, 44100.0, audio2midi::kAnalysisSampleRate);
    CHECK (resampled.getNumChannels() == 1);
    CHECK (resampled.getNumSamples() == 22050);

    const auto upsampled = audio2midi::AudioAnalysisThread::resample (mono, 16000.0, audio2midi::kAnalysisSampleRate);
    CHECK (upsampled.getNumSamples() == static_cast<int> (std::floor (44100.0 * 22050.0 / 16000.0)));
}

TEST_CASE ("Background analysis end to end", "[thread]")
{
    const auto wav = writeTestWav (testDirectory().getChildFile ("sine_test.wav"), 48000.0, 1.5);

    PluginProcessor plugin;
    REQUIRE (plugin.canReadAudioFile (wav));
    CHECK_FALSE (plugin.canReadAudioFile (testDirectory().getChildFile ("no_existe.wav")));

    plugin.loadAudioFile (wav);
    REQUIRE (plugin.waitForAnalysisToFinish (20000));

    const auto status = plugin.getAnalysisStatus();
    REQUIRE (status.state == PluginProcessor::AnalysisState::ready);
    CHECK (status.midiFile.existsAsFile());
    CHECK (status.midiFile.getFileName() == "sine_test.mid");
    CHECK (status.audioFile == wav);

    // El estado se guarda y se restaura en una nueva instancia
    juce::MemoryBlock state;
    plugin.getStateInformation (state);

    PluginProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (restored.getAnalysisStatus().state == PluginProcessor::AnalysisState::ready);
    CHECK (restored.getAnalysisStatus().midiFile == status.midiFile);

    wav.deleteFile();
}

TEST_CASE ("Unreadable file reports an error", "[thread]")
{
    const auto bogus = testDirectory().getChildFile ("not_audio.wav");
    bogus.replaceWithText ("esto no es audio");

    PluginProcessor plugin;
    plugin.loadAudioFile (bogus);
    REQUIRE (plugin.waitForAnalysisToFinish (20000));
    CHECK (plugin.getAnalysisStatus().state == PluginProcessor::AnalysisState::error);

    bogus.deleteFile();
}

TEST_CASE ("processBlock passes audio through untouched", "[audio]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (44100.0, 512);

    juce::AudioBuffer<float> buffer (2, 512);
    buffer.clear();
    buffer.setSample (0, 10, 0.25f);

    juce::MidiBuffer midi;
    plugin.processBlock (buffer, midi);

    CHECK (buffer.getSample (0, 10) == Catch::Approx (0.25f));
    CHECK (midi.isEmpty());
    plugin.releaseResources();
}
