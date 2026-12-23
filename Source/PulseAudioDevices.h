#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

/** Linux: Audiogeräte über PulseAudio (auch PipeWire, das denselben Dienst anbietet) - Gegenstück zu WASAPI im
    gemeinsamen Modus. Jeder Ausgang und Eingang des Desktops ist ein eigenes Gerät mit seinem Namen aus den
    Soundeinstellungen; andere Programme benutzen die Geräte gleichzeitig weiter. (JUCE selbst kennt nur ALSA und JACK:
    dort sind die Geräte entweder belegt oder heißen alle "default".)

    Dazu eigene virtuelle Kabel: unter Windows muss man VB-CABLE installieren, hier legt die App sie selbst an und
    räumt sie beim Beenden wieder weg.

    Diese Datei ist in Vocal Chain und Audio Splitter gleich. */
namespace pulse
{
    constexpr const char* typeName = "PulseAudio / PipeWire";

    /** withMonitors: auch die Quellen anbieten, die einen Ausgang mithören (Audio Splitter ja, Vocal Chain nein). */
    std::unique_ptr<juce::AudioIODeviceType> createDeviceType (bool withMonitors);

    /** Name des Standard-Ausgangs, leer wenn kein Sounddienst läuft. */
    juce::String defaultOutputName();

    /** Abtastrate, mit der das Gerät gerade läuft; 0 = nicht gefunden. */
    double deviceRate (const juce::String& name, bool isOutput);

    /** Den Ausgang zum Standard machen (alle Programme spielen dann dorthin). */
    bool setDefaultOutput (const juce::String& name);

    /** Name der Aufnahmequelle, die mithört, was der Ausgang spielt. */
    juce::String monitorNameOf (const juce::String& outputName);

    /** Virtueller Ausgang mit dem angezeigten Namen; id ist der technische Name ("faderhaus_splitter").
        Mit microphoneName entsteht zusätzlich ein Mikrofon dieses Namens, das weitergibt, was der Ausgang bekommt.
        Gibt es ihn schon, wird er weiterbenutzt. */
    bool createCable (const juce::String& id, const juce::String& outputName, const juce::String& microphoneName = {});

    /** Selbst angelegte Kabel wieder entfernen (beim Beenden). */
    void removeCables();
}
