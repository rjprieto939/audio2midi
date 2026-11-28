#include "PluginEditor.h"

#include <cmath>

namespace
{
    namespace Colours
    {
        const juce::Colour background { 0xff15171c };
        const juce::Colour panel { 0xff1f232b };
        const juce::Colour border { 0xff3a404d };
        const juce::Colour accent { 0xff4fc3f7 };
        const juce::Colour accentDim { 0xff2b6f8e };
        const juce::Colour success { 0xff66bb6a };
        const juce::Colour error { 0xffef5350 };
        const juce::Colour text { 0xffe8eaed };
        const juce::Colour textDim { 0xff9aa0a6 };
    }

    juce::Font makeFont (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }
}

//==============================================================================
// MidiDragSource
//==============================================================================
MidiDragSource::MidiDragSource()
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    setEnabled (false);
}

void MidiDragSource::setMidiFile (const juce::File& file)
{
    midiFile = file;
    const bool valid = hasValidFile();
    setEnabled (valid);
    setMouseCursor (valid ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

bool MidiDragSource::hasValidFile() const
{
    return midiFile.existsAsFile();
}

void MidiDragSource::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const bool active = isEnabled();

    const auto fill = active ? (isHovering || dragInProgress ? Colours::accent : Colours::accentDim)
                             : Colours::panel;

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 8.0f);

    g.setColour (active ? Colours::accent : Colours::border);
    g.drawRoundedRectangle (bounds, 8.0f, 1.5f);

    auto content = getLocalBounds().reduced (12, 6);

    // Icono: tres "teclas" de piano roll
    auto icon = content.removeFromLeft (28).toFloat().withSizeKeepingCentre (24.0f, 20.0f);
    g.setColour (active ? Colours::text : Colours::textDim);

    for (int i = 0; i < 3; ++i)
    {
        const float y = icon.getY() + static_cast<float> (i) * 7.0f;
        const float x = icon.getX() + static_cast<float> (i % 2) * 6.0f;
        g.fillRoundedRectangle (x, y, 16.0f, 5.0f, 1.5f);
    }

    g.setFont (makeFont (15.0f, true));
    g.drawText (active ? "Arrastrar MIDI al DAW" : "MIDI no disponible",
                content.removeFromTop (content.getHeight() / 2 + 2),
                juce::Justification::centredLeft,
                true);

    g.setFont (makeFont (12.0f));
    g.setColour (active ? Colours::text.withAlpha (0.8f) : Colours::textDim.withAlpha (0.7f));
    g.drawText (active ? midiFile.getFileName() : "Suelta un audio primero",
                content,
                juce::Justification::centredLeft,
                true);
}

void MidiDragSource::mouseEnter (const juce::MouseEvent&)
{
    isHovering = true;
    repaint();
}

void MidiDragSource::mouseExit (const juce::MouseEvent&)
{
    isHovering = false;
    repaint();
}

void MidiDragSource::mouseDown (const juce::MouseEvent&)
{
    dragInProgress = false;
}

void MidiDragSource::mouseDrag (const juce::MouseEvent& e)
{
    if (dragInProgress || ! hasValidFile())
        return;

    if (e.getDistanceFromDragStart() < 6)
        return;

    dragInProgress = true;
    repaint();

    juce::Component::SafePointer<MidiDragSource> safeThis (this);

    // En Windows esta llamada es bloqueante (bucle OLE) y en macOS asíncrona;
    // en ambos casos el callback se invoca al terminar el arrastre.
    juce::DragAndDropContainer::performExternalDragDropOfFiles (
        juce::StringArray { midiFile.getFullPathName() },
        false, // copiar, no mover: el .mid temporal debe seguir existiendo
        this,
        [safeThis] {
            if (safeThis != nullptr)
            {
                safeThis->dragInProgress = false;
                safeThis->repaint();
            }
        });
}

void MidiDragSource::mouseUp (const juce::MouseEvent&)
{
    dragInProgress = false;
    repaint();
}

//==============================================================================
// PluginEditor
//==============================================================================
PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    addAndMakeVisible (midiDragSource);

    saveButton.setEnabled (false);
    saveButton.setTooltip ("Guarda el MIDI donde quieras para abrirlo o importarlo en tu DAW");
    saveButton.onClick = [this] { saveMidiAs(); };
    addAndMakeVisible (saveButton);

    processorRef.addChangeListener (this);

    setSize (520, 380);
    refreshFromProcessor();
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    processorRef.removeChangeListener (this);
}

