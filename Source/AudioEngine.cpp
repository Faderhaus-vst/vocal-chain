#include "AudioEngine.h"
#include "Lang.h"
#include "PulseAudioDevices.h"

using namespace juce;

namespace
{
    constexpr int maxWorkChannels = 32;

   #if JUCE_LINUX
    const String sharedType (pulse::typeName), exclusiveType;   // exklusiv gibt es nicht (und braucht es nicht, siehe unten)
   #else
    const String sharedType ("Windows Audio"), exclusiveType ("Windows Audio (Exclusive Mode)");
   #endif

    bool hasDeviceType (AudioDeviceManager& manager, const String& typeName)
    {
        for (auto* type : manager.getAvailableDeviceTypes())
            if (type->getTypeName() == typeName)
                return true;

        return false;
    }

    String shortTypeName (const String& type)
    {
        if (type == "Windows Audio")                     return "WASAPI";
        if (type == "Windows Audio (Low Latency Mode)")  return "WASAPI Low Latency";
        if (type == "Windows Audio (Exclusive Mode)")    return L ("WASAPI Exklusiv", "WASAPI Exclusive");
        return type;
    }
}

//==============================================================================
AudioEngine::AudioEngine()
{
    addDefaultFormatsToManager (formatManager);
    midiBuffer.ensureSize (4096);
    workBuffer.setSize (maxWorkChannels, blockSize);
}

AudioEngine::~AudioEngine()
{
    shutdownDevices();

    for (auto& s : slots)
        if (s->plugin != nullptr)
            s->plugin->releaseResources();

    slots.clear();
}

void AudioEngine::initialiseDevices (const XmlElement* mainState, const String& micOutputName, bool micExclusive,
                                     MonitorTarget target, const String& monitorDeviceName)
{
   #if JUCE_LINUX
    // Eigener Ausgang "Vocal Chain Cable" und dazu das Mikrofon "Vocal Chain" für Discord, OBS usw. - statt VB-CABLE.
    pulse::createCable ("faderhaus_vocalchain", "Vocal Chain Cable", "Vocal Chain");
    for (auto* m : { &mainDevice, &micOut.device, &monitorOut.device })
        m->addAudioDeviceType (pulse::createDeviceType (false));
    // JACK zusätzlich als Treiber für kleinste Latenz (läuft auch über PipeWire)
    if (auto* jack = AudioIODeviceType::createAudioIODeviceType_JACK())
        mainDevice.addAudioDeviceType (std::unique_ptr<AudioIODeviceType> (jack));
   #endif

    // --- Treiber (Eingang; Ausgang nur zum Abhören über den Treiber) ---
    if (mainState != nullptr)
    {
        mainDevice.initialise (2, 2, mainState, true);
    }
    else
    {
        // Erster Start: die latenzärmste Windows-Audio-Variante nehmen, die überall funktioniert
        mainDevice.initialise (2, 2, nullptr, true);

        const String lowLatency ("Windows Audio (Low Latency Mode)");
        if (hasDeviceType (mainDevice, lowLatency))
            mainDevice.setCurrentAudioDeviceType (lowLatency, true);
    }

    // Getrennte Ein-/Ausgänge (WASAPI, DirectSound): der Treiber gibt nichts selbst aus, nur Eingang.
    // (Bei ASIO bleibt der Ausgang offen - darüber kann man mit geringster Latenz abhören.)
    if (auto* type = mainDevice.getCurrentDeviceTypeObject(); type != nullptr && type->hasSeparateInputsAndOutputs())
    {
        auto setup = mainDevice.getAudioDeviceSetup();
        if (setup.outputDeviceName.isNotEmpty())
        {
            setup.outputDeviceName = {};
            mainDevice.setAudioDeviceSetup (setup, true);
        }
    }

    // --- Mikrofon-Ausgang und Abhören: eigene Geräte (WASAPI), unabhängig vom Treiber ---
    for (auto* o : { &micOut, &monitorOut })
    {
        o->device.initialise (0, 2, nullptr, false);
        o->device.closeAudioDevice();
        o->onStateChanged = [this] { sendChangeMessage(); };   // ChangeBroadcaster meldet asynchron
    }
    monitorOut.gate = &monitoring;

    mainDevice.addAudioCallback (this);
    micOut.device.addAudioCallback (&micOut);
    monitorOut.device.addAudioCallback (&monitorOut);
    mainDevice.addChangeListener (this);
    monitorOut.device.addChangeListener (this);   // Geräteliste/Standardgerät geändert -> Abhören nachziehen
    devicesInitialised = true;

    // Erster Start: ist VB-CABLE da, bekommt es das Mikrofon
    auto micName = micOutputName;
    if (micName == "<auto>")
    {
        micName = {};
        for (auto& n : getPlaybackDeviceNames())
            if (n.startsWithIgnoreCase (lang::isLinux ? "Vocal Chain Cable" : "CABLE Input"))
                micName = n;
    }

    setMicOutput (micName, micExclusive);
    setMonitorOutput (target, monitorDeviceName);
}

