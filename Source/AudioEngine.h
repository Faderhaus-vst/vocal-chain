#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
/** Lock-freier Stereo-Ringpuffer (ein Schreiber, ein Leser).
    Speist den Mikrofon-Ausgang und das Abhör-Gerät (eigene Geräte neben dem Treiber).
*/
class StereoFifo
{
public:
    explicit StereoFifo (int capacity) : fifo (capacity), buffer (2, capacity) {}

    void push (const float* l, const float* r, int n)
    {
        int s1, z1, s2, z2;
        fifo.prepareToWrite (n, s1, z1, s2, z2);
        if (z1 > 0) { buffer.copyFrom (0, s1, l, z1);      buffer.copyFrom (1, s1, r, z1); }
        if (z2 > 0) { buffer.copyFrom (0, s2, l + z1, z2); buffer.copyFrom (1, s2, r + z1, z2); }
        fifo.finishedWrite (z1 + z2);
    }

    /** Liest bis zu n Samples. r darf nullptr sein. Gibt die Anzahl gelesener Samples zurück. */
    int pop (float* l, float* r, int n)
    {
        int s1, z1, s2, z2;
        fifo.prepareToRead (n, s1, z1, s2, z2);
        auto copyOut = [this] (float* dst, int ch, int start, int num)
        {
            if (dst != nullptr && num > 0)
                juce::FloatVectorOperations::copy (dst, buffer.getReadPointer (ch, start), num);
        };
        copyOut (l, 0, s1, z1);  copyOut (r, 1, s1, z1);
        copyOut (l != nullptr ? l + z1 : nullptr, 0, s2, z2);
        copyOut (r != nullptr ? r + z1 : nullptr, 1, s2, z2);
        fifo.finishedRead (z1 + z2);
        return z1 + z2;
    }

    void discard (int n)
    {
        int s1, z1, s2, z2;
        fifo.prepareToRead (n, s1, z1, s2, z2);
        fifo.finishedRead (z1 + z2);
    }

    int getNumReady() const noexcept { return fifo.getNumReady(); }

private:
    juce::AbstractFifo fifo;
    juce::AudioBuffer<float> buffer;
};


//==============================================================================
/** Zusätzlicher Ausgang über ein eigenes Gerät (WASAPI), gespeist über einen Ringpuffer:
    ein Block vom Treiber + ein Block von diesem Gerät, Takt-Drift wird durch Verwerfen ausgeglichen. */
class FifoOutput : public juce::AudioIODeviceCallback
{
public:
    explicit FifoOutput (std::atomic<int>& sourceBlockSize) : mainBlockSize (sourceBlockSize) {}

    juce::AudioDeviceManager device;
    StereoFifo fifo { 32768 };
    std::atomic<bool> running { false };
    std::atomic<double> sampleRate { 0.0 };
    std::function<void()> onStateChanged;   // aus dem Audio-Thread: nur asynchron weiterreichen
    const std::atomic<bool>* gate = nullptr; // gesetzt: nur hörbar, solange *gate true ist (Abhören)

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

private:
    std::atomic<int>& mainBlockSize;
    bool priming = true;
};

