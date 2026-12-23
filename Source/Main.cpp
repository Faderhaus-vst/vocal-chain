#include "MainComponent.h"
#include "Background.h"

using namespace juce;

//==============================================================================
class MainWindow final : public DocumentWindow
{
public:
    MainWindow (const String& name, AudioEngine& engine, PropertiesFile& props, const File& dataDir, bool startVisible)
        : DocumentWindow (name, fh::T().contentBg, DocumentWindow::minimiseButton | DocumentWindow::closeButton)
    {
        // Eigene Titelleiste (Handoff §2): keine Windows-Leiste, die Fensterknöpfe zeichnet die App selbst.
        // Rahmen, Schatten, Ecken und Andocken bleiben von Windows (findControlAtPoint).
       #if JUCE_LINUX
        setUsingNativeTitleBar (true);   // Rahmen und Knöpfe macht die Desktop-Umgebung
       #else
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
       #endif

        content = new MainComponent (engine, props, dataDir);
        setContentOwned (content, true);

        // Breite fest (600), Höhe ziehbar ab 480; gemerkt werden Position und Höhe
        setResizable (true, false);
        setResizeLimits (fh::AM::vcW, fh::AM::vcMinH, fh::AM::vcW, 10000);

        // Ältere Fassungen hatten eine Windows-Titelleiste und feste 540: dann die neue Starthöhe
        const auto state = props.getValue ("windowState");
        if (state.isEmpty() || props.getIntValue ("windowLayout") < 2 || ! restoreWindowStateFromString (state))
            centreWithSize (fh::AM::vcW, fh::AM::vcH);
        setSize (fh::AM::vcW, jmax (fh::AM::vcMinH, getHeight()));
        props.setValue ("windowLayout", 2);

        setAlwaysOnTop (props.getBoolValue ("alwaysOnTop", false));
        setVisible (startVisible);
        ds::themeWindow (*this);
    }

    void closeButtonPressed() override
    {
        if (onClose)
            onClose();
        else
            JUCEApplication::getInstance()->systemRequestedQuit();
    }

    /** Kein eigener JUCE-Rand: der Inhalt reicht bis an die Kante (Windows zeichnet Rahmen und Schatten). */
    BorderSize<int> getBorderThickness() const override { return {}; }

    /** Für Windows: wo man das Fenster zieht und wo die Fensterknöpfe liegen. */
    WindowControlKind findControlAtPoint (Point<float> pt) const override
    {
        if (content == nullptr)
            return WindowControlKind::client;

        using Part = MainComponent::WindowPart;
        const auto part = content->windowPartAt (pt.roundToInt() - content->getPosition());
        if (part == Part::minimise) return WindowControlKind::minimise;
        if (part == Part::close)    return WindowControlKind::close;

        // Unterer Rand: Höhe ändern (die Breite ist fest)
        if (pt.y > (float) getHeight() - 5.0f)
            return WindowControlKind::sizeBottom;
        if (pt.y < 4.0f)
            return WindowControlKind::sizeTop;

        return part == Part::caption ? WindowControlKind::caption : WindowControlKind::client;
    }

    MainComponent* content = nullptr;
    std::function<void()> onClose;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};

//==============================================================================
class VocalChainApplication final : public JUCEApplication
{
public:
    const String getApplicationName() override       { return JUCE_APPLICATION_NAME_STRING; }
    const String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
    // Zwei normale Instanzen würden sich um die Audiogeräte streiten. Test-Modi dürfen parallel laufen.
    bool moreThanOneInstanceAllowed() override
    {
        const auto args = getCommandLineParameters();
        return args.contains ("--selftest") || args.contains ("--scantest") || args.contains ("--snapshot");
    }

    void initialise (const String& commandLine) override
    {
        lookAndFeel = std::make_unique<AppLookAndFeel>();
        LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());
        UpdateChecker::cleanUpAfterUpdate();

        // Test-Modi (auch --snapshot) nutzen einen eigenen Datenordner, damit nie die echte Kette überschrieben wird
        testMode = commandLine.contains ("--selftest") || commandLine.contains ("--scantest") || commandLine.contains ("--snapshot");

