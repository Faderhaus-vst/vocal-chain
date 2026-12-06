#pragma once

#include <juce_core/juce_core.h>

/** Kleine Windows-Helfer, getrennt vom Rest, damit <windows.h> nur hier eingebunden wird. */
namespace Platform
{
    /** Verschlüsselt Text mit dem Windows-Benutzerkonto (DPAPI). Ergebnis ist Base64, leer bei Fehler. */
    juce::String protectString (const juce::String& plainText);

    /** Gegenstück zu protectString. Leer, wenn es nicht entschlüsselt werden kann. */
    juce::String unprotectString (const juce::String& base64);

    /** Prozess-ID der laufenden App. */
    int getProcessId();
}