//==============================================================================
/**
    Die komplette Audio-Verarbeitung:

        Eingang (Treiber) -> Plugin 1 -> ... -> Gain -> Mikrofon-Ausgang  (für Discord, OBS ...: immer)
                                                     -> Abhören           (nur wenn "Abhören" an ist)

    Die Plugins laufen direkt im Audio-Callback des Treibers. Der Mikrofon-Ausgang (z. B. VB-CABLE) und das
    Abhören (jedes Wiedergabegerät) haben je ein eigenes Gerät mit kleinem Puffer, unabhängig vom Treiber.
    Der Ausgang des Treibers bekommt nur dann Signal, wenn darüber abgehört wird (z. B. ASIO-Kopfhörer).

    Mikrofon-Ausgang standardmäßig EXKLUSIV: Programme, die beim Streamen den Ton aller Apps aufnehmen
    (Discord-Bildschirmübertragung, OBS-Anwendungsaudio, Game Bar), erfassen geteilt ausgegebenen Ton auch
    auf einem virtuellen Kabel - die Stimme wäre im Stream doppelt. Exklusive Ausgabe erfassen sie nicht.
*/
class AudioEngine : public juce::ChangeBroadcaster,
                    private juce::AudioIODeviceCallback,
                    private juce::ChangeListener
{
public:
    struct Slot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::PluginDescription description;
        std::atomic<bool> bypassed { false };
        std::unique_ptr<juce::XmlElement> missingState; // gesicherter Zustand, falls Plugin nicht geladen werden konnte
        juce::String loadError;                         // Meldung, falls das Plugin nicht geladen werden konnte
        bool fileMissing = false;                       // Plugin-Datei existiert nicht ("fehlt") - sonst "lädt nicht"

        /** Spitzenpegel nach diesem Plugin seit dem letzten Abholen (linear, nur der Audio-Thread schreibt). */
        std::atomic<float> peak { 0.0f };

        bool isMissing() const noexcept { return plugin == nullptr; }
    };

    /** Worüber abgehört wird. systemDefault = das Standard-Wiedergabegerät von Windows (folgt Änderungen). */
    enum class MonitorTarget { none = 0, device = 1, driverOutput = 2, systemDefault = 3 };

    /** Welches Gerät für das Abhören geöffnet wird (reine Entscheidung, testbar).
        blockedByMicOut: das Gerät ist der Ausgang für andere Programme - nicht abhören (doppelte Stimme). */
    struct MonitorPlan { juce::String device; bool blockedByMicOut = false; };
    static MonitorPlan planMonitor (MonitorTarget, const juce::String& chosenDevice,
                                    const juce::String& systemDefaultDevice, const juce::String& micOutDevice);
    /** True, wenn das Abhören einem geänderten Windows-Standardgerät folgen muss. */
    static bool defaultChangeNeedsReopen (MonitorTarget, const juce::String& currentDevice, const juce::String& newDefault) noexcept;

    /** Wohin ein Block geht (reine Entscheidung, testbar). */
    struct Routing { bool driverOut = false, micOut = false, monitorOut = false; };
    static Routing decideRouting (bool monitoring, MonitorTarget, bool micOutRunning, bool monitorRunning) noexcept;

    AudioEngine();
    ~AudioEngine() override;

    /** Startet Treiber (Eingang), Mikrofon-Ausgang und Abhör-Gerät. */
    void initialiseDevices (const juce::XmlElement* mainState, const juce::String& micOutName, bool micOutExclusive,
                            MonitorTarget, const juce::String& monitorDeviceName);
    void shutdownDevices();

    juce::AudioDeviceManager& getMainDevice() noexcept           { return mainDevice; }
    juce::AudioDeviceManager& getMicOutDevice() noexcept         { return micOut.device; }
    juce::AudioDeviceManager& getMonitorDevice() noexcept        { return monitorOut.device; }
    juce::AudioPluginFormatManager& getFormatManager() noexcept  { return formatManager; }
    juce::KnownPluginList& getKnownPlugins() noexcept            { return knownPlugins; }

    //==============================================================================
    // Plugin-Kette (nur vom Message-Thread aufrufen)
    int getNumSlots() const noexcept                 { return (int) slots.size(); }
    const Slot* getSlot (int index) const noexcept;
    juce::AudioPluginInstance* getPlugin (int index) const noexcept;

    bool addPlugin (const juce::PluginDescription&, juce::String& errorMessage);
    void removePlugin (int index);
    void movePlugin (int from, int to);
    void setBypassed (int index, bool shouldBeBypassed);
    void clearChain();
    /** Fehlendes / nicht geladenes Plugin erneut laden (z. B. nach dem Installieren). Leer = geklappt, sonst Fehler. */
    juce::String reloadSlot (int index);

    std::unique_ptr<juce::XmlElement> createChainXml() const;
    /** Lädt eine Kette. Gibt eine Liste von Problemen zurück (leer = alles ok). */
    juce::StringArray loadChainXml (const juce::XmlElement&);

    /** Wird aufgerufen, kurz bevor ein Plugin gelöscht wird (damit die UI das Fenster schließt). */
    std::function<void (juce::AudioProcessor*)> onPluginAboutToBeDeleted;

    //==============================================================================
    // Ausgänge (Message-Thread)

    /** Mikrofon-Ausgang (für andere Programme) öffnen; leer = keiner. Gibt eine Fehlermeldung zurück (leer = ok). */
    juce::String setMicOutput (const juce::String& deviceName, bool exclusive);
    juce::String getMicOutputName() const                 { return micOutName; }
    bool isMicOutputExclusiveWanted() const noexcept      { return micOutExclusiveWanted; }
    /** True, wenn der Mikrofon-Ausgang wirklich exklusiv läuft (sonst geteilt, z. B. weil exklusiv nicht ging). */
    bool isMicOutputExclusive() const noexcept            { return micOutIsExclusive; }
    bool isMicOutputRunning() const noexcept              { return micOut.running.load(); }

    /** Abhören über ein Wiedergabegerät (geteilt) bzw. über den Ausgang des Treibers. */
    juce::String setMonitorOutput (MonitorTarget, const juce::String& deviceName);
    MonitorTarget getMonitorTarget() const noexcept       { return (MonitorTarget) monitorTarget.load(); }
    juce::String getMonitorDeviceName() const             { return monitorName; }
    /** Name dessen, worüber abgehört wird (Gerät oder Treiber-Ausgang), leer wenn nichts.
        Beim Windows-Standardgerät das tatsächlich benutzte Gerät. */
    juce::String getMonitorOutputDisplayName() const;
    /** True, wenn das Windows-Standardgerät gerade der Ausgang für andere Programme ist (dann kein Abhören). */
    bool isMonitorBlockedByMicOut() const noexcept        { return monitorBlocked; }
    /** Aktuelles Standard-Wiedergabegerät von Windows (leer, wenn keins). */
    juce::String getSystemDefaultPlaybackDevice();

    /** Doppelton-Gefahr in einfachen Worten (leer = alles gut). */
    juce::String getDoubleVoiceWarning() const;

    /** Grobe Erkennung virtueller Audiokabel (VB-CABLE, Voicemeeter, ...). */
    static bool looksLikeVirtualCable (const juce::String& deviceName);
    /** Alle Wiedergabegeräte (WASAPI), unabhängig vom Treiber. */
    juce::StringArray getPlaybackDeviceNames();

    //==============================================================================
    // Regler (thread-sicher)
    void  setGainDb (float db) noexcept            { gainDb.store (db); }
    float getGainDb() const noexcept               { return gainDb.load(); }
    void  setMonitoring (bool on) noexcept         { monitoring.store (on); }
    bool  isMonitoring() const noexcept            { return monitoring.load(); }
    void  setMonoInput (bool on) noexcept          { monoInput.store (on); }
    bool  isMonoInput() const noexcept             { return monoInput.load(); }

    /** True, wenn das gewählte Abhör-Ziel wirklich offen ist. */
    bool canMonitor() const noexcept;

    /** Spitzenpegel seit dem letzten Aufruf (linear). */
    float getAndResetPeak (int channel) noexcept   { return peak[(size_t) juce::jlimit (0, 1, channel)].exchange (0.0f); }
    /** Spitzenpegel am Eingang (Mikrofon) seit dem letzten Aufruf (linear). */
    float getAndResetInputPeak() noexcept          { return inputPeak.exchange (0.0f); }
    /** Spitzenpegel nach Plugin 'index' seit dem letzten Aufruf (linear, nur Message-Thread). */
    float getAndResetSlotPeak (int index) noexcept;

    int getTotalPluginLatencySamples() const;
    juce::String getStatusText() const;

    /** Statuszeile in Teilen ("WASAPI Low Latency", "44,1 kHz", ...). ok = Gerät läuft. */
    struct Status { bool ok = false, starting = false; juce::StringArray parts; juce::String tooltip; };
    Status getStatus() const;

    static constexpr float minGainDb = -60.0f;
    static constexpr float maxGainDb = 12.0f;

    //==============================================================================
    // Nur für Tests: einen Block wie im Audio-Callback verarbeiten, ohne echte Geräte
    void prepareForTest (double sampleRate, int blockSize);
    void setOutputsRunningForTest (bool micRunning, bool monitorRunning);
    void setMonitorTargetForTest (MonitorTarget t) noexcept { monitorTarget.store ((int) t); }
    void processForTest (const float* const* in, int numIn, float* const* out, int numOut, int numSamples);
    /** Was im Puffer des Mikrofon-Ausgangs bzw. des Abhör-Geräts liegt (liest ihn aus). */
    int readMicOutForTest (float* l, float* r, int n)     { return micOut.fifo.pop (l, r, n); }
    int readMonitorForTest (float* l, float* r, int n)    { return monitorOut.fifo.pop (l, r, n); }