void AudioEngine::shutdownDevices()
{
    if (! devicesInitialised.exchange (false))
        return;

    mainDevice.removeChangeListener (this);
    monitorOut.device.removeChangeListener (this);
    for (auto* o : { &micOut, &monitorOut })
    {
        o->device.removeAudioCallback (o);
        o->device.closeAudioDevice();
        o->onStateChanged = nullptr;
    }
    mainDevice.removeAudioCallback (this);
    mainDevice.closeAudioDevice();

   #if JUCE_LINUX
    pulse::removeCables();
   #endif
}

//==============================================================================
const AudioEngine::Slot* AudioEngine::getSlot (int index) const noexcept
{
    return isPositiveAndBelow (index, (int) slots.size()) ? slots[(size_t) index].get() : nullptr;
}

AudioPluginInstance* AudioEngine::getPlugin (int index) const noexcept
{
    if (auto* s = getSlot (index))
        return s->plugin.get();

    return nullptr;
}

void AudioEngine::configureBuses (AudioPluginInstance& p)
{
    auto tryLayout = [&p] (const AudioChannelSet& in, const AudioChannelSet& out, bool disableAux)
    {
        auto layout = p.getBusesLayout();

        if (layout.inputBuses.isEmpty() || layout.outputBuses.isEmpty())
            return false;

        layout.inputBuses.getReference (0) = in;
        layout.outputBuses.getReference (0) = out;

        if (disableAux)
        {
            for (int i = 1; i < layout.inputBuses.size(); ++i)  layout.inputBuses.getReference (i)  = AudioChannelSet::disabled();
            for (int i = 1; i < layout.outputBuses.size(); ++i) layout.outputBuses.getReference (i) = AudioChannelSet::disabled();
        }

        return p.setBusesLayout (layout);
    };

    const auto stereo = AudioChannelSet::stereo();
    const auto mono = AudioChannelSet::mono();

    for (auto disableAux : { true, false })
        if (tryLayout (stereo, stereo, disableAux)) return;

    for (auto disableAux : { true, false })
        if (tryLayout (mono, stereo, disableAux)) return;

    for (auto disableAux : { true, false })
        if (tryLayout (mono, mono, disableAux)) return;

    // sonst: Standard-Layout des Plugins behalten
}

void AudioEngine::preparePlugin (AudioPluginInstance& p)
{
    p.setNonRealtime (false);
    p.setRateAndBufferSizeDetails (sampleRate, blockSize);
    p.prepareToPlay (sampleRate, blockSize);
}

std::unique_ptr<AudioPluginInstance> AudioEngine::createInstance (const PluginDescription& desc, String& error)
{
    auto instance = formatManager.createPluginInstance (desc, sampleRate, blockSize, error);

    if (instance != nullptr)
        configureBuses (*instance);

    return instance;
}

void AudioEngine::insertSlot (std::unique_ptr<Slot> slot)
{
    const ScopedLock sl (chainLock);

    if (slot->plugin != nullptr)
        preparePlugin (*slot->plugin);

    slots.push_back (std::move (slot));
}

void AudioEngine::destroySlot (std::unique_ptr<Slot> slot)
{
    if (slot == nullptr)
        return;

    if (slot->plugin != nullptr)
    {
        if (onPluginAboutToBeDeleted)
            onPluginAboutToBeDeleted (slot->plugin.get());

        slot->plugin->releaseResources();
    }

    slot.reset();
}

bool AudioEngine::addPlugin (const PluginDescription& desc, String& errorMessage)
{
    auto instance = createInstance (desc, errorMessage);

    if (instance == nullptr)
    {
        if (errorMessage.isEmpty())
            errorMessage = L ("Plugin konnte nicht geladen werden.", "Plugin could not be loaded.");
        return false;
    }

    auto slot = std::make_unique<Slot>();
    slot->description = desc;
    slot->plugin = std::move (instance);
    insertSlot (std::move (slot));

    sendChangeMessage();
    return true;
}

void AudioEngine::removePlugin (int index)
{
    std::unique_ptr<Slot> removed;

    {
        const ScopedLock sl (chainLock);

        if (! isPositiveAndBelow (index, (int) slots.size()))
            return;

        removed = std::move (slots[(size_t) index]);
        slots.erase (slots.begin() + index);
    }

    destroySlot (std::move (removed));
    sendChangeMessage();
}

