#include "Platform.h"

#include <unistd.h>

/** Linux-Gegenstück zu Platform.cpp. */
namespace Platform
{
    // Einen Token gibt es nur in alten Windows-Einstellungen; im Klartext speichern wir nichts
    juce::String protectString (const juce::String&)     { return {}; }
    juce::String unprotectString (const juce::String&)   { return {}; }
    int getProcessId()                                   { return (int) getpid(); }
}
