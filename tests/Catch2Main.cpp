#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

// main propio: JUCE necesita inicializarse (MessageManager, etc.) antes de
// crear el processor o un editor.
int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    const int result = Catch::Session().run (argc, argv);

    // Vacía mensajes pendientes (ChangeBroadcaster) antes de cerrar JUCE
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    return result;
}