        PropertiesFile::Options options;
        options.applicationName = "VocalChainHost";
        options.folderName = testMode ? "VocalChainHost-SelfTest" : "VocalChainHost";
        options.filenameSuffix = ".settings";
       #if JUCE_LINUX
        options.folderName = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (options.folderName).getFullPathName();   // ~/.config
       #endif
        options.osxLibrarySubFolder = "Application Support";
        options.storageFormat = PropertiesFile::storeAsXML;
        appProperties.setStorageParameters (options);

        auto& props = *appProperties.getUserSettings();
        ds::Theme::get().setMode (ds::Theme::modeFromString (commandLine.contains ("--theme") ? commandLine.fromFirstOccurrenceOf ("--theme", false, false).trim().upToFirstOccurrenceOf (" ", false, false) : props.getValue ("theme", "system")));
        // Sprache: gespeicherte Wahl (Standard "system" = wie Windows, Deutsch nur bei deutschem Windows).
        // Tests/Bilder: --syslang de|en tut so, als wäre Windows so eingestellt (ändert nichts am System),
        //               --lang system|en|de gilt nur für diesen Start (wird nicht gespeichert).
        {
            const auto args = getCommandLineParameterArray();
            if (const int sl = args.indexOf ("--syslang"); sl >= 0)
                lang::setSystemLanguageOverride (args[sl + 1]);
            // Gemeinsame Datei %APPDATA%\Faderhaus\settings.json; ohne Eintrag gilt die bisherige Wahl der App
            const int li = args.indexOf ("--lang");
            lang::setMode (li >= 0 ? lang::modeFromString (args[li + 1])
                                   : testMode ? lang::modeFromString (props.getValue ("language", "system"))
                                              : lang::loadSharedMode (props.getValue ("language", "system")));
        }

        const auto dataDir = props.getFile().getParentDirectory();
        dataDir.createDirectory();

        logger = std::make_unique<FileLogger> (dataDir.getChildFile ("VocalChain.log"),
                                               "Vocal Chain " + getApplicationVersion(), 512 * 1024);
        Logger::setCurrentLogger (logger.get());
        Logger::writeToLog ("Start, Version " + getApplicationVersion() + ", Daten: " + dataDir.getFullPathName());

        engine = std::make_unique<AudioEngine>();

        if (auto xml = props.getXmlValue ("pluginList"))
            engine->getKnownPlugins().recreateFromXml (*xml);

        engine->setGainDb ((float) props.getDoubleValue ("gainDb", 0.0));
        engine->setMonitoring (props.getBoolValue ("monitoring", false));

        engine->setMonoInput (props.getBoolValue ("monoInput", true));

        const auto mainState = props.getXmlValue ("mainDevice");
        // Ausgänge: Mikrofon-Ausgang (für andere Programme) und Abhören sind eigene Geräte.
        // Alte Einstellungen (Haupt-/Zusatzausgang, "Abhören über") einmalig übernehmen.
        if (! props.containsKey ("micOutput"))
            migrateOutputSettings (props, mainState.get());

        engine->initialiseDevices (mainState.get(), props.getValue ("micOutput", "<auto>"),
                                   props.getBoolValue ("micOutputExclusive", true),
                                   // Neue Installation: Abhören über das Windows-Standardgerät, damit "Abhören an" sofort hörbar ist
                                   (AudioEngine::MonitorTarget) props.getIntValue ("monitorTarget", (int) AudioEngine::MonitorTarget::systemDefault),
                                   props.getValue ("monitorDevice"));

        // "--background" (Autostart): ohne Fenster starten, nur das Symbol im Infobereich
        const bool isToolRun = testMode || commandLine.contains ("--snapshot");
        const bool startInBackground = commandLine.contains ("--background") && ! isToolRun;