void AudioEngine::movePlugin (int from, int to)
{
    {
        const ScopedLock sl (chainLock);

        const int n = (int) slots.size();
        if (! isPositiveAndBelow (from, n) || ! isPositiveAndBelow (to, n) || from == to)
            return;

        auto slot = std::move (slots[(size_t) from]);
        slots.erase (slots.begin() + from);
        slots.insert (slots.begin() + to, std::move (slot));
    }

    sendChangeMessage();
}

void AudioEngine::setBypassed (int index, bool shouldBeBypassed)
{
    if (isPositiveAndBelow (index, (int) slots.size()))
    {
        slots[(size_t) index]->bypassed = shouldBeBypassed;
        sendChangeMessage();
    }
}

void AudioEngine::clearChain()
{
    std::vector<std::unique_ptr<Slot>> old;

    {
        const ScopedLock sl (chainLock);
        old.swap (slots);
    }

    for (auto& s : old)
        destroySlot (std::move (s));

    sendChangeMessage();
}

String AudioEngine::reloadSlot (int index)
{
    if (! isPositiveAndBelow (index, (int) slots.size()) || slots[(size_t) index]->plugin != nullptr
        || slots[(size_t) index]->missingState == nullptr)
        return {};

    // Den gesicherten Eintrag wie beim Laden eines Presets einlesen (findet verschobene Plugins über die Liste)
    const XmlElement entry (*slots[(size_t) index]->missingState);

    PluginDescription desc;
    if (auto* descXml = entry.getChildByName ("PLUGIN"); descXml == nullptr || ! desc.loadFromXml (*descXml))
        return L ("Der Eintrag ist beschädigt.", "The entry is damaged.");

    for (auto& known : knownPlugins.getTypes())
        if (known.name == desc.name && known.manufacturerName == desc.manufacturerName
            && known.pluginFormatName == desc.pluginFormatName)
        {
            desc = known;
            break;
        }

    String error;
    auto instance = createInstance (desc, error);

    if (instance == nullptr)
    {
        auto& slot = *slots[(size_t) index];
        slot.description = desc;
        slot.fileMissing = ! File::isAbsolutePath (desc.fileOrIdentifier) || ! File (desc.fileOrIdentifier).exists();
        slot.loadError = error;
        sendChangeMessage();
        return error.isNotEmpty() ? error : L ("Plugin konnte nicht geladen werden.", "Plugin could not be loaded.");
    }

    if (auto* stateXml = entry.getChildByName ("STATE"))
    {
        MemoryBlock state;
        if (state.fromBase64Encoding (stateXml->getAllSubText()) && state.getSize() > 0)
            instance->setStateInformation (state.getData(), (int) state.getSize());
    }

    {
        const ScopedLock sl (chainLock);
        preparePlugin (*instance);
        auto& slot = *slots[(size_t) index];
        slot.description = desc;
        slot.plugin = std::move (instance);
        slot.missingState.reset();
        slot.loadError = {};
        slot.fileMissing = false;
    }

    sendChangeMessage();
    return {};
}

float AudioEngine::getAndResetSlotPeak (int index) noexcept
{
    return isPositiveAndBelow (index, (int) slots.size()) ? slots[(size_t) index]->peak.exchange (0.0f) : 0.0f;
}

//==============================================================================
std::unique_ptr<XmlElement> AudioEngine::createChainXml() const
{
    auto xml = std::make_unique<XmlElement> ("VOCALCHAIN");
    xml->setAttribute ("version", 1);

    for (auto& s : slots)
    {
        if (s->plugin == nullptr)
        {
            if (s->missingState != nullptr)
                xml->addChildElement (new XmlElement (*s->missingState));
            continue;
        }

        auto* e = xml->createNewChildElement ("SLOT");
        e->setAttribute ("bypassed", s->bypassed.load());
        e->addChildElement (s->description.createXml().release());

        MemoryBlock state;
        s->plugin->getStateInformation (state);
        e->createNewChildElement ("STATE")->addTextElement (state.toBase64Encoding());
    }

    return xml;
}