private:
    //==============================================================================
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

    void processChunk (const float* const* in, int numIn, float* const* out, int numOut,
                       int offset, int numSamples);

    void preparePlugin (juce::AudioPluginInstance&);
    static void configureBuses (juce::AudioPluginInstance&);
    std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription&, juce::String& error);
    void insertSlot (std::unique_ptr<Slot>);
    void destroySlot (std::unique_ptr<Slot>);

    juce::String openFifoOutput (FifoOutput&, const juce::String& deviceName, bool exclusive, bool& openedExclusive);
    void releaseDriverOutput (const juce::String& deviceName);
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    //==============================================================================
    juce::AudioDeviceManager mainDevice;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

    std::vector<std::unique_ptr<Slot>> slots;
    juce::CriticalSection chainLock;

    juce::AudioBuffer<float> workBuffer;
    juce::MidiBuffer midiBuffer;
    juce::SmoothedValue<float> gainSmoothed;

    double sampleRate = 48000.0;
    int blockSize = 512;

    std::atomic<float> gainDb { 0.0f };
    std::atomic<bool> monitoring { false }, monoInput { true }, devicesInitialised { false };
    std::atomic<int> monitorTarget { (int) MonitorTarget::none };
    std::atomic<int> mainBlockSize { 512 };
    std::atomic<double> mainSampleRate { 0.0 };
    std::array<std::atomic<float>, 2> peak {};
    std::atomic<float> inputPeak { 0.0f };

    juce::String micOutName, monitorName, monitorActualName;
    bool monitorBlocked = false;
    bool micOutExclusiveWanted = true, micOutIsExclusive = false;
    double outputsOpenedAtRate = 0.0;

    FifoOutput micOut { mainBlockSize }, monitorOut { mainBlockSize };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