        mainWindow = std::make_unique<MainWindow> (getApplicationName(),
                                                   *engine, props, dataDir, ! startInBackground);
        // "--demo chain|monitor|missing|failed|empty|add|settings": Seitenbilder ohne echte Plugins/Geräte
        const auto demoScenario = [&]
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--demo");
            return i >= 0 ? args[i + 1] : String();
        }();

        if (demoScenario.isNotEmpty() && commandLine.contains ("--snapshot"))
            mainWindow->content->setDemo (demoScenario);
        else
            mainWindow->content->restoreSession();

        if (! isToolRun)
        {
            setUpTrayIcon();
            mainWindow->onClose = [this] { closeMainWindow(); };
            Autostart::refreshPathIfEnabled();

            if (startInBackground)
                Logger::writeToLog ("Im Hintergrund gestartet (Autostart)");
        }

        // Test-Hilfe: "Vocal Chain.exe --snapshot bild.png" speichert ein Bild des Fensters und beendet sich
        if (commandLine.contains ("--snapshot"))
        {
            const File target (commandLine.fromFirstOccurrenceOf ("--snapshot", false, false).trim().unquoted());

            // "--settings audio|plugins|window|appearance|update --snapshot bild.png": statt des Hauptfensters die Einstellungen
            const auto settingsTab = commandLine.fromFirstOccurrenceOf ("--settings", false, false).trim()
                                                .upToFirstOccurrenceOf (" ", false, false);
            using Section = SettingsComponent::Section;
            if (settingsTab.isNotEmpty() && mainWindow != nullptr)
                mainWindow->content->openSettingsForSnapshot (settingsTab == "plugins"    ? Section::plugins
                                                                              : settingsTab == "window"     ? Section::window
                                                                              : settingsTab == "general"    ? Section::window
                                                                              : settingsTab == "appearance" ? Section::appearance
                                                                              : settingsTab == "update"     ? Section::update
                                                                                                            : Section::audio);

            Timer::callAfterDelay (2500, [this, target]
            {
                if (mainWindow != nullptr)
                {
                    Component* c = mainWindow->content;
                    auto image = c->createComponentSnapshot (c->getLocalBounds(), true, 2.0f);
                    target.deleteFile();
                    FileOutputStream out (target);
                    PNGImageFormat().writeImageToStream (image, out);
                }

                quit();
            });
            return;
        }

        if (commandLine.contains ("--scantest"))
        {
            const auto args = commandLine.fromFirstOccurrenceOf ("--scantest", false, false);
            runScanTest (File (args.upToFirstOccurrenceOf ("--vst2path", false, false).trim().unquoted()),
                         args.fromFirstOccurrenceOf ("--vst2path", false, false).trim().unquoted());
            return;
        }

        if (testMode)
        {
            runSelfTest (commandLine);
            return;
        }

        // Noch keine Plugins bekannt (z.B. erster Start): direkt nach Plugin-Ordnern fragen
        if (engine->getKnownPlugins().getNumTypes() == 0 && ! startInBackground)
            MessageManager::callAsync ([this]
            {
                if (mainWindow != nullptr)
                    mainWindow->content->startPluginScan();
            });
    }

    /** Bis 1.4.x: Hauptausgang + Zusatzausgang, einer davon "Abhören". Jetzt: Kabel -> Mikrofon-Ausgang,
        hörbares Gerät -> Abhören (nur mit Abhören an). Der Treiber gibt danach nichts mehr selbst aus. */
    static void migrateOutputSettings (PropertiesFile& props, const XmlElement* mainState)
    {
        const auto extraState = props.getXmlValue ("extraDevice");
        const auto mainOut  = mainState != nullptr ? mainState->getStringAttribute ("audioOutputDeviceName") : String();
        const auto extraOut = extraState != nullptr ? extraState->getStringAttribute ("audioOutputDeviceName") : String();

        if (mainState == nullptr && extraState == nullptr)
            return;   // erster Start: Standard (VB-CABLE, falls vorhanden)

        String mic, monitor;
        if (AudioEngine::looksLikeVirtualCable (mainOut))       mic = mainOut;
        else if (AudioEngine::looksLikeVirtualCable (extraOut)) mic = extraOut;

        for (auto& candidate : { mainOut, extraOut })
            if (candidate.isNotEmpty() && candidate != mic && monitor.isEmpty())
                monitor = candidate;

        props.setValue ("micOutput", mic);
        props.setValue ("micOutputExclusive", true);
        props.setValue ("monitorTarget", monitor.isNotEmpty() ? (int) AudioEngine::MonitorTarget::device : (int) AudioEngine::MonitorTarget::none);
        props.setValue ("monitorDevice", monitor);
        Logger::writeToLog ("Ausgaenge uebernommen: Mikrofon-Ausgang=" + mic + ", Abhoeren=" + monitor);
    }

    /** Entwickler-Test: scannt die Standard-VST3-Ordner wie der Scan-Dialog und protokolliert jedes Plugin. */
    void runScanTest (const File& logFile, const String& vst2Path)
    {
        logFile.replaceWithText ({});
        auto log = [logFile] (const String& line) { logFile.appendText (line + "\n"); };

        auto& list = engine->getKnownPlugins();
        const auto pedal = logFile.getSiblingFile ("scantest-pedal.txt");
        // Merkliste abgestürzter Plugins bleibt erhalten -> wiederholte Läufe überspringen sie

        for (auto* format : engine->getFormatManager().getFormats())
        {
            const auto paths = (format->getName() == "VST" && vst2Path.isNotEmpty()) ? FileSearchPath (vst2Path)
                                                                                   : format->getDefaultLocationsToSearch();
            log ("format " + format->getName() + " canScan=" + String ((int) format->canScanForPlugins())
                 + " paths=" + paths.toString());

            if (! format->canScanForPlugins())
                continue;

            PluginDirectoryScanner scanner (list, *format, paths, true, pedal, false);

            const auto start = Time::getMillisecondCounterHiRes();

            for (;;)
            {
                const auto next = scanner.getNextPluginFileThatWillBeScanned();
                const auto t0 = Time::getMillisecondCounterHiRes();
                String name;
                const bool more = scanner.scanNextFile (true, name);
                log (String ((Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + "s  " + next
                     + "  -> total types=" + String (list.getNumTypes()));

                if (! more || Time::getMillisecondCounterHiRes() - start > 240000.0)
                    break;
            }

            log ("failed: " + scanner.getFailedFiles().joinIntoString (" | "));
        }

        log ("RESULT types=" + String (list.getNumTypes()));
        for (auto& t : list.getTypes())
            log ("  " + t.pluginFormatName + "  " + t.manufacturerName + " - " + t.name + (t.isInstrument ? "  [instrument]" : ""));

        quit();
    }

    /** Entwickler-Test: --selftest "<plugin.vst3>" --out "<ordner>" */
    void runSelfTest (const String& commandLine)
    {
        const auto args = commandLine.fromFirstOccurrenceOf ("--selftest", false, false);
        const File pluginFile (args.upToFirstOccurrenceOf ("--out", false, false).trim().unquoted());
        const File outDir (args.fromFirstOccurrenceOf ("--out", false, false).trim().unquoted());
        auto report = std::make_shared<String>();

        auto step = [] (const String& s) { Logger::writeToLog ("SELFTEST " + s); };
        step ("scan start: " + pluginFile.getFullPathName());
        engine->clearChain();   // nur das zu testende Plugin in der Kette

        OwnedArray<PluginDescription> found;
        for (auto* format : engine->getFormatManager().getFormats())
            if (format->fileMightContainThisPluginType (pluginFile.getFullPathName()))
                engine->getKnownPlugins().scanAndAddFile (pluginFile.getFullPathName(), true, found, *format);

        step ("scan done, found=" + String (found.size()));

        *report << "found: " << found.size() << "\n";

        if (! found.isEmpty())
        {
            String error;
            *report << "added: " << (int) engine->addPlugin (*found[0], error) << " " << error << "\n";

            if (auto xml = engine->createChainXml())
            {
                *report << "chainXmlChars: " << xml->toString().length() << "\n";
                step ("state saved, reload start");
                const auto problems = engine->loadChainXml (*xml);
                step ("reload done");
                *report << "reload: slots=" << engine->getNumSlots() << " problems=" << problems.joinIntoString ("; ") << "\n";
            }

            if (auto* p = engine->getPlugin (0))
            {
                *report << "plugin: " << p->getName() << " in=" << p->getTotalNumInputChannels()
                        << " out=" << p->getTotalNumOutputChannels() << " latency=" << p->getLatencySamples() << "\n";
                step ("editor start");
                testWindow = std::make_unique<PluginWindow> (*p, [] {});
                step ("editor done");
                *report << "editor: " << testWindow->getContentComponent()->getWidth() << "x"
                        << testWindow->getContentComponent()->getHeight() << "\n";
            }
        }

        Timer::callAfterDelay (4000, [this, report, outDir]
        {
            Logger::writeToLog ("SELFTEST 4s audio ok");
            *report << "status: " << engine->getStatusText() << "\n";
            *report << "peakL: " << engine->getAndResetPeak (0) << " peakR: " << engine->getAndResetPeak (1) << "\n";

            auto* c = mainWindow->content;
            auto image = c->createComponentSnapshot (c->getLocalBounds(), true, 2.0f);
            outDir.getChildFile ("selftest.png").deleteFile();
            FileOutputStream out (outDir.getChildFile ("selftest.png"));
            PNGImageFormat().writeImageToStream (image, out);

            // Bild des Plugin-Fensters (Design-Prüfung der eigenen Plugins)
            if (testWindow != nullptr)
                if (auto* editor = testWindow->getContentComponent())
                {
                    auto pluginImage = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.5f);
                    outDir.getChildFile ("plugin.png").deleteFile();
                    FileOutputStream pluginOut (outDir.getChildFile ("plugin.png"));
                    PNGImageFormat().writeImageToStream (pluginImage, pluginOut);
                }

            outDir.getChildFile ("selftest.txt").replaceWithText (*report);
            quit();
        });
    }

    //==============================================================================
    void setUpTrayIcon()
    {
        tray = std::make_unique<TrayIcon>();
        tray->onOpen = [this] { showMainWindow(); };
        tray->onQuit = [this] { systemRequestedQuit(); };
        tray->isMonitoring = [this] { return engine != nullptr && engine->isMonitoring(); };
        tray->canMonitor = [this] { return engine != nullptr && engine->canMonitor(); };
        tray->onToggleMonitoring = [this]
        {
            if (engine == nullptr)
                return;

            engine->setMonitoring (! engine->isMonitoring());
            appProperties.getUserSettings()->setValue ("monitoring", engine->isMonitoring());
        };
    }

    void showMainWindow()
    {
        if (mainWindow == nullptr)
            return;

        mainWindow->setVisible (true);
        mainWindow->setMinimised (false);
        mainWindow->toFront (true);
    }

    /** "X" gedrückt: je nach Einstellung im Hintergrund weiterlaufen oder beenden. */
    void closeMainWindow()
    {
        auto& props = *appProperties.getUserSettings();

        if (tray == nullptr || ! props.getBoolValue ("closeToTray", ! lang::isLinux))
        {
            systemRequestedQuit();
            return;
        }

        mainWindow->content->closePluginWindows();
        mainWindow->setVisible (false);
        mainWindow->content->saveSession();

        if (! props.getBoolValue ("trayHintShown", false))
        {
            tray->showInfoBubble (L ("Vocal Chain läuft weiter", "Vocal Chain keeps running"),
                                  L ("Dein Sound wird weiter verarbeitet. Klick auf dieses Symbol öffnet das Fenster, "
                                     "Rechtsklick → Beenden.",
                                     "Your sound is still being processed. Click this icon to open the window, "
                                     "right-click → Quit."));
            props.setValue ("trayHintShown", true);
        }

        Logger::writeToLog ("Fenster geschlossen, laeuft im Hintergrund weiter");
    }

    void shutdown() override
    {
        tray = nullptr;
        testWindow = nullptr;

        if (mainWindow != nullptr)
        {
            mainWindow->content->saveSession();
            appProperties.getUserSettings()->setValue ("windowState", mainWindow->getWindowStateAsString());
        }

        mainWindow = nullptr;

        if (engine != nullptr)
            engine->shutdownDevices();

        engine = nullptr;

        appProperties.saveIfNeeded();
        appProperties.closeFiles();

        Logger::writeToLog ("Beendet");
        Logger::setCurrentLogger (nullptr);
        logger = nullptr;

        LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted (const String& commandLine) override
    {
        // "Vocal Chain.exe --quit": laufende Instanz sauber beenden (speichert vorher)
        if (commandLine.contains ("--quit"))
        {
            systemRequestedQuit();
            return;
        }

        // "--background" nochmal gestartet (z.B. Autostart doppelt): nichts tun
        if (commandLine.contains ("--background"))
            return;

        // z.B. über die Verknüpfung oder den Launcher nochmal gestartet: verstecktes Fenster zeigen
        showMainWindow();
    }

private:
    std::unique_ptr<AppLookAndFeel> lookAndFeel;
    std::unique_ptr<FileLogger> logger;
    ApplicationProperties appProperties;
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<PluginWindow> testWindow;
    std::unique_ptr<TrayIcon> tray;
    bool testMode = false;
};

//==============================================================================
START_JUCE_APPLICATION (VocalChainApplication)