StringArray AudioEngine::loadChainXml (const XmlElement& xml)
{
    StringArray problems;
    clearChain();

    if (! xml.hasTagName ("VOCALCHAIN"))
    {
        problems.add (L ("Unbekanntes Dateiformat.", "Unknown file format."));
        return problems;
    }

    for (auto* e : xml.getChildWithTagNameIterator ("SLOT"))
    {
        PluginDescription desc;
        auto* descXml = e->getChildByName ("PLUGIN");

        if (descXml == nullptr || ! desc.loadFromXml (*descXml))
        {
            problems.add (L ("Ein Eintrag im Preset ist beschädigt und wurde übersprungen.", "An entry in the preset is damaged and was skipped."));
            continue;
        }

        // Wurde das Plugin verschoben? Dann über die gescannte Liste neu finden.
        if (! File::isAbsolutePath (desc.fileOrIdentifier) || ! File (desc.fileOrIdentifier).exists())
        {
            for (auto& known : knownPlugins.getTypes())
            {
                if (known.name == desc.name && known.manufacturerName == desc.manufacturerName
                    && known.pluginFormatName == desc.pluginFormatName)
                {
                    desc = known;
                    break;
                }
            }
        }

        auto slot = std::make_unique<Slot>();
        slot->description = desc;
        slot->bypassed = e->getBoolAttribute ("bypassed", false);

        String error;
        slot->plugin = createInstance (desc, error);

        if (slot->plugin == nullptr)
        {
            slot->missingState = std::make_unique<XmlElement> (*e);
            slot->fileMissing = ! File::isAbsolutePath (desc.fileOrIdentifier) || ! File (desc.fileOrIdentifier).exists();
            slot->loadError = error;
            problems.add (desc.name + ": " + (error.isNotEmpty() ? error : L ("nicht gefunden", "not found")));
        }
        else if (auto* stateXml = e->getChildByName ("STATE"))
        {
            MemoryBlock state;
            if (state.fromBase64Encoding (stateXml->getAllSubText()) && state.getSize() > 0)
                slot->plugin->setStateInformation (state.getData(), (int) state.getSize());
        }

        insertSlot (std::move (slot));
    }

    sendChangeMessage();
    return problems;
}

//==============================================================================
AudioEngine::Routing AudioEngine::decideRouting (bool isMonitoring, MonitorTarget target, bool micRunning, bool monitorRunning) noexcept
{
    Routing r;
    r.micOut = micRunning;                                                           // für andere Programme: immer
    r.monitorOut = isMonitoring && monitorRunning                                    // hörbar nur mit "Abhören"
                && (target == MonitorTarget::device || target == MonitorTarget::systemDefault);
    r.driverOut = isMonitoring && target == MonitorTarget::driverOutput;              // Treiber-Ausgang sonst stumm
    return r;
}

bool AudioEngine::canMonitor() const noexcept
{
    switch (getMonitorTarget())
    {
        case MonitorTarget::device:
        case MonitorTarget::systemDefault: return monitorOut.running.load();
        case MonitorTarget::driverOutput: return mainDevice.getCurrentAudioDevice() != nullptr
                                              && mainDevice.getAudioDeviceSetup().outputDeviceName.isNotEmpty();
        case MonitorTarget::none:         break;
    }
    return false;
}

AudioEngine::MonitorPlan AudioEngine::planMonitor (MonitorTarget target, const String& chosenDevice,
                                                   const String& systemDefaultDevice, const String& micOutDevice)
{
    MonitorPlan p;
    if (target == MonitorTarget::device)             p.device = chosenDevice;
    else if (target == MonitorTarget::systemDefault) p.device = systemDefaultDevice;

    if (p.device.isNotEmpty() && p.device == micOutDevice)
        p.blockedByMicOut = true;   // Abhören auf dem Mikrofon-Ausgang wäre doppelt
    return p;
}

bool AudioEngine::defaultChangeNeedsReopen (MonitorTarget target, const String& currentDevice, const String& newDefault) noexcept
{
    return target == MonitorTarget::systemDefault && newDefault != currentDevice;
}

String AudioEngine::getSystemDefaultPlaybackDevice()
{
    // WASAPI führt das Standard-Wiedergabegerät von Windows immer an erster Stelle.
    // Bewusst über die Geräteliste des Mikrofon-Ausgangs: ein eigener Suchlauf auf der des Abhör-Geräts
    // würde dessen Wechsel-Meldung schlucken (JUCE meldet nur, wenn sich seine Liste gegenüber dem letzten Suchlauf ändert).
    for (auto* type : micOut.device.getAvailableDeviceTypes())
        if (type->getTypeName() == sharedType)
        {
            type->scanForDevices();
            const auto names = type->getDeviceNames (false);
            return names.isEmpty() ? String() : names[jmax (0, type->getDefaultDeviceIndex (false))];
        }
    return {};
}

StringArray AudioEngine::getPlaybackDeviceNames()
{
    StringArray names;
    for (auto* type : micOut.device.getAvailableDeviceTypes())
        if (type->getTypeName() == sharedType)
        {
            type->scanForDevices();
            names = type->getDeviceNames (false);
        }
    return names;
}

