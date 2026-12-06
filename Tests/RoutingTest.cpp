// Routing-Test: Wohin geht das bearbeitete Mikrofon?
//
//   - Der Ausgang für andere Programme (Mikrofon-Ausgang, z. B. VB-CABLE) bekommt immer das Signal.
//   - Hörbar (Treiber-Ausgang oder Abhör-Gerät) wird es NUR mit "Abhören an".
//
// Geprüft wird die reine Entscheidung (AudioEngine::decideRouting) und ein echter Block durch die
// Verarbeitung (ohne Geräte, über die Test-Schnittstelle der AudioEngine). Exit-Code 0 = grün.

#include "../Source/AudioEngine.h"
#include <iostream>

using namespace juce;
using Target = AudioEngine::MonitorTarget;

namespace
{
    int errors = 0;

    void check (bool ok, const String& what)
    {
        std::cout << (ok ? "[ OK ] " : "FEHLER ") << what.toStdString() << "\n";
        if (! ok)
            ++errors;
    }

    float peakOf (const float* data, int n)
    {
        float p = 0.0f;
        for (int i = 0; i < n; ++i)
            p = jmax (p, std::abs (data[i]));
        return p;
    }

    struct Result { float driverOut = 0.0f, micOut = 0.0f, monitorOut = 0.0f; };

    /** Einen Block Sinus (−6 dBFS) durch die Engine schicken und messen, was wo ankommt. */
    Result run (AudioEngine& engine, bool monitoring, Target target)
    {
        constexpr int n = 256;
        engine.setMonitoring (monitoring);
        engine.setMonitorTargetForTest (target);

        std::vector<float> in ((size_t) n), outL ((size_t) n, 1.0f), outR ((size_t) n, 1.0f);   // 1.0 = "Müll" vom Treiber
        for (int i = 0; i < n; ++i)
            in[(size_t) i] = 0.5f * std::sin (2.0f * MathConstants<float>::pi * 1000.0f * (float) i / 48000.0f);

        const float* ins[] = { in.data() };
        float* outs[] = { outL.data(), outR.data() };
        engine.processForTest (ins, 1, outs, 2, n);

        Result r;
        r.driverOut = jmax (peakOf (outL.data(), n), peakOf (outR.data(), n));

        std::vector<float> l (4096), rr (4096);
        int got = engine.readMicOutForTest (l.data(), rr.data(), 4096);
        r.micOut = jmax (peakOf (l.data(), got), peakOf (rr.data(), got));
        got = engine.readMonitorForTest (l.data(), rr.data(), 4096);
        r.monitorOut = jmax (peakOf (l.data(), got), peakOf (rr.data(), got));
        return r;
    }
}