//==============================================================================
void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);

    auto area = getLocalBounds().reduced (20);

    // Cabecera
    auto header = area.removeFromTop (34);
    g.setColour (Colours::text);
    g.setFont (makeFont (22.0f, true));
    g.drawText (PRODUCT_NAME_WITHOUT_VERSION, header, juce::Justification::centredLeft, false);

    g.setColour (Colours::textDim);
    g.setFont (makeFont (12.0f));
    g.drawText ("v" VERSION, header, juce::Justification::centredRight, false);

    paintDropZone (g, dropZoneBounds.toFloat());

    // Línea de estado
    juce::Colour statusColour = Colours::textDim;
    juce::String statusText = "Esperando un archivo de audio";

    switch (currentStatus.state)
    {
        case PluginProcessor::AnalysisState::idle:
            if (currentStatus.message.isNotEmpty())
                statusText = currentStatus.message;
            break;
        case PluginProcessor::AnalysisState::processing:
            statusColour = Colours::accent;
            statusText = "Analizando audio (mono, 22050 Hz)...";
            break;
        case PluginProcessor::AnalysisState::ready:
            statusColour = Colours::success;
            statusText = saveMessage.isNotEmpty() ? saveMessage
                                                  : "Listo: " + currentStatus.message;
            break;
        case PluginProcessor::AnalysisState::error:
            statusColour = Colours::error;
            statusText = "Error: " + currentStatus.message;
            break;
    }

    g.setColour (statusColour);
    g.setFont (makeFont (13.0f));
    g.drawText (statusText, statusBounds, juce::Justification::centredLeft, true);
}

void PluginEditor::paintDropZone (juce::Graphics& g, juce::Rectangle<float> area)
{
    const bool processing = currentStatus.state == PluginProcessor::AnalysisState::processing;

    // Fondo y borde (cambia de color cuando hay un archivo encima)
    g.setColour (isFileDragOver ? Colours::accent.withAlpha (0.15f) : Colours::panel);
    g.fillRoundedRectangle (area, 12.0f);

    juce::Path border;
    border.addRoundedRectangle (area.reduced (1.0f), 12.0f);

    const float dashes[] = { 8.0f, 6.0f };
    juce::Path dashed;
    juce::PathStrokeType stroke (isFileDragOver ? 2.5f : 1.5f);
    stroke.createDashedStroke (dashed, border, dashes, 2);

    g.setColour (isFileDragOver ? Colours::accent : Colours::border);
    g.fillPath (dashed);

    auto content = area.reduced (16.0f);

    // Icono: flecha hacia abajo o spinner de progreso
    auto iconArea = content.removeFromTop (content.getHeight() * 0.5f).withSizeKeepingCentre (44.0f, 44.0f);

    if (processing)
    {
        juce::Path arc;
        arc.addCentredArc (iconArea.getCentreX(), iconArea.getCentreY(), 18.0f, 18.0f,
                           spinnerPhase, 0.0f, juce::MathConstants<float>::pi * 1.4f, true);
        g.setColour (Colours::accent);
        g.strokePath (arc, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour (isFileDragOver ? Colours::accent : Colours::textDim);

        juce::Path arrow;
        const auto c = iconArea.getCentre();
        arrow.startNewSubPath (c.x, c.y - 16.0f);
        arrow.lineTo (c.x, c.y + 10.0f);
        arrow.startNewSubPath (c.x - 10.0f, c.y);
        arrow.lineTo (c.x, c.y + 10.0f);
        arrow.lineTo (c.x + 10.0f, c.y);
        g.strokePath (arrow, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (c.x - 16.0f, c.y + 18.0f, c.x + 16.0f, c.y + 18.0f, 3.0f);
    }

    // Texto principal
    g.setColour (Colours::text);
    g.setFont (makeFont (17.0f, true));

    const auto title = isFileDragOver ? juce::String ("Suelta para analizar")
                                      : juce::String::fromUTF8 ("Arrastra tu audio aquí");
    g.drawText (title, content.removeFromTop (26.0f).toNearestInt(), juce::Justification::centred, false);

    // Nombre del archivo cargado o ayuda
    g.setFont (makeFont (13.0f));

    if (currentStatus.audioFile != juce::File())
    {
        g.setColour (Colours::accent);
        g.drawText (currentStatus.audioFile.getFileName(),
                    content.removeFromTop (20.0f).toNearestInt(),
                    juce::Justification::centred,
                    true);
    }
    else
    {
        g.setColour (Colours::textDim);
        g.drawText (juce::String::fromUTF8 ("WAV, AIFF, MP3, FLAC u OGG  ·  o haz clic para buscar"),
                    content.removeFromTop (20.0f).toNearestInt(),
                    juce::Justification::centred,
                    true);
    }
}

void PluginEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (34 + 12); // cabecera

    auto bottom = area.removeFromBottom (58);
    statusBounds = area.removeFromBottom (28);
    area.removeFromBottom (6);
    dropZoneBounds = area;

    saveButton.setBounds (bottom.removeFromRight (150).reduced (0, 10));
    bottom.removeFromRight (12);
    midiDragSource.setBounds (bottom);
}

void PluginEditor::mouseUp (const juce::MouseEvent& e)
{
    // Clic en la zona de soltar: abrir el selector de archivos
    if (dropZoneBounds.contains (e.getPosition()) && ! processorRef.isAnalysing())
        openFileChooser();
}

//==============================================================================
bool PluginEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return findFirstSupportedFile (files) != juce::File();
}

void PluginEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    isFileDragOver = true;
    repaint();
}

void PluginEditor::fileDragExit (const juce::StringArray&)
{
    isFileDragOver = false;
    repaint();
}

void PluginEditor::filesDropped (const juce::StringArray& files, int, int)
{
    isFileDragOver = false;

    const auto file = findFirstSupportedFile (files);

    if (file != juce::File())
        processorRef.loadAudioFile (file);

    repaint();
}

juce::File PluginEditor::findFirstSupportedFile (const juce::StringArray& files) const
{
    for (const auto& path : files)
    {
        if (! juce::File::isAbsolutePath (path))
            continue;

        const juce::File file (path);

        // No aceptamos nuestro propio .mid (evita bucles al arrastrar)
        if (file.hasFileExtension ("mid;midi"))
            continue;

        if (processorRef.canReadAudioFile (file))
            return file;
    }

    return {};
}

void PluginEditor::openFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Elige un archivo de audio",
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       processorRef.getSupportedExtensionsWildcard());

    juce::Component::SafePointer<PluginEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& chooser) {
                                  if (safeThis == nullptr)
                                      return;

                                  const auto file = chooser.getResult();

                                  if (file.existsAsFile() && safeThis->processorRef.canReadAudioFile (file))
                                      safeThis->processorRef.loadAudioFile (file);
                              });
}

void PluginEditor::saveMidiAs()
{
    const auto source = currentStatus.midiFile;

    if (! source.existsAsFile())
        return;

    const auto defaultFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                 .getChildFile (source.getFileName());

    fileChooser = std::make_unique<juce::FileChooser> ("Guardar archivo MIDI", defaultFile, "*.mid");

    juce::Component::SafePointer<PluginEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis, source] (const juce::FileChooser& chooser) {
                                  if (safeThis == nullptr)
                                      return;

                                  auto destination = chooser.getResult();

                                  if (destination == juce::File())
                                      return; // cancelado

                                  if (! destination.hasFileExtension ("mid;midi"))
                                      destination = destination.withFileExtension ("mid");

                                  const bool ok = (destination == source) || source.copyFileTo (destination);

                                  safeThis->saveMessage = ok ? "Guardado en " + destination.getFullPathName()
                                                             : "No se pudo guardar en " + destination.getFullPathName();
                                  safeThis->repaint();
                              });
}

//==============================================================================
void PluginEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshFromProcessor();
}

void PluginEditor::refreshFromProcessor()
{
    currentStatus = processorRef.getAnalysisStatus();

    const bool ready = currentStatus.state == PluginProcessor::AnalysisState::ready
                       && currentStatus.midiFile.existsAsFile();

    midiDragSource.setMidiFile (ready ? currentStatus.midiFile : juce::File());
    saveButton.setEnabled (ready);
    saveMessage.clear();

    if (currentStatus.state == PluginProcessor::AnalysisState::processing)
    {
        if (! isTimerRunning())
            startTimerHz (30);
    }
    else
    {
        stopTimer();
    }

    repaint();
}

void PluginEditor::timerCallback()
{
    spinnerPhase = std::fmod (spinnerPhase + 0.18f, juce::MathConstants<float>::twoPi);
    repaint (dropZoneBounds);
}