String AudioEngine::openFifoOutput (FifoOutput& o, const String& deviceName, bool exclusive, bool& openedExclusive)
{
    openedExclusive = false;
    o.device.closeAudioDevice();
    o.fifo.discard (o.fifo.getNumReady());

    if (deviceName.isEmpty())
        return {};

    // Der Treiber darf dasselbe Gerät nicht gleichzeitig offen haben (exklusiv ginge sonst nicht)
    releaseDriverOutput (deviceName);

    const double rate = mainSampleRate.load() > 0.0 ? mainSampleRate.load() : 0.0;
    String error;

    for (const bool tryExclusive : { true, false })
    {
        if (tryExclusive && (! exclusive || exclusiveType.isEmpty()))
            continue;

        o.device.setCurrentAudioDeviceType (tryExclusive ? exclusiveType : sharedType, false);
        auto setup = o.device.getAudioDeviceSetup();
        setup.inputDeviceName = {};
        setup.outputDeviceName = deviceName;
        setup.useDefaultOutputChannels = true;
        setup.sampleRate = rate;      // gleiche Samplerate wie der Treiber (der Puffer gleicht nur Takt-Drift aus)
        setup.bufferSize = 0;
        error = o.device.setAudioDeviceSetup (setup, true);

        if (error.isEmpty() && o.device.getCurrentAudioDevice() != nullptr)
        {
            openedExclusive = tryExclusive;
            return {};
        }
        Logger::writeToLog ("Ausgang " + deviceName + (tryExclusive ? " exklusiv" : " geteilt") + " geht nicht: " + error);
    }
    return error.isNotEmpty() ? error : L ("Das Gerät lässt sich nicht öffnen.", "The device cannot be opened.");
}

void AudioEngine::releaseDriverOutput (const String& deviceName)
{
    auto setup = mainDevice.getAudioDeviceSetup();
    if (deviceName.isNotEmpty() && setup.outputDeviceName == deviceName)
    {
        auto* type = mainDevice.getCurrentDeviceTypeObject();
        if (type != nullptr && type->hasSeparateInputsAndOutputs())
        {
            setup.outputDeviceName = {};
            mainDevice.setAudioDeviceSetup (setup, true);
        }
    }
}

String AudioEngine::setMicOutput (const String& deviceName, bool exclusive)
{
    micOutName = deviceName;
    micOutExclusiveWanted = exclusive;
    bool opened = false;
    const auto error = openFifoOutput (micOut, deviceName, exclusive, opened);
    micOutIsExclusive = opened;
    outputsOpenedAtRate = mainSampleRate.load();

    // Abhören über das Windows-Standardgerät neu prüfen (es könnte jetzt der Mikrofon-Ausgang sein - oder nicht mehr)
    if (getMonitorTarget() == MonitorTarget::systemDefault)
        setMonitorOutput (MonitorTarget::systemDefault, {});

    sendChangeMessage();
    return error;
}

String AudioEngine::setMonitorOutput (MonitorTarget target, const String& deviceName)
{
    monitorTarget.store ((int) target);
    monitorName = target == MonitorTarget::device ? deviceName : String();
    bool opened = false;
    String error;

    const auto plan = planMonitor (target, deviceName,
                                   target == MonitorTarget::systemDefault ? getSystemDefaultPlaybackDevice() : String(), micOutName);
    monitorActualName = plan.device;
    monitorBlocked = plan.blockedByMicOut;

    if (plan.blockedByMicOut)
    {
        // Abhören auf dem Mikrofon-Ausgang wäre doppelt - nicht öffnen
        monitorOut.device.closeAudioDevice();
        monitorOut.fifo.discard (monitorOut.fifo.getNumReady());
        error = target == MonitorTarget::systemDefault
                    ? L ("Das Windows-Standardgerät ist gerade der Ausgang für andere Programme.",
                         "The Windows default device is currently the output for other programs.")
                    : L ("Das ist schon der Ausgang für andere Programme.", "That is already the output for other programs.");
    }
    else
        error = openFifoOutput (monitorOut, plan.device, false, opened);

    sendChangeMessage();
    return error;
}

String AudioEngine::getMonitorOutputDisplayName() const
{
    switch (getMonitorTarget())
    {
        case MonitorTarget::device:        return monitorName;
        case MonitorTarget::systemDefault: return monitorActualName;
        case MonitorTarget::driverOutput:  return mainDevice.getAudioDeviceSetup().outputDeviceName;
        case MonitorTarget::none:         break;
    }
    return {};
}