int main()
{
    ScopedJuceInitialiser_GUI juce;

    // --- 1. Entscheidung ---
    for (auto target : { Target::none, Target::device, Target::driverOutput, Target::systemDefault })
    {
        const auto r = AudioEngine::decideRouting (false, target, true, true);
        check (! r.driverOut && ! r.monitorOut, "Abhören aus: nichts Hörbares (Ziel " + String ((int) target) + ")");
        check (r.micOut, "Abhören aus: Mikrofon-Ausgang bekommt Signal (Ziel " + String ((int) target) + ")");
    }
    {
        auto r = AudioEngine::decideRouting (true, Target::device, true, true);
        check (r.monitorOut && ! r.driverOut && r.micOut, "Abhören an über Gerät: Gerät + Mikrofon-Ausgang, Treiber still");
        r = AudioEngine::decideRouting (true, Target::driverOutput, true, true);
        check (r.driverOut && ! r.monitorOut && r.micOut, "Abhören an über Treiber: Treiber + Mikrofon-Ausgang");
        r = AudioEngine::decideRouting (true, Target::none, true, true);
        check (! r.driverOut && ! r.monitorOut, "Abhören an ohne Ziel: nichts Hörbares");
        r = AudioEngine::decideRouting (true, Target::device, false, false);
        check (! r.micOut && ! r.monitorOut, "Geräte nicht offen: nichts in die Puffer");
        r = AudioEngine::decideRouting (true, Target::systemDefault, true, true);
        check (r.monitorOut && ! r.driverOut && r.micOut, "Abhören an über Windows-Standard: Gerät + Mikrofon-Ausgang, Treiber still");
        r = AudioEngine::decideRouting (true, Target::systemDefault, true, false);
        check (! r.monitorOut && ! r.driverOut && r.micOut, "Windows-Standard nicht offen (z. B. gesperrt): nichts Hörbares");
    }

    // --- 1b. Welches Gerät wird zum Abhören geöffnet? ---
    {
        const String speakers ("Lautsprecher (Realtek(R) Audio)"), phones ("Kopfhörer (Realtek(R) Audio)"),
                     cable ("CABLE Input (VB-Audio Virtual Cable)");

        auto p = AudioEngine::planMonitor (Target::systemDefault, {}, speakers, cable);
        check (p.device == speakers && ! p.blockedByMicOut, "Windows-Standard: öffnet das aktuelle Standardgerät");
        p = AudioEngine::planMonitor (Target::systemDefault, speakers, phones, cable);
        check (p.device == phones, "Windows-Standard: gespeicherter Gerätename spielt keine Rolle");
        p = AudioEngine::planMonitor (Target::systemDefault, {}, cable, cable);
        check (p.blockedByMicOut, "Windows-Standard = Kabel des Mikrofon-Ausgangs: gesperrt");
        p = AudioEngine::planMonitor (Target::systemDefault, {}, {}, cable);
        check (p.device.isEmpty() && ! p.blockedByMicOut, "Windows ohne Standardgerät: nichts öffnen");
        p = AudioEngine::planMonitor (Target::device, phones, speakers, cable);
        check (p.device == phones && ! p.blockedByMicOut, "Gerät beim Namen: Standardgerät spielt keine Rolle");
        p = AudioEngine::planMonitor (Target::device, cable, speakers, cable);
        check (p.blockedByMicOut, "Gerät beim Namen = Mikrofon-Ausgang: gesperrt");
        p = AudioEngine::planMonitor (Target::none, phones, speakers, cable);
        check (p.device.isEmpty(), "Aus: nichts öffnen");
        p = AudioEngine::planMonitor (Target::systemDefault, {}, cable, {});
        check (p.device == cable && ! p.blockedByMicOut, "ohne Mikrofon-Ausgang: Kabel als Standard ist erlaubt");

        // Nachziehen: Standardgerät wechselt Lautsprecher -> Kopfhörer -> Kabel -> zurück
        check (AudioEngine::defaultChangeNeedsReopen (Target::systemDefault, speakers, phones), "Standard gewechselt: Abhören zieht nach");
        check (! AudioEngine::defaultChangeNeedsReopen (Target::systemDefault, phones, phones), "Standard gleich: nichts tun");
        check (AudioEngine::defaultChangeNeedsReopen (Target::systemDefault, phones, cable)
               && AudioEngine::planMonitor (Target::systemDefault, {}, cable, cable).blockedByMicOut, "Standard wird Kabel: neu prüfen und sperren");
        check (AudioEngine::defaultChangeNeedsReopen (Target::systemDefault, cable, speakers)
               && ! AudioEngine::planMonitor (Target::systemDefault, {}, speakers, cable).blockedByMicOut, "Standard wieder Lautsprecher: freigeben");
        check (! AudioEngine::defaultChangeNeedsReopen (Target::device, speakers, phones), "Gerät beim Namen folgt dem Standard nicht");
        check (! AudioEngine::defaultChangeNeedsReopen (Target::none, speakers, phones), "Aus folgt dem Standard nicht");
    }

    // --- 2. Echter Block durch die Verarbeitung ---
    AudioEngine engine;
    engine.prepareForTest (48000.0, 256);
    engine.setOutputsRunningForTest (true, true);
    engine.setGainDb (0.0f);

    for (auto target : { Target::none, Target::device, Target::driverOutput, Target::systemDefault })
    {
        const auto r = run (engine, false, target);
        check (r.driverOut == 0.0f, "Abhören aus: Treiber-Ausgang still (Ziel " + String ((int) target) + ", Spitze " + String (r.driverOut) + ")");
        check (r.monitorOut == 0.0f, "Abhören aus: Abhör-Gerät still (Ziel " + String ((int) target) + ")");
        check (r.micOut > 0.4f, "Abhören aus: Mikrofon-Ausgang hat das Signal (" + String (r.micOut, 2) + ")");
    }

    {
        const auto r = run (engine, true, Target::device);
        check (r.monitorOut > 0.4f && r.driverOut == 0.0f && r.micOut > 0.4f, "Abhören an über Gerät: hörbar nur dort");
    }
    {
        const auto r = run (engine, true, Target::driverOutput);
        check (r.driverOut > 0.4f && r.monitorOut == 0.0f && r.micOut > 0.4f, "Abhören an über Treiber: hörbar nur dort");
    }
    {
        const auto r = run (engine, true, Target::systemDefault);
        check (r.monitorOut > 0.4f && r.driverOut == 0.0f && r.micOut > 0.4f, "Abhören an über Windows-Standard: hörbar nur dort");
    }

    std::cout << (errors == 0 ? "Routing: GRUEN\n" : "Routing: ROT\n");
    return errors == 0 ? 0 : 1;
}
