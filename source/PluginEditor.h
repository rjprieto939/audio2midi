#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

//==============================================================================
// Botón que, al arrastrarlo, suelta el .mid generado en el DAW / explorador
class MidiDragSource : public juce::Component
{
public:
    MidiDragSource();

    void setMidiFile (const juce::File& file);
    juce::File getMidiFile() const { return midiFile; }

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    bool hasValidFile() const;

    juce::File midiFile;
    bool isHovering = false;
    bool dragInProgress = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiDragSource)
};

//==============================================================================
class PluginEditor : public juce::AudioProcessorEditor,
                     public juce::FileDragAndDropTarget,
                     public juce::DragAndDropContainer,
                     private juce::ChangeListener,
                     private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    //==============================================================================
    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void refreshFromProcessor();
    void openFileChooser();
    void saveMidiAs();
    juce::File findFirstSupportedFile (const juce::StringArray& files) const;

    void paintDropZone (juce::Graphics&, juce::Rectangle<float> area);

    PluginProcessor& processorRef;

    MidiDragSource midiDragSource;
    juce::TextButton saveButton { "Guardar .mid..." };
    std::unique_ptr<juce::FileChooser> fileChooser;

    juce::Rectangle<int> dropZoneBounds;
    juce::Rectangle<int> statusBounds;

    PluginProcessor::AnalysisStatus currentStatus;
    juce::String saveMessage;
    bool isFileDragOver = false;
    float spinnerPhase = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