String AudioEngine::getDoubleVoiceWarning() const
{
    if (micOutName.isNotEmpty() && ! looksLikeVirtualCable (micOutName))
        return L ("Der Ausgang für andere Programme ist ein hörbares Gerät – Stream-Programme nehmen dich dort als Desktop-Ton auf.",
                  "The output for other programs is an audible device – streaming apps record you there as desktop audio.");

    // Linux: das eigene Kabel ist nie der Desktop-Ton, geteilt ist dort in Ordnung
    if (! lang::isLinux && micOutName.isNotEmpty() && micOut.running.load() && ! micOutIsExclusive)
        return L ("Der Ausgang für andere Programme läuft geteilt – Stream-Programme können deine Stimme doppelt aufnehmen.",
                  "The output for other programs runs shared – streaming apps may record your voice twice.");

    return {};
}

void AudioEngine::changeListenerCallback (ChangeBroadcaster* source)
{
    // Windows-Standardgerät gewechselt (z. B. Lautsprecher -> Kopfhörer): Abhören zieht nach
    if (source == &monitorOut.device)
    {
        if (getMonitorTarget() == MonitorTarget::systemDefault
            && defaultChangeNeedsReopen (MonitorTarget::systemDefault, monitorActualName, getSystemDefaultPlaybackDevice()))
        {
            Logger::writeToLog ("Windows-Standardgeraet geaendert, Abhoeren folgt");
            setMonitorOutput (MonitorTarget::systemDefault, {});
        }
        return;
    }

    // Treiber neu gestartet (z. B. andere Samplerate): eigene Ausgänge mit derselben Rate neu öffnen
    const auto rate = mainSampleRate.load();
    if (rate > 0.0 && std::abs (rate - outputsOpenedAtRate) > 1.0)
    {
        outputsOpenedAtRate = rate;
        bool opened = false;
        if (micOutName.isNotEmpty())
        {
            openFifoOutput (micOut, micOutName, micOutExclusiveWanted, opened);
            micOutIsExclusive = opened;
        }
        if ((getMonitorTarget() == MonitorTarget::device || getMonitorTarget() == MonitorTarget::systemDefault)
            && monitorActualName.isNotEmpty() && ! monitorBlocked)
            openFifoOutput (monitorOut, monitorActualName, false, opened);
        sendChangeMessage();
    }
}

bool AudioEngine::looksLikeVirtualCable (const String& deviceName)
{
    for (auto* key : { "CABLE", "VB-Audio", "Voicemeeter", "VoiceMeeter", "Virtual", "VAIO", "BlackHole" })
        if (deviceName.containsIgnoreCase (key))
            return true;

    return false;
}

int AudioEngine::getTotalPluginLatencySamples() const
{
    int total = 0;

    for (auto& s : slots)
        if (s->plugin != nullptr && ! s->bypassed)
            total += s->plugin->getLatencySamples();

    return total;
}

String AudioEngine::getStatusText() const
{
    auto* dev = mainDevice.getCurrentAudioDevice();

    if (dev == nullptr)
        return L ("Kein Audiogerät aktiv - Einstellungen öffnen", "No audio device active - open Settings");

    const auto sr = dev->getCurrentSampleRate();
    const auto bs = dev->getCurrentBufferSizeSamples();

    if (sr <= 0)
        return L ("Audiogerät startet...", "Audio device starting...");

    auto deviceLatency = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
    if (deviceLatency <= 0)
        deviceLatency = 2 * bs;

    const auto toMs = [sr] (int samples) { return String (samples * 1000.0 / sr, 1); };

    String s;
    s << shortTypeName (mainDevice.getCurrentAudioDeviceType())
      << "  |  " << String (sr / 1000.0, 1) << " kHz  |  " << bs << " Samples"
      << L ("  |  Latenz ~", "  |  Latency ~") << toMs (deviceLatency) << " ms";

    if (auto pl = getTotalPluginLatencySamples(); pl * 1000.0 / sr >= 0.1)
        s << " + Plugins " << toMs (pl) << " ms";

    return s;
}

AudioEngine::Status AudioEngine::getStatus() const
{
    Status st;
    auto* dev = mainDevice.getCurrentAudioDevice();

    if (dev == nullptr)
    {
        st.parts.add (L ("Kein Audiogerät aktiv", "No audio device active"));
        return st;
    }

    const auto sr = dev->getCurrentSampleRate();
    const auto bs = dev->getCurrentBufferSizeSamples();

    if (sr <= 0)
    {
        st.starting = true;
        st.parts.add (L ("Audiogerät startet …", "Audio device starting …"));
        return st;
    }

    auto deviceLatency = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
    if (deviceLatency <= 0)
        deviceLatency = 2 * bs;

    const auto pluginLatency = getTotalPluginLatencySamples();
    const auto decimal = [] (double v) { auto s = String (v, 1); return lang::isGerman() ? s.replaceCharacter ('.', ',') : s; };
    const auto ms = [sr] (int samples) { return samples * 1000.0 / sr; };

    st.ok = true;
    st.parts.add (shortTypeName (mainDevice.getCurrentAudioDeviceType()));
    st.parts.add (decimal (sr / 1000.0) + " kHz");
    st.parts.add (String (bs) + " Samples");
    st.parts.add (L ("Latenz ≈ ", "Latency ≈ ") + String (roundToInt (ms (deviceLatency + pluginLatency))) + " ms");

    st.tooltip << L ("Gerät: ", "Device: ") << String (roundToInt (ms (deviceLatency))) << " ms";
    if (ms (pluginLatency) >= 0.1)
        st.tooltip << ", Plugins: " << decimal (ms (pluginLatency)) << " ms";
    return st;
}

//==============================================================================
void AudioEngine::audioDeviceAboutToStart (AudioIODevice* device)
{
    const ScopedLock sl (chainLock);

    sampleRate = device->getCurrentSampleRate();
    blockSize = jmax (16, device->getCurrentBufferSizeSamples());

    mainSampleRate = sampleRate;
    mainBlockSize = blockSize;

    workBuffer.setSize (maxWorkChannels, blockSize, false, true, false);
    gainSmoothed.reset (sampleRate, 0.02);
    gainSmoothed.setCurrentAndTargetValue (getGainDb() <= minGainDb ? 0.0f : Decibels::decibelsToGain (getGainDb()));

    for (auto& s : slots)
        if (s->plugin != nullptr)
            preparePlugin (*s->plugin);

    sendChangeMessage();
}

void AudioEngine::audioDeviceStopped()
{
    mainSampleRate = 0.0;
    sendChangeMessage();
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                                    float* const* out, int numOut,
                                                    int numSamples, const AudioIODeviceCallbackContext&)
{
    ScopedNoDenormals noDenormals;

    // Falls der Treiber mal mehr Samples liefert als angekündigt: in Stücken verarbeiten
    for (int offset = 0; offset < numSamples;)
    {
        const int chunk = jmin (numSamples - offset, workBuffer.getNumSamples());
        processChunk (in, numIn, out, numOut, offset, chunk);
        offset += chunk;
    }
}

void AudioEngine::processChunk (const float* const* in, int numIn, float* const* out, int numOut,
                                int offset, int n)
{
    auto* left  = workBuffer.getWritePointer (0);
    auto* right = workBuffer.getWritePointer (1);

    // --- Eingang ---
    const float* inL = numIn > 0 ? in[0] : nullptr;
    const float* inR = (numIn > 1 && ! monoInput.load()) ? in[1] : inL;

    if (inL != nullptr) FloatVectorOperations::copy (left, inL + offset, n);
    else                FloatVectorOperations::clear (left, n);

    if (inR != nullptr) FloatVectorOperations::copy (right, inR + offset, n);
    else                FloatVectorOperations::clear (right, n);

    // Pegel messen: nur Atomics, keine Locks, keine Allokationen
    const auto peakOf = [n] (const float* l, const float* r)
    {
        const auto a = FloatVectorOperations::findMinAndMax (l, n);
        const auto b = FloatVectorOperations::findMinAndMax (r, n);
        return jmax (jmax (std::abs (a.getStart()), std::abs (a.getEnd())), jmax (std::abs (b.getStart()), std::abs (b.getEnd())));
    };
    const auto storeMax = [] (std::atomic<float>& target, float value)
    {
        auto current = target.load (std::memory_order_relaxed);
        while (value > current && ! target.compare_exchange_weak (current, value)) {}
    };

    storeMax (inputPeak, peakOf (left, right));

    // --- Plugin-Kette ---
    {
        const ScopedTryLock sl (chainLock);

        if (! sl.isLocked())
        {
            // Kette wird gerade umgebaut (nur beim Bearbeiten, für wenige ms)
            FloatVectorOperations::clear (left, n);
            FloatVectorOperations::clear (right, n);
        }
        else
        {
            for (auto& s : slots)
            {
                auto* p = s->plugin.get();

                if (p == nullptr || s->bypassed.load())
                    continue;

                const int numCh = jlimit (1, maxWorkChannels,
                                          jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));

                for (int ch = 2; ch < numCh; ++ch)
                    workBuffer.clear (ch, 0, n);

                AudioBuffer<float> view (workBuffer.getArrayOfWritePointers(), numCh, 0, n);
                midiBuffer.clear();

                {
                    const ScopedLock pluginLock (p->getCallbackLock());

                    if (p->isSuspended())
                        continue;

                    p->processBlock (view, midiBuffer);
                }

                // Mono-Plugin: Ergebnis auf beide Seiten legen
                if (p->getMainBusNumOutputChannels() == 1)
                    FloatVectorOperations::copy (right, left, n);

                storeMax (s->peak, peakOf (left, right));
            }
        }
    }

    // --- Lautstärke (geglättet, damit es nicht knackt) ---
    const auto db = gainDb.load();
    gainSmoothed.setTargetValue (db <= minGainDb ? 0.0f : Decibels::decibelsToGain (db));

    if (gainSmoothed.isSmoothing())
    {
        for (int i = 0; i < n; ++i)
        {
            const auto g = gainSmoothed.getNextValue();
            left[i] *= g;
            right[i] *= g;
        }
    }
    else
    {
        const auto g = gainSmoothed.getCurrentValue();
        FloatVectorOperations::multiply (left, g, n);
        FloatVectorOperations::multiply (right, g, n);
    }

    // --- Pegelanzeige ---
    const auto updatePeak = [n] (std::atomic<float>& target, const float* data)
    {
        const auto range = FloatVectorOperations::findMinAndMax (data, n);
        const auto value = jmax (std::abs (range.getStart()), std::abs (range.getEnd()));
        auto current = target.load();
        while (value > current && ! target.compare_exchange_weak (current, value)) {}
    };

    updatePeak (peak[0], left);
    updatePeak (peak[1], right);

    // --- Ausgänge ---
    // Mikrofon-Ausgang (für andere Programme) bekommt immer das Signal. Hörbar wird es nur mit "Abhören":
    // über das Abhör-Gerät oder den Ausgang des Treibers. Ohne Abhören bleibt jedes Wiedergabegerät stumm.
    const auto routing = decideRouting (monitoring.load(), (MonitorTarget) monitorTarget.load(),
                                        micOut.running.load(), monitorOut.running.load());

    for (int ch = 0; ch < numOut; ++ch)
    {
        if (out[ch] == nullptr)
            continue;

        auto* dst = out[ch] + offset;

        if (! routing.driverOut || ch > 1)
            FloatVectorOperations::clear (dst, n);
        else
            FloatVectorOperations::copy (dst, ch == 0 ? left : right, n);
    }

    if (routing.micOut)
        micOut.fifo.push (left, right, n);
    if (routing.monitorOut)
        monitorOut.fifo.push (left, right, n);
}

//==============================================================================
void FifoOutput::audioDeviceAboutToStart (AudioIODevice* device)
{
    sampleRate = device->getCurrentSampleRate();
    priming = true;
    running = true;
    if (onStateChanged) onStateChanged();
}

void FifoOutput::audioDeviceStopped()
{
    running = false;
    sampleRate = 0.0;
    if (onStateChanged) onStateChanged();
}

void FifoOutput::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n,
                                                   const AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            FloatVectorOperations::clear (out[ch], n);

    // Abhören aus: Vorrat verwerfen, still bleiben
    if (gate != nullptr && ! gate->load())
    {
        fifo.discard (fifo.getNumReady());
        priming = true;
        return;
    }

    // So wenig wie möglich puffern: ein Block vom Treiber + ein Block von diesem Gerät
    const int target = mainBlockSize.load() + n;
    const int ready = fifo.getNumReady();

    if (priming)
    {
        if (ready < target)
            return;

        priming = false;
    }

    // Takt-Drift zwischen den Geräten ausgleichen: zu viel Vorrat wegwerfen
    if (ready > target + n + mainBlockSize.load())
        fifo.discard (ready - target);

    float* l = numOut > 0 ? out[0] : nullptr;
    float* r = numOut > 1 ? out[1] : nullptr;

    if (fifo.pop (l, r, n) < n)
        priming = true; // zu wenig Daten -> kurz neu vorpuffern
}

//==============================================================================
void AudioEngine::prepareForTest (double sr, int bs)
{
    sampleRate = sr;
    blockSize = bs;
    mainSampleRate = sr;
    mainBlockSize = bs;
    workBuffer.setSize (32, bs, false, true, false);
    gainSmoothed.reset (sr, 0.02);
    gainSmoothed.setCurrentAndTargetValue (1.0f);
}

void AudioEngine::setOutputsRunningForTest (bool micRunning, bool monitorRunning)
{
    micOut.running = micRunning;
    monitorOut.running = monitorRunning;
}

void AudioEngine::processForTest (const float* const* in, int numIn, float* const* out, int numOut, int n)
{
    processChunk (in, numIn, out, numOut, 0, n);
}
