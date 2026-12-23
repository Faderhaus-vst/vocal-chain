#include "SettingsComponent.h"
#include "Background.h"
#include "FaderhausLink.h"
#include "MainComponent.h"

using namespace juce;
using namespace vc;

namespace
{
    const String dot = String::fromUTF8 (" \xc2\xb7 ");

    AudioPluginFormat* findFormat (AudioPluginFormatManager& manager, const String& name)
    {
        for (auto* f : manager.getFormats())
            if (f->getName() == name)
                return f;

        return nullptr;
    }

   #if JUCE_LINUX
    StringArray linuxVst2Folders()
    {
        return { File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst").getFullPathName(),
                 "/usr/lib/vst", "/usr/local/lib/vst", "/usr/lib/lxvst" };
    }
   #endif

    String defaultVst3Folder()
    {
       #if JUCE_LINUX
        return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3").getFullPathName();
       #else
        return "C:\\Program Files\\Common Files\\VST3";
       #endif
    }

    /** Erste VST2-Suche: übliche VST2-Ordner + eigene Ordner, die schon für VST3 eingetragen sind
        (z.B. ein FL-Studio-Plugin-Ordner, in dem oft .dll und .vst3 zusammen liegen). */
    void ensureInitialVst2Path (PropertiesFile& props, AudioPluginFormatManager& manager)
    {
        auto* vst2 = findFormat (manager, "VST");
        auto* vst3 = findFormat (manager, "VST3");

        if (vst2 == nullptr || props.containsKey ("lastPluginScanPath_" + vst2->getName()))
            return;

        FileSearchPath path (vst2->getDefaultLocationsToSearch());

       #if JUCE_LINUX
        for (const auto& dir : linuxVst2Folders())
       #else
        for (auto* dir : { "C:\\Program Files\\VSTPlugins", "C:\\Program Files\\Common Files\\VST2",
                           "C:\\Program Files\\Steinberg\\VSTPlugins", "C:\\Program Files\\Common Files\\Steinberg\\VST2" })
       #endif
            path.addIfNotAlreadyThere (File (dir));

        if (vst3 != nullptr)
        {
            const FileSearchPath vst3Defaults (vst3->getDefaultLocationsToSearch());
            const auto vst3Path = PluginListComponent::getLastSearchPath (props, *vst3);

            for (int i = 0; i < vst3Path.getNumPaths(); ++i)
            {
                bool isDefault = false;

                for (int j = 0; j < vst3Defaults.getNumPaths(); ++j)
                    isDefault = isDefault || vst3Path[i] == vst3Defaults[j];

                if (! isDefault)
                    path.addIfNotAlreadyThere (vst3Path[i]);
            }
        }

        path.removeNonExistentPaths();
        PluginListComponent::setLastSearchPath (props, *vst2, path);
    }

    /** VST3-Bundles und VST2-.dll in diesen Ordnern (rekursiv, keine Dateien innerhalb von .vst3-Bundles). */
    Array<File> findPluginFiles (const Array<File>& folders)
    {
        Array<File> result;
        for (auto& folder : folders)
        {
            if (! folder.isDirectory())
                continue;

            for (const auto& entry : RangedDirectoryIterator (folder, true, lang::isLinux ? "*.vst3;*.so" : "*.vst3;*.dll", File::findFilesAndDirectories))
            {
                const auto f = entry.getFile();
                if (f.getFullPathName().containsIgnoreCase (".vst3" + File::getSeparatorString()))
                    continue;
                if (f.hasFileExtension (lang::isLinux ? "so" : "dll") && f.isDirectory())
                    continue;
                result.addIfNotAlreadyThere (f);
            }
        }
        return result;
    }

    /** Gerätename nach HANDOFF §4: Name vor der ersten Klammer, Klammerinhalt als Zusatz; "(2)" bleibt am Namen. */
    std::pair<String, String> splitDeviceName (const String& full)
    {
        auto s = full.trim();
        String suffix;
        if (s.endsWithChar (')'))
        {
            const auto open = s.lastIndexOfChar ('(');
            if (open > 0 && s.substring (open + 1, s.length() - 1).containsOnly ("0123456789"))
            {
                suffix = " " + s.substring (open);
                s = s.substring (0, open).trim();
            }
        }
        const auto first = s.indexOfChar ('(');
        if (first <= 0)
            return { s + suffix, {} };
        const auto close = s.lastIndexOfChar (')');
        return { s.substring (0, first).trim() + suffix, s.substring (first + 1, close > first ? close : s.length()).trim() };
    }

    std::pair<String, String> driverName (const String& type)
    {
        if (type == "Windows Audio")                     return { "WASAPI", L ("Exklusiv aus", "exclusive off") };
        if (type == "Windows Audio (Low Latency Mode)")  return { "WASAPI Low Latency", L ("Exklusiv aus", "exclusive off") };
        if (type == "Windows Audio (Exclusive Mode)")    return { "WASAPI", L ("Exklusiv an", "exclusive on") };
        if (type == "ASIO")                              return { "ASIO", L ("niedrigste Latenz", "lowest latency") };
        return { type, {} };
    }

    String msText (double ms)
    {
        return (ms < 9.95 ? decimal (ms, 1) : String (roundToInt (ms))) + " ms";
    }
}

//==============================================================================
/** Liest VST3- und VST2-Dateien in die Plugin-Liste ein (im Hintergrund, mit Fortschritt und Abbrechen).
    Stürzt ein Plugin dabei ab, steht es in der Absturzliste und kommt beim nächsten Mal auf die Sperrliste. */
class PluginScanJob : public ThreadWithProgressWindow
{
public:
    PluginScanJob (AudioPluginFormatManager& m, KnownPluginList& k, Array<File> f, const File& pedal,
                   std::function<void (const String&)> finished)
        : ThreadWithProgressWindow (L ("Plugins einlesen", "Reading plugins"), true, true),
          manager (m), known (k), files (std::move (f)), deadMansPedal (pedal), onFinished (std::move (finished)) {}

    void run() override
    {
        PluginDirectoryScanner::applyBlacklistingsFromDeadMansPedal (known, deadMansPedal);
        deadMansPedal.deleteFile();

        auto* vst3 = findFormat (manager, "VST3");
        auto* vst2 = findFormat (manager, "VST");

        for (int i = 0; i < files.size() && ! threadShouldExit(); ++i)
        {
            const auto& file = files.getReference (i);
            auto* format = file.hasFileExtension ("vst3") ? vst3 : file.hasFileExtension ("dll") ? vst2 : nullptr;
            setProgress ((double) i / (double) jmax (1, files.size()));
            setStatusMessage (file.getFileNameWithoutExtension());

            const auto id = file.getFullPathName();
            if (format == nullptr || known.getBlacklistedFiles().contains (id) || known.isListingUpToDate (id, *format))
                continue;

            deadMansPedal.replaceWithText (id);   // falls das Plugin hier abstürzt
            OwnedArray<PluginDescription> found;
            known.scanAndAddFile (id, true, found, *format);
            deadMansPedal.deleteFile();

            if (! found.isEmpty())
                ++added;
        }
    }

    void threadComplete (bool cancelled) override
    {
        if (onFinished)
            onFinished (String (added) + (added == 1 ? L (" neu eingelesen", " newly read") : L (" neu eingelesen", " newly read"))
                        + (cancelled ? L (" (abgebrochen)", " (cancelled)") : String()));
        delete this;
    }

private:
    AudioPluginFormatManager& manager;
    KnownPluginList& known;
    Array<File> files;
    File deadMansPedal;
    std::function<void (const String&)> onFinished;
    int added = 0;
};

//==============================================================================
class SettingsComponent::Content : public Component,
                                   private Timer,
                                   private ChangeListener
{
public:
    Content (SettingsComponent& o, AudioEngine& e, PropertiesFile& p, UpdateChecker& u, const File& pedal, const String& demo)
        : owner (o), engine (e), props (p), updater (u), deadMansPedal (pedal), demoScenario (demo)
    {
        if (! isDemo())
            ensureInitialVst2Path (props, engine.getFormatManager());

        // --- Audio ---
        for (auto* f : { &driverField, &inputField, &micField, &monitorField, &bufferField })
            addChildComponent (f);
        driverField.onBeforeOpen  = [this] { fillDriver(); };
        inputField.onBeforeOpen   = [this] { fillInput(); };
        micField.onBeforeOpen     = [this] { fillMic(); };
        monitorField.onBeforeOpen = [this] { fillMonitor(); };
        bufferField.onBeforeOpen  = [this] { fillBuffer(); };
        driverField.onChange   = [this] (int id) { chooseDriver (id); };
        inputField.onChange    = [this] (int id) { chooseInput (id); };
        micField.onChange      = [this] (int id) { chooseMic (id); };
        monitorField.onChange  = [this] (int id) { chooseMonitor (id); };
        bufferField.onChange   = [this] (int id) { chooseBuffer (id); };

        exclusiveToggle.setButtonText (L ("Exklusiv – nicht im Desktop-Ton", "Exclusive – not in desktop audio"));
        exclusiveToggle.setTooltip (L ("Exklusiv kann kein anderes Programm deine Stimme als App- oder Desktop-Ton mitschneiden. "
                                       "Nur ausschalten, wenn das Gerät exklusiv nicht geht.",
                                       "In exclusive mode no other program can record your voice as app or desktop audio. "
                                       "Only turn it off if the device does not work in exclusive mode."));
        exclusiveToggle.onClick = [this]
        {
            if (isDemo())
                return;
            showError (engine.setMicOutput (engine.getMicOutputName(), exclusiveToggle.getToggleState()));
            props.setValue ("micOutputExclusive", exclusiveToggle.getToggleState());
            refreshAudio();
            relayout();
        };
        addChildComponent (exclusiveToggle);

        fh::makeSmall (windowsSoundButton);
        windowsSoundButton.setButtonText (L ("Windows-Sound öffnen", "Open Windows sound"));
       #if JUCE_LINUX
        windowsSoundButton.onClick = []
        {
            // die Soundeinstellungen des jeweiligen Desktops, sonst pavucontrol
            File ("/bin/sh").startAsProcess ("-c 'pavucontrol || gnome-control-center sound || systemsettings kcm_pulseaudio || cinnamon-settings sound'");
        };
       #else
        windowsSoundButton.onClick = [] { File ("C:\\Windows\\System32\\control.exe").startAsProcess ("mmsys.cpl"); };
       #endif
        addChildComponent (windowsSoundButton);

        // --- Plugins ---
        fh::makeSmall (addFolderButton);
        fh::setIcon (addFolderButton, ds::Icon::plus);
        addFolderButton.setButtonText (L ("Ordner hinzufügen", "Add folder"));
        addFolderButton.onClick = [this] { chooseFolderAndScan(); };
        fh::makeSmall (faderhausButton);
        faderhausButton.setButtonText (L ("Aus Faderhaus übernehmen", "Take from Faderhaus"));
        faderhausButton.onClick = [this] { scanFromFaderhaus(); };
        fh::makeSmall (openFaderhausButton);
        fh::setIcon (openFaderhausButton, ds::Icon::external);
        openFaderhausButton.setButtonText (L ("In Faderhaus öffnen", "Open in Faderhaus"));
        openFaderhausButton.onClick = [] { Faderhaus::openSettings(); };
        ds::makePrimary (scanButton);
        fh::setIcon (scanButton, ds::Icon::refresh);
        scanButton.setButtonText (L ("Ordner scannen", "Scan folders"));
        scanButton.onClick = [this] { scanFolders(); };
        fh::makeLink (listButton);
        listButton.setButtonText (L ("Liste anzeigen", "Show list"));
        listButton.onClick = [this] { showPluginList(); };
        for (auto* b : { &addFolderButton, &faderhausButton, &openFaderhausButton, &scanButton, &listButton })
            addChildComponent (b);

        // --- Fenster ---
        onTop.setToggleState (props.getBoolValue ("alwaysOnTop", false), dontSendNotification);
        onTop.onClick = [this]
        {
            if (isDemo())
                return;
            props.setValue ("alwaysOnTop", onTop.getToggleState());
            if (owner.onAlwaysOnTopChanged)
                owner.onAlwaysOnTopChanged (onTop.getToggleState());
        };

        autostart.setToggleState (isDemo() || Autostart::isEnabled(), dontSendNotification);
        autostart.onClick = [this]
        {
            if (isDemo())
                return;
            if (! Autostart::setEnabled (autostart.getToggleState()))
                autostart.setToggleState (Autostart::isEnabled(), dontSendNotification);
        };

        closeToTray.setToggleState (props.getBoolValue ("closeToTray", ! lang::isLinux), dontSendNotification);
        closeToTray.onClick = [this] { if (! isDemo()) props.setValue ("closeToTray", closeToTray.getToggleState()); };

        for (auto* b : { &onTop, &autostart, &closeToTray })
        {
            b->setTitle (b == &onTop ? L ("Immer im Vordergrund", "Always on top")
                       : b == &autostart ? L ("Mit Windows starten", "Start with Windows")
                                         : L ("Beim Schließen im Hintergrund weiterlaufen", "Keep running in the background when closed"));
            addChildComponent (b);
        }

        // --- Darstellung ---
        themeSegment.setOptions ({ L ("Wie Windows", "Like Windows"), L ("Hell", "Light"), L ("Dunkel", "Dark") });
        themeSegment.setSelected ((int) ds::Theme::get().getMode());
        themeSegment.onChange = [this] (int i)
        {
            const auto mode = (ds::ThemeMode) i;
            ds::Theme::get().setMode (mode);
            if (! isDemo())
                props.setValue ("theme", ds::Theme::modeToString (mode));
        };
        addChildComponent (themeSegment);

        languageSegment.setOptions ({ L ("Wie Windows", "Like Windows"), "English", "Deutsch" });
        languageSegment.onChange = [this] (int i)
        {
            const auto mode = i == 1 ? lang::Mode::english : i == 2 ? lang::Mode::german : lang::Mode::system;
            if (mode == lang::getMode())
                return;
            lang::setMode (mode);
            if (! isDemo())
            {
                lang::saveSharedMode (mode);
                props.setValue ("language", lang::modeToString (mode));
                props.saveIfNeeded();
            }
            // Nach dem Klick neu aufbauen (diese Ansicht wird dabei ersetzt)
            MessageManager::callAsync ([cb = owner.onLanguageChanged] { if (cb) cb(); });
        };
        addChildComponent (languageSegment);

        // --- Update ---
        ds::makePrimary (installButton);
        fh::setSvgIcon (installButton, fh::icons::download);
        installButton.setButtonText (L ("Jetzt aktualisieren", "Update now"));
        installButton.onClick = [this]
        {
            if (isDemo())
                return;
            if (owner.onUpdateStarted)
                owner.onUpdateStarted();
            updater.downloadAndInstall();
        };
        fh::setIcon (checkButton, ds::Icon::refresh);
        checkButton.setButtonText (L ("Nach Updates suchen", "Check for updates"));
        checkButton.onClick = [this] { if (! isDemo()) updater.checkForUpdates(); };
        progressButton.setInterceptsMouseClicks (false, false);
        fh::makeLink (notesLink);
        notesLink.setButtonText (L ("Versionshinweise", "Release notes"));
        notesLink.onClick = [this]
        {
            const auto url = updater.getRelease().htmlUrl;
            URL (url.isNotEmpty() ? url : "https://github.com/" + UpdateChecker::getRepoName() + "/releases").launchInDefaultBrowser();
        };
        fh::makeLink (githubLink);
        githubLink.setButtonText (L ("Auf GitHub", "On GitHub"));
        githubLink.onClick = [] { URL ("https://github.com/" + UpdateChecker::getRepoName()).launchInDefaultBrowser(); };

        for (auto* c : std::initializer_list<Component*> { &installButton, &checkButton, &progressButton, &notesLink, &githubLink })
            addChildComponent (c);

        if (! isDemo())
        {
            engine.addChangeListener (this);
            engine.getMainDevice().addChangeListener (this);
            engine.getKnownPlugins().addChangeListener (this);
        }

        refreshAll();
        startTimerHz (4);
    }

    ~Content() override
    {
        if (! isDemo())
        {
            engine.removeChangeListener (this);
            engine.getMainDevice().removeChangeListener (this);
            engine.getKnownPlugins().removeChangeListener (this);
        }
    }

    bool isDemo() const { return demoScenario.isNotEmpty(); }
    /** Bild "Standardgerät ist das Kabel": bis zum Hinweis unter "Abhören über" scrollen. */
    bool demoScrollsToEnd() const { return demoScenario == "defaultcable"; }

    static String sectionTitle (Section s)
    {
        switch (s)
        {
            case Section::audio:      return "Audio";
            case Section::plugins:    return "Plugins";
            case Section::window:     return L ("Fenster", "Window");
            case Section::appearance:
            case Section::language:   return L ("Darstellung", "Appearance");
            case Section::update:     return "Update";
        }
        return {};
    }

    void setSection (Section s)
    {
        section = s == Section::language ? Section::appearance : s;
        relayout();
    }

    void startPluginScan()
    {
        if (isDemo())
            return;

        if (Faderhaus::isInstalled())
        {
            scanFromFaderhaus();
            return;
        }

        Array<File> defaults;
        for (auto* format : engine.getFormatManager().getFormats())
            if (format->getName() == "VST3" || format->getName() == "VST")
            {
                const FileSearchPath path (format->getDefaultLocationsToSearch());
                for (int i = 0; i < path.getNumPaths(); ++i)
                    defaults.addIfNotAlreadyThere (path[i]);
            }
       #if JUCE_LINUX
        for (const auto& dir : linuxVst2Folders())
       #else
        for (auto* dir : { "C:\\Program Files\\VSTPlugins", "C:\\Program Files\\Common Files\\VST2",
                           "C:\\Program Files\\Steinberg\\VSTPlugins", "C:\\Program Files\\Common Files\\Steinberg\\VST2" })
       #endif
            defaults.addIfNotAlreadyThere (File (dir));

        runScan (findPluginFiles (defaults));
    }

    //==============================================================================
    static constexpr int rowPad = AM::settingsRowPadY, fieldH = M::inputH, labelH = 19, descH = 17;

    void layoutAll (int width)
    {
        labels.clear();
        texts.clear();
        seps.clear();
        folderRows.clear();
        versionArea = {};

        for (auto* c : getChildren())
            c->setVisible (false);
        for (auto* b : folderRemoveButtons)
            b->setVisible (false);

        int y = 42;   // unter dem Titel (18/700)
        bool first = true;

        // Zeile: Label (+ Beschreibung) und darunter das Bedienelement; Trennlinie davor
        const auto row = [&] (const String& title, const String& desc, int controlH, std::function<void (Rectangle<int>)> place)
        {
            if (! first)
            {
                seps.push_back (y);
                y += rowPad;
            }
            first = false;
            labels.push_back ({ Rectangle<int> (0, y, width, labelH), title, true });
            y += labelH;
            if (desc.isNotEmpty())
            {
                const int h = jmax (descH, (int) std::ceil (fh::wrappedHeight (desc, fh::sans (AM::small), (float) width, 0, 1.4f)));
                labels.push_back ({ Rectangle<int> (0, y, width, h), desc, false });
                y += h;
            }
            if (controlH > 0)
            {
                y += 10;
                place (Rectangle<int> (0, y, width, controlH));
                y += controlH;
            }
            y += rowPad;
        };

        // Schalter-Zeile: Label + Beschreibung links, Schalter rechts daneben
        const auto switchRow = [&] (ToggleButton& b, const String& desc)
        {
            if (! first)
            {
                seps.push_back (y);
                y += rowPad;
            }
            first = false;
            const int textW = width - AM::switchW - 20;
            const int dh = (int) std::ceil (fh::wrappedHeight (desc, fh::sans (AM::small), (float) textW, 0, 1.4f));
            labels.push_back ({ Rectangle<int> (0, y, textW, labelH), b.getTitle(), true });
            labels.push_back ({ Rectangle<int> (0, y + labelH, textW, dh), desc, false });
            const int h = labelH + dh;
            b.setButtonText ({});
            b.setBounds (width - AM::switchW, y + h / 2 - AM::switchH / 2, AM::switchW, AM::switchH);
            b.setVisible (true);
            y += h + rowPad;
        };

        const auto textHeight = [width] (const String& s, float size) { return (int) std::ceil (fh::wrappedHeight (s, fh::sans (size), (float) width - 16.0f, 0, 1.4f)); };
        const auto addText = [&] (Rectangle<int> r, const String& s, Colour c, Colour dotColour = {}, float size = AM::small)
        {
            texts.push_back ({ r, s, fh::sans (size), c, dotColour, ! dotColour.isTransparent() });
        };
        const auto showField = [] (Component& c, Rectangle<int> r) { c.setBounds (r); c.setVisible (true); };

        switch (section)
        {
            case Section::audio:
            {
                {
                    const auto problem = driverProblem;
                    const int extra = problem.isNotEmpty() ? 8 + textHeight (problem, AM::small) + 8 + M::ctlSmallH : 0;
                    row (L ("Treiber", "Driver"), {}, fieldH + extra, [&] (Rectangle<int> r)
                    {
                        showField (driverField, r.removeFromTop (fieldH));
                        if (problem.isNotEmpty())
                        {
                            r.removeFromTop (8);
                            addText (r.removeFromTop (textHeight (problem, AM::small)), problem, T().dangerInk, T().statusErr, AM::small);
                            r.removeFromTop (8);
                            showField (windowsSoundButton, r.removeFromTop (M::ctlSmallH).withWidth (fh::idealButtonWidth (windowsSoundButton)));
                        }
                    });
                }
                row (L ("Eingang", "Input"), L ("Dein Mikrofon", "Your microphone"), fieldH, [&] (Rectangle<int> r) { showField (inputField, r); });
                {
                    const auto problem = micProblem;
                    const auto info = micInfo;
                    const int extra = (lang::isLinux ? 0 : 12 + AM::switchH) + (problem.isNotEmpty() ? 10 + textHeight (problem, AM::small) : 0)
                                    + (info.isNotEmpty() ? 10 + textHeight (info, AM::small) : 0);
                    row (L ("Für andere Programme", "For other programs"),
                         L ("Der Ausgang, den Discord, OBS usw. als Mikrofon nutzen.", "The output that Discord, OBS etc. use as the microphone."),
                         fieldH + extra, [&] (Rectangle<int> r)
                    {
                        showField (micField, r.removeFromTop (fieldH));
                        micField.setError (problem.isNotEmpty());
                       #if ! JUCE_LINUX   // dort gibt es "exklusiv" nicht
                        r.removeFromTop (12);
                        exclusiveToggle.setButtonText (L ("Exklusiv – nicht im Desktop-Ton", "Exclusive – not in desktop audio"));
                        showField (exclusiveToggle, r.removeFromTop (AM::switchH).withWidth (jmin (r.getWidth(), fh::FhLookAndFeel::toggleWidth (exclusiveToggle))));
                       #endif
                        if (problem.isNotEmpty())
                        {
                            r.removeFromTop (10);
                            addText (r.removeFromTop (textHeight (problem, AM::small)), problem, T().textBody, T().statusUpd, AM::small);
                        }
                        if (info.isNotEmpty())
                        {
                            r.removeFromTop (10);
                            addText (r.removeFromTop (textHeight (info, AM::small)), info, T().textLabel, {}, AM::small);
                        }
                    });
                }
                {
                    const auto problem = monitorProblem;
                    const int extra = problem.isNotEmpty() ? 10 + textHeight (problem, AM::small) : 0;
                    row (L ("Abhören über", "Monitor via"), L ("Nur mit „Abhören an“", "Only with “Monitor on”"), fieldH + extra, [&] (Rectangle<int> r)
                    {
                        showField (monitorField, r.removeFromTop (fieldH));
                        monitorField.setError (problem.isNotEmpty());
                        if (problem.isNotEmpty())
                        {
                            r.removeFromTop (10);
                            addText (r, problem, T().dangerInk, T().statusErr, AM::small);
                        }
                    });
                }
                row (L ("Puffer", "Buffer"), L ("Kleiner = weniger Verzögerung, aber mehr Last.", "Smaller = less delay, but more load."), fieldH, [&] (Rectangle<int> r)
                {
                    showField (bufferField, r.removeFromLeft (jmin (240, r.getWidth() / 2)));
                    r.removeFromLeft (14);
                    addText (r, latencyText, T().textLabel, {}, 13.0f);
                });
                break;
            }

            case Section::plugins:
            {
                const int folderW = jmin (width, 274);
                const int listH = folders.size() * 42 + (folders.isEmpty() ? 0 : 6);
                row (L ("Plugin-Ordner", "Plugin folders"), L ("Hier sucht Vocal Chain nach VST3- und VST2-Plugins.", "Vocal Chain looks for VST3 and VST2 plugins here."),
                     listH + M::ctlSmallH, [&] (Rectangle<int> r)
                {
                    while (folderRemoveButtons.size() < folders.size())
                    {
                        auto* b = folderRemoveButtons.add (new IconButton (L ("Ordner entfernen", "Remove folder"), ds::Icon::close, false));
                        b->setIconSize (16.0f);
                        addChildComponent (b);
                    }
                    for (int i = 0; i < folders.size(); ++i)
                    {
                        const auto fr = r.removeFromTop (40).withWidth (folderW);
                        r.removeFromTop (2);
                        folderRows.push_back (fr);
                        auto* b = folderRemoveButtons[i];
                        b->setTooltip (L ("Ordner entfernen", "Remove folder"));
                        b->onClick = [this, i] { removeFolder (i); };
                        b->setBounds (fr.getRight() - 6 - 28, fr.getCentreY() - 14, 28, 28);
                        b->setVisible (true);
                    }
                    if (! folders.isEmpty())
                        r.removeFromTop (4);
                    showField (addFolderButton, r.removeFromTop (M::ctlSmallH).withWidth (fh::idealButtonWidth (addFolderButton)));
                });

                if (isDemo() || Faderhaus::isInstalled())
                    row (L ("Ordner aus Faderhaus", "Folders from Faderhaus"),
                         L ("Die Plugin-Ordner, die du in Faderhaus eingestellt hast.", "The plugin folders you set up in Faderhaus."),
                         M::ctlSmallH, [&] (Rectangle<int> r)
                    {
                        const int w1 = fh::idealButtonWidth (faderhausButton);
                        showField (faderhausButton, r.removeFromLeft (w1));
                        r.removeFromLeft (8);
                        showField (openFaderhausButton, r.removeFromLeft (fh::idealButtonWidth (openFaderhausButton)));
                    });

                const int statusH = textHeight (pluginStatus, 13.0f);
                row ("Scan", {}, jmax (M::ctlH, statusH), [&] (Rectangle<int> r)
                {
                    const int sw = fh::idealButtonWidth (scanButton);
                    showField (scanButton, r.removeFromLeft (sw).withHeight (M::ctlH));
                    r.removeFromLeft (16);
                    const int lw = fh::idealButtonWidth (listButton);
                    const auto f = fh::sans (13.0f);
                    const int tw = jmin (r.getWidth() - lw - 12 - 14, (int) std::ceil (fh::textWidth (f, pluginStatus)) + 2);
                    addText (Rectangle<int> (r.getX(), r.getY(), tw + 14, M::ctlH), pluginStatus, T().textLabel, T().statusOk, 13.0f);
                    showField (listButton, Rectangle<int> (r.getX() + tw + 14 + 12, r.getY(), lw, M::ctlH));
                });
                break;
            }

            case Section::window:
                onTop.setTitle (L ("Immer im Vordergrund", "Always on top"));
                switchRow (onTop, L ("Das Fenster bleibt über anderen Programmen.", "The window stays above other programs."));
                switchRow (autostart, L ("Vocal Chain startet beim Anmelden im Hintergrund.", "Vocal Chain starts in the background when you sign in."));
                switchRow (closeToTray, L ("Die Kette läuft weiter, das Symbol bleibt im Infobereich.", "The chain keeps running, the icon stays in the notification area."));
                break;

            case Section::appearance:
            case Section::language:
                row (L ("Darstellung", "Appearance"), L ("Hell, dunkel oder so, wie es in Windows eingestellt ist.", "Light, dark or the way it is set in Windows."),
                     M::segTrackH, [&] (Rectangle<int> r) { showField (themeSegment, r.withWidth (themeSegment.idealWidth() + 4)); });
                row (L ("Sprache", "Language"),
                     L ("„Wie Windows“ folgt der Systemsprache: Deutsch bei deutschem Windows, sonst Englisch. Gilt auch für Audio Splitter.",
                        "“Like Windows” follows the system language: German on a German Windows, otherwise English. Also applies to Audio Splitter."),
                     M::segTrackH, [&] (Rectangle<int> r) { showField (languageSegment, r.withWidth (languageSegment.idealWidth() + 4)); });
                break;

            case Section::update:
            {
                const int msgH = updateMessage.isNotEmpty() ? 10 + textHeight (updateMessage, AM::small) : 0;
                // Versionshinweise des neuen Release in der eingestellten Sprache
                const int notesTextH = releaseNotes.isNotEmpty()
                                         ? (int) std::ceil (fh::wrappedHeight (releaseNotes, fh::sans (AM::small), (float) width, 0, 1.4f)) : 0;
                const int notesH = releaseNotes.isNotEmpty() ? 14 + labelH + 4 + notesTextH : 0;
                row ("Version", {}, 20 + 8 + M::ctlH + msgH + notesH + 6 + 22, [&] (Rectangle<int> r)
                {
                    versionArea = r.removeFromTop (20);
                    r.removeFromTop (8);
                    auto b = r.removeFromTop (M::ctlH);
                    if (isProgress)
                    {
                        showField (progressButton, b.removeFromLeft (220));
                        b.removeFromLeft (10);
                    }
                    if (showInstall)
                    {
                        const int w = fh::idealButtonWidth (installButton);
                        showField (installButton, b.removeFromLeft (w));
                        b.removeFromLeft (12);
                    }
                    showField (checkButton, b.removeFromLeft (fh::idealButtonWidth (checkButton)));
                    if (updateMessage.isNotEmpty())
                    {
                        r.removeFromTop (10);
                        addText (r.removeFromTop (msgH - 10), updateMessage, updateIsError ? T().dangerInk : T().textLabel, {}, AM::small);
                    }
                    if (releaseNotes.isNotEmpty())
                    {
                        r.removeFromTop (14);
                        labels.push_back ({ r.removeFromTop (labelH), L ("Neu in {0}", "What's new in {0}").replace ("{0}", releaseVersion), true });
                        r.removeFromTop (4);
                        labels.push_back ({ r.removeFromTop (notesTextH), releaseNotes, false });
                    }
                    r.removeFromTop (6);
                    auto links = r.removeFromTop (22);
                    showField (notesLink, links.removeFromLeft (fh::idealButtonWidth (notesLink)));
                    links.removeFromLeft (28);
                    showField (githubLink, links.removeFromLeft (fh::idealButtonWidth (githubLink)));
                });
                break;
            }
        }

        contentHeight = y + 10;
        setSize (width, jmax (contentHeight, minimumHeight));
        repaint();
    }

    int contentHeight = 0, minimumHeight = 0;

    void paint (Graphics& g) override
    {
        const auto& t = T();

        g.setColour (t.textTitle);
        g.setFont (Font (fh::sans (AM::h2, ds::Weight::bold)));
        g.drawText (sectionTitle (section), Rectangle<int> (0, 0, getWidth(), 30), Justification::centredLeft, true);

        for (auto y : seps)
            fh::paint::line (g, 0.0f, (float) getWidth(), (float) y);

        for (auto& l : labels)
        {
            if (l.title)
            {
                g.setFont (Font (fh::sans (AM::rowTitle, ds::Weight::semiBold)));
                g.setColour (t.textTitle);
                g.drawText (l.text, l.area, Justification::centredLeft, true);
            }
            else
                fh::drawWrapped (g, l.text, fh::sans (AM::small), t.textLabel, l.area.toFloat(), 0, 1.4f);
        }

        // Ordnerliste: Zeilen 40, Fläche fillSoft, Ordner-Icon, Pfad, "VST3 · VST2 · mit Unterordnern"
        for (size_t i = 0; i < folderRows.size() && i < (size_t) folders.size(); ++i)
        {
            const auto r = folderRows[i].toFloat();
            g.setColour (t.fill);
            g.fillRoundedRectangle (r, 10.0f);
            fh::paint::svgIcon (g, fh::icons::folder, Rectangle<float> (18.0f, 18.0f).withCentre ({ r.getX() + 17.0f, r.getCentreY() }), t.textLabel);
            const auto text = r.withTrimmedLeft (34.0f).withTrimmedRight (40.0f);
            g.setColour (t.textTitle);
            g.setFont (Font (fh::sans (AM::rowTitle, ds::Weight::semiBold)));
            g.drawText (folders[(int) i], text.withHeight (20.0f).translated (0.0f, 2.0f), Justification::centredLeft, true);
            g.setColour (t.textLabel);
            g.setFont (Font (fh::sans (AM::small)));
            g.drawText (L ("VST3 · VST2 · mit Unterordnern", "VST3 · VST2 · with subfolders"), text.withTrimmedTop (21.0f).withHeight (16.0f),
                        Justification::centredLeft, true);
        }

        for (auto& tx : texts)
        {
            auto r = tx.area.toFloat();
            if (tx.hasDot)
            {
                fh::paint::statusDot (g, { r.getX() + 3.5f, r.getHeight() > 24.0f ? r.getCentreY() : r.getY() + 9.0f }, tx.dot);
                r.removeFromLeft (14.0f);
            }
            if (fh::textWidth (tx.font, tx.text) <= r.getWidth())
            {
                g.setFont (Font (tx.font));
                g.setColour (tx.colour);
                g.drawText (tx.text, r.getHeight() > 24.0f ? r : r.withHeight (18.0f), Justification::centredLeft, true);
            }
            else
                fh::drawWrapped (g, tx.text, tx.font, tx.colour, r, 0, 1.4f);
        }

        // Version: "Vocal Chain 1.4.4  ● 1.5.0 verfügbar" bzw. "● aktuell"
        if (! versionArea.isEmpty())
        {
            const auto f = fh::sans (14.0f, ds::Weight::semiBold);
            g.setFont (Font (f));
            g.setColour (t.textTitle);
            auto r = versionArea.toFloat();
            const auto name = "Vocal Chain " + currentVersion;
            const float w = fh::textWidth (f, name) + 1.0f;
            g.drawText (name, r.removeFromLeft (w), Justification::centredLeft, false);
            if (versionStatus.isNotEmpty())
            {
                r.removeFromLeft (16.0f);
                fh::paint::statusDot (g, { r.getX() + 3.5f, r.getCentreY() + 1.0f }, versionIsNew ? t.statusUpd : t.statusOk);
                r.removeFromLeft (16.0f);
                g.setColour (t.textBody);
                g.setFont (Font (fh::sans (13.5f, ds::Weight::medium)));
                g.drawText (versionStatus, r, Justification::centredLeft, true);
            }
        }
    }

    //==============================================================================
    void refreshAll()
    {
        refreshAudio();
        refreshPlugins();
        refreshLanguage();
        refreshUpdate();
        relayout();
    }

    void relayout()
    {
        if (getWidth() > 0)
            layoutAll (getWidth());
    }

private:
    struct Label  { Rectangle<int> area; String text; bool title = false; };
    struct Text   { Rectangle<int> area; String text; FontOptions font; Colour colour; Colour dot; bool hasDot = false; };

    void timerCallback() override
    {
        if (isDemo())
            return;
        const auto before = std::make_tuple (driverProblem, micProblem, monitorProblem, micInfo, updateMessage, versionStatus,
                                             showInstall, isProgress, releaseNotes);
        refreshAudioWarnings();
        refreshUpdate();
        const auto after = std::make_tuple (driverProblem, micProblem, monitorProblem, micInfo, updateMessage, versionStatus,
                                            showInstall, isProgress, releaseNotes);
        if (before != after)
            relayout();
        else
            repaint();
    }

    void changeListenerCallback (ChangeBroadcaster* source) override
    {
        if (source == &engine.getKnownPlugins())
            refreshPlugins();
        else
            refreshAudio();
        relayout();
    }

    //==============================================================================
    // Audio
    void refreshAudio()
    {
        if (isDemo())
        {
            driverField.setDisplay ("WASAPI Low Latency", L ("Exklusiv aus", "exclusive off"));
            inputField.setDisplay ("Focusrite USB", L ("Eingang 1", "Input 1"));
            micField.setDisplay ("CABLE Input", "VB-Audio Virtual Cable");
            if (demoScenario == "defaultcable")
            {
                // Windows-Standardgerät ist gerade das Kabel: nicht abhören
                monitorField.setDisplay (L ("Windows-Standard", "Windows default"), "CABLE Input (VB-Audio Virtual Cable)");
                monitorProblem = blockedMonitorText ("CABLE Input (VB-Audio Virtual Cable)");
            }
            else
            {
                monitorField.setDisplay (L ("Windows-Standard", "Windows default"), L ("Kopfhörer (Focusrite USB)", "Headphones (Focusrite USB)"));
                monitorProblem = {};
            }
            exclusiveToggle.setToggleState (true, dontSendNotification);
            micInfo = L ("In Discord, OBS usw. als Mikrofon „CABLE Output (VB-Audio Virtual Cable)“ wählen.",
                         "In Discord, OBS etc. choose “CABLE Output (VB-Audio Virtual Cable)” as the microphone.");
            bufferField.setDisplay ("441 Samples", L ("10 ms · 44,1 kHz", "10 ms · 44.1 kHz"));
            latencyText = L ("Latenz ≈ 20 ms", "Latency ≈ 20 ms");
            return;
        }

        auto& dm = engine.getMainDevice();
        const auto setup = dm.getAudioDeviceSetup();
        auto* dev = dm.getCurrentAudioDevice();

        const auto d = driverName (dm.getCurrentAudioDeviceType());
        driverField.setDisplay (d.first, d.second);

        // Eingang: Gerät · Eingang n (Mono) bzw. Eingang 1 + 2 (Stereo)
        {
            const auto n = splitDeviceName (setup.inputDeviceName);
            String channel;
            const int first = setup.inputChannels.findNextSetBit (0);
            if (dev != nullptr && first >= 0)
            {
                const int second = setup.inputChannels.findNextSetBit (first + 1);
                channel = (engine.isMonoInput() || second < 0) ? L ("Eingang ", "Input ") + String (first + 1)
                                                               : L ("Eingang ", "Input ") + String (first + 1) + " + " + String (second + 1);
            }
            if (setup.inputDeviceName.isEmpty())
                inputField.setDisplay (L ("Kein Eingang", "No input"), {});
            else
                inputField.setDisplay (n.first, n.second.isNotEmpty() && channel.isNotEmpty() ? n.second + dot + channel
                                                                                              : (channel.isNotEmpty() ? channel : n.second));
        }

        {
            const auto mic = engine.getMicOutputName();
            if (mic.isEmpty())
                micField.setDisplay (L ("Aus", "Off"), L ("kein Ausgang", "no output"));
            else
            {
                const auto n = splitDeviceName (mic);
                micField.setDisplay (n.first, n.second);
            }
            exclusiveToggle.setToggleState (engine.isMicOutputExclusiveWanted(), dontSendNotification);
            exclusiveToggle.setEnabled (mic.isNotEmpty());
        }

        {
            const auto target = engine.getMonitorTarget();
            const auto name = engine.getMonitorOutputDisplayName();
            if (target == AudioEngine::MonitorTarget::systemDefault)
                monitorField.setDisplay (L ("Windows-Standard", "Windows default"), name.isNotEmpty() ? name : L ("kein Gerät", "no device"));
            else if (target == AudioEngine::MonitorTarget::none || name.isEmpty())
                monitorField.setDisplay (L ("Aus", "Off"), L ("nicht abhören", "no monitoring"));
            else
            {
                const auto n = splitDeviceName (name);
                monitorField.setDisplay (n.first, target == AudioEngine::MonitorTarget::driverOutput ? L ("Treiber, geringste Latenz", "driver, lowest latency")
                                                                                                     : n.second);
            }
        }

        if (dev != nullptr && dev->getCurrentSampleRate() > 0)
        {
            const auto sr = dev->getCurrentSampleRate();
            const auto bs = dev->getCurrentBufferSizeSamples();
            bufferField.setDisplay (String (bs) + " Samples", msText (bs * 1000.0 / sr) + dot + decimal (sr / 1000.0, 1) + " kHz");
            auto lat = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
            if (lat <= 0)
                lat = 2 * bs;
            latencyText = L ("Latenz ≈ ", "Latency ≈ ") + String (roundToInt ((lat + engine.getTotalPluginLatencySamples()) * 1000.0 / sr)) + " ms";
        }
        else
        {
            bufferField.setDisplay ("–", {});
            latencyText = {};
        }

        refreshAudioWarnings();
    }

    void refreshAudioWarnings()
    {
        if (isDemo())
            return;

        driverProblem = engine.getMainDevice().getCurrentAudioDevice() != nullptr
            ? String()
            : L ("Kein Audiogerät aktiv. Häufigste Ursache: Eingang und Ausgang laufen in Windows mit unterschiedlicher "
                 "Samplerate. Stell in den Windows-Soundeinstellungen bei beiden Geräten dasselbe Format ein, z. B. 48000 Hz.",
                 "No audio device active. Most common cause: input and output run at different sample rates in Windows. "
                 "Set the same format for both devices in the Windows sound settings, e.g. 48000 Hz.");

        micProblem = engine.getDoubleVoiceWarning();
        if (engine.getMicOutputName().isEmpty())
            micProblem = L ("Kein Ausgang gewählt – andere Programme bekommen dein bearbeitetes Mikrofon nicht. "
                            "Installiere ein virtuelles Kabel (VB-CABLE) und wähle hier „CABLE Input“.",
                            "No output selected – other programs don't get your processed microphone. "
                            "Install a virtual cable (VB-CABLE) and pick “CABLE Input” here.");
        else if (! engine.isMicOutputRunning())
            micProblem = L ("Der Ausgang lässt sich gerade nicht öffnen.", "The output cannot be opened right now.");

        const auto mic = engine.getMicOutputName();
        if (lang::isLinux && mic == "Vocal Chain Cable")
        {
            micInfo = L ("In Discord, OBS usw. als Mikrofon „{0}“ wählen.", "In Discord, OBS etc. choose “{0}” as the microphone.").replace ("{0}", "Vocal Chain");
        }
        else
        micInfo = AudioEngine::looksLikeVirtualCable (mic) && mic.containsIgnoreCase ("CABLE Input")
                      ? L ("In Discord, OBS usw. als Mikrofon „{0}“ wählen.", "In Discord, OBS etc. choose “{0}” as the microphone.")
                            .replace ("{0}", mic.replace ("Input", "Output"))
                      : String();

        monitorProblem = {};
        const auto monTarget = engine.getMonitorTarget();
        if (monTarget == AudioEngine::MonitorTarget::systemDefault && engine.isMonitorBlockedByMicOut())
            monitorProblem = blockedMonitorText (engine.getMonitorOutputDisplayName());
        else if (monTarget == AudioEngine::MonitorTarget::systemDefault && engine.getMonitorOutputDisplayName().isEmpty())
            monitorProblem = L ("Windows hat gerade kein Standard-Wiedergabegerät.", "Windows has no default playback device right now.");
        else if ((monTarget == AudioEngine::MonitorTarget::device || monTarget == AudioEngine::MonitorTarget::systemDefault) && ! engine.canMonitor())
            monitorProblem = L ("Das Gerät lässt sich gerade nicht öffnen.", "The device cannot be opened right now.");
        else if (auto* mainDev = engine.getMainDevice().getCurrentAudioDevice(); mainDev != nullptr && engine.isMicOutputRunning())
        {
            const auto a = mainDev->getCurrentSampleRate();
            const auto b = engine.getMicOutDevice().getCurrentAudioDevice() != nullptr ? engine.getMicOutDevice().getCurrentAudioDevice()->getCurrentSampleRate() : a;
            if (std::abs (a - b) > 1.0)
                micProblem = L ("Samplerate unterschiedlich ({0} / {1} Hz) – bitte bei Eingang und Ausgang gleich einstellen.",
                                "Different sample rates ({0} / {1} Hz) – please set input and output to the same rate.")
                                 .replace ("{0}", String ((int) a)).replace ("{1}", String ((int) b));
        }
    }

    void fillDriver()
    {
        driverField.clear();
        if (isDemo())
            return;
        auto& dm = engine.getMainDevice();
        const auto& types = dm.getAvailableDeviceTypes();
        for (int i = 0; i < types.size(); ++i)
        {
            const auto d = driverName (types[i]->getTypeName());
            driverField.addItem (i + 1, d.first, d.second);
            if (types[i]->getTypeName() == dm.getCurrentAudioDeviceType())
                driverField.setSelectedId (i + 1);
        }
        if (auto* dev = dm.getCurrentAudioDevice(); dev != nullptr && dev->hasControlPanel())
        {
            driverField.addSeparator();
            driverField.addItem (900, L ("Treiber-Einstellungen öffnen …", "Open driver settings …"));
        }
    }

    void chooseDriver (int id)
    {
        if (isDemo())
            return;
        auto& dm = engine.getMainDevice();
        if (id == 900)
        {
            if (auto* dev = dm.getCurrentAudioDevice(); dev != nullptr && dev->showControlPanel())
                dm.restartLastAudioDevice();
            return;
        }
        const auto& types = dm.getAvailableDeviceTypes();
        if (isPositiveAndBelow (id - 1, types.size()))
        {
            dm.setCurrentAudioDeviceType (types[id - 1]->getTypeName(), true);
            // Getrennte Ein-/Ausgänge (WASAPI, DirectSound): der Treiber gibt nichts selbst aus
            if (auto* type = dm.getCurrentDeviceTypeObject(); type != nullptr && type->hasSeparateInputsAndOutputs())
            {
                auto setup = dm.getAudioDeviceSetup();
                setup.outputDeviceName = {};
                dm.setAudioDeviceSetup (setup, true);
            }
        }
        refreshAudio();
        relayout();
    }

    void applySetup (AudioDeviceManager::AudioDeviceSetup setup, AudioDeviceManager& dm)
    {
        const auto error = dm.setAudioDeviceSetup (setup, true);
        if (error.isNotEmpty())
            AlertWindow::showAsync (MessageBoxOptions::makeOptionsOk (MessageBoxIconType::WarningIcon, L ("Audiogerät", "Audio device"),
                                                                      error, "OK", this), nullptr);
        refreshAudio();
        relayout();
    }

    // Eingang: id = Gerät × 100 + Option (0 = Standard, 1..64 = Mono-Kanal, 65.. = Stereo-Paar)
    void fillInput()
    {
        inputField.clear();
        if (isDemo())
            return;
        auto& dm = engine.getMainDevice();
        auto* type = dm.getCurrentDeviceTypeObject();
        if (type == nullptr)
            return;
        const auto setup = dm.getAudioDeviceSetup();
        const auto names = type->getDeviceNames (true);
        auto* dev = dm.getCurrentAudioDevice();
        const int first = setup.inputChannels.findNextSetBit (0);
        const int second = first >= 0 ? setup.inputChannels.findNextSetBit (first + 1) : -1;

        for (int i = 0; i < names.size(); ++i)
        {
            const auto n = splitDeviceName (names[i]);
            const int base = (i + 1) * 100;
            if (names[i] == setup.inputDeviceName && dev != nullptr)
            {
                const int numCh = jmin (64, dev->getInputChannelNames().size());
                for (int c = 0; c < numCh; ++c)
                {
                    inputField.addItem (base + 1 + c, n.first, L ("Eingang ", "Input ") + String (c + 1));
                    if (c == first && (engine.isMonoInput() || second < 0))
                        inputField.setSelectedId (base + 1 + c);
                }
                for (int c = 0; c + 1 < numCh && c < 8; c += 2)
                {
                    inputField.addItem (base + 65 + c, n.first, L ("Eingang ", "Input ") + String (c + 1) + " + " + String (c + 2) + " (Stereo)");
                    if (c == first && second == c + 1 && ! engine.isMonoInput())
                        inputField.setSelectedId (base + 65 + c);
                }
            }
            else
                inputField.addItem (base, n.first, n.second);
        }
    }

    void chooseInput (int id)
    {
        if (isDemo())
            return;
        auto& dm = engine.getMainDevice();
        auto* type = dm.getCurrentDeviceTypeObject();
        if (type == nullptr)
            return;
        const auto names = type->getDeviceNames (true);
        const int device = id / 100 - 1, option = id % 100;
        if (! isPositiveAndBelow (device, names.size()))
            return;

        auto setup = dm.getAudioDeviceSetup();
        setup.inputDeviceName = names[device];
        if (! type->hasSeparateInputsAndOutputs())
            setup.outputDeviceName = names[device];
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();

        bool mono = true;
        if (option == 0)            setup.inputChannels.setBit (0);
        else if (option < 65)       setup.inputChannels.setBit (option - 1);
        else
        {
            setup.inputChannels.setBit (option - 65);
            setup.inputChannels.setBit (option - 64);
            mono = false;
        }

        engine.setMonoInput (mono);
        props.setValue ("monoInput", mono);
        applySetup (setup, dm);
    }

    // Ausgang für andere Programme: 1 = aus, 10 + i = Wiedergabegerät i
    void fillMic()
    {
        micField.clear();
        if (isDemo())
            return;
        micField.addItem (1, L ("Aus", "Off"), L ("kein Ausgang", "no output"));
        micField.setSelectedId (1);
        playbackNames = engine.getPlaybackDeviceNames();
        bool cableHeader = false, otherHeader = false;
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < playbackNames.size(); ++i)
            {
                const bool cable = AudioEngine::looksLikeVirtualCable (playbackNames[i]);
                if (cable != (pass == 0))
                    continue;
                if (cable && ! cableHeader)   { micField.addSectionHeader (L ("Virtuelle Kabel (empfohlen)", "Virtual cables (recommended)")); cableHeader = true; }
                if (! cable && ! otherHeader) { micField.addSectionHeader (L ("Hörbare Geräte (Doppelton im Stream!)", "Audible devices (doubled voice in streams!)")); otherHeader = true; }
                const auto n = splitDeviceName (playbackNames[i]);
                micField.addItem (10 + i, n.first, n.second);
                if (playbackNames[i] == engine.getMicOutputName())
                    micField.setSelectedId (10 + i);
            }
    }

    void chooseMic (int id)
    {
        if (isDemo())
            return;
        const auto name = id == 1 ? String() : playbackNames[id - 10];
        showError (engine.setMicOutput (name, engine.isMicOutputExclusiveWanted()));
        props.setValue ("micOutput", name);
        // Abhören auf demselben Gerät wäre doppelt
        if (name.isNotEmpty() && engine.getMonitorDeviceName() == name)
        {
            engine.setMonitorOutput (AudioEngine::MonitorTarget::none, {});
            props.setValue ("monitorTarget", 0);
            props.setValue ("monitorDevice", String());
        }
        refreshAudio();
        relayout();
    }

    /** Hinweis: Windows-Standardgerät ist der Mikrofon-Ausgang - darüber wird nicht abgehört. */
    static String blockedMonitorText (const String& device)
    {
        return L ("Das Windows-Standardgerät ist gerade „{0}“ – der Ausgang für andere Programme. Darüber wird nicht abgehört, "
                  "sonst wäre deine Stimme doppelt im Stream. Stell in Windows ein anderes Standardgerät ein oder wähl hier ein Gerät.",
                  "The Windows default device is currently “{0}” – the output for other programs. Monitoring is off there, "
                  "otherwise your voice would be doubled in streams. Set another default device in Windows or pick a device here.")
            .replace ("{0}", device);
    }

    // Abhören über: 1 = aus, 2 = Ausgang des Treibers (nur ASIO), 3 = Windows-Standardgerät, 10 + i = Wiedergabegerät i
    void fillMonitor()
    {
        monitorField.clear();
        if (isDemo())
            return;
        monitorField.addItem (1, L ("Aus", "Off"), L ("nicht abhören", "no monitoring"));
        monitorField.setSelectedId (1);

        auto& dm = engine.getMainDevice();
        if (auto* type = dm.getCurrentDeviceTypeObject(); type != nullptr && ! type->hasSeparateInputsAndOutputs()
                                                         && dm.getCurrentAudioDevice() != nullptr)
        {
            monitorField.addItem (2, dm.getCurrentAudioDevice()->getName(), L ("Treiber, geringste Latenz", "driver, lowest latency"));
            if (engine.getMonitorTarget() == AudioEngine::MonitorTarget::driverOutput)
                monitorField.setSelectedId (2);
        }

        {
            const auto def = engine.getSystemDefaultPlaybackDevice();
            const bool isMic = def.isNotEmpty() && def == engine.getMicOutputName();
            monitorField.addItem (3, L ("Windows-Standardgerät", "Windows default device"),
                                  def.isEmpty() ? L ("kein Gerät", "no device")
                                                : isMic ? def + fh::dotSep() + L ("für andere Programme", "for other programs") : def);
            if (engine.getMonitorTarget() == AudioEngine::MonitorTarget::systemDefault)
                monitorField.setSelectedId (3);
        }

        monitorField.addSectionHeader (L ("Wiedergabegeräte", "Playback devices"));
        playbackNames = engine.getPlaybackDeviceNames();
        for (int i = 0; i < playbackNames.size(); ++i)
        {
            const auto n = splitDeviceName (playbackNames[i]);
            const bool isMic = playbackNames[i] == engine.getMicOutputName();
            monitorField.addItem (10 + i, n.first, isMic ? L ("für andere Programme", "for other programs") : n.second, ! isMic);
            if (engine.getMonitorTarget() == AudioEngine::MonitorTarget::device && playbackNames[i] == engine.getMonitorDeviceName())
                monitorField.setSelectedId (10 + i);
        }
    }

    void chooseMonitor (int id)
    {
        if (isDemo())
            return;
        const auto target = id == 1 ? AudioEngine::MonitorTarget::none
                          : id == 2 ? AudioEngine::MonitorTarget::driverOutput
                          : id == 3 ? AudioEngine::MonitorTarget::systemDefault : AudioEngine::MonitorTarget::device;
        const auto name = id >= 10 ? playbackNames[id - 10] : String();
        showError (engine.setMonitorOutput (target, name));
        props.setValue ("monitorTarget", (int) target);
        props.setValue ("monitorDevice", name);
        refreshAudio();
        relayout();
    }

    void showError (const String& error)
    {
        if (error.isNotEmpty())
            AlertWindow::showAsync (MessageBoxOptions::makeOptionsOk (MessageBoxIconType::WarningIcon, L ("Audiogerät", "Audio device"),
                                                                      error, "OK", this), nullptr);
    }

    // Puffer: id = Samples; Samplerate: 1 000 000 + Hz
    void fillBuffer()
    {
        bufferField.clear();
        if (isDemo())
            return;
        auto* dev = engine.getMainDevice().getCurrentAudioDevice();
        if (dev == nullptr)
            return;
        const auto sr = dev->getCurrentSampleRate();
        bufferField.addSectionHeader (L ("Puffer", "Buffer"));
        for (auto bs : dev->getAvailableBufferSizes())
            bufferField.addItem (bs, String (bs) + " Samples", msText (bs * 1000.0 / jmax (1.0, sr)));
        bufferField.setSelectedId (dev->getCurrentBufferSizeSamples());
        bufferField.addSectionHeader ("Samplerate");
        for (auto rate : dev->getAvailableSampleRates())
            bufferField.addItem (1000000 + (int) rate, decimal (rate / 1000.0, 1) + " kHz",
                                 std::abs (rate - sr) < 1.0 ? L ("aktiv", "active") : String());
    }

    void chooseBuffer (int id)
    {
        if (isDemo())
            return;
        auto& dm = engine.getMainDevice();
        auto setup = dm.getAudioDeviceSetup();
        if (id >= 1000000) setup.sampleRate = id - 1000000;
        else               setup.bufferSize = id;
        applySetup (setup, dm);
    }

    //==============================================================================
    // Plugins
    void refreshPlugins()
    {
        if (isDemo())
        {
            folders = { "C:\\Program Files\\Common Files\\VST3", "D:\\Plugins\\VST3" };
            pluginStatus = L ("212 Plugins gefunden", "212 plugins found");
            return;
        }

        folders = loadFolders();

        int n = 0;
        for (auto& t : engine.getKnownPlugins().getTypes())
            n += t.isInstrument ? 0 : 1;

        pluginStatus = String (n) + (n == 1 ? L (" Plugin gefunden", " plugin found") : L (" Plugins gefunden", " plugins found"));
        if (const auto ms = props.getValue ("lastScanTime").getLargeIntValue(); ms > 0)
        {
            const Time t (ms);
            const auto now = Time::getCurrentTime();
            const bool today = t.getYear() == now.getYear() && t.getDayOfYear() == now.getDayOfYear();
            const auto clock = t.formatted ("%H:%M");
            pluginStatus << dot << (today ? L ("heute, ", "today, ") + clock
                                          : (lang::isGerman() ? t.formatted ("%d.%m.%Y") : t.formatted ("%Y-%m-%d")) + ", " + clock);
        }
        if (scanResult.isNotEmpty())
            pluginStatus << dot << scanResult;
    }

    /** Eigene Plugin-Ordner ("pluginFolders", eine Zeile je Ordner). Ohne Eintrag: der zuletzt gewählte bzw. der VST3-Standardordner. */
    StringArray loadFolders() const
    {
        StringArray list;
        if (props.containsKey ("pluginFolders"))
            list.addLines (props.getValue ("pluginFolders"));
        else
            list.add (props.getValue ("lastScanFolder", defaultVst3Folder()));
        list.trim();
        list.removeEmptyStrings();
        list.removeDuplicates (true);
        return list;
    }

    void saveFolders()
    {
        props.setValue ("pluginFolders", folders.joinIntoString ("\n"));
        props.saveIfNeeded();
    }

    void removeFolder (int index)
    {
        if (isDemo() || ! isPositiveAndBelow (index, folders.size()))
            return;
        folders.remove (index);
        saveFolders();
        refreshPlugins();
        relayout();
    }

    void scanFolders()
    {
        if (isDemo())
            return;
        Array<File> list;
        for (auto& f : folders)
            list.add (File (f));
        runScan (findPluginFiles (list));
    }

    void scanFromFaderhaus()
    {
        if (isDemo())
            return;
        const auto files = Faderhaus::pluginFiles();
        if (files.isEmpty())
        {
            scanResult = L ("Faderhaus hat noch keine Plugins gefunden – dort unter Einstellungen „Scannen“ drücken.",
                            "Faderhaus hasn't found any plugins yet – press “Scan” there under Settings.");
            refreshPlugins();
            relayout();
            return;
        }
        runScan (files);
    }

    void chooseFolderAndScan()
    {
        if (isDemo())
            return;
        chooser = std::make_unique<FileChooser> (L ("Ordner mit Plugins wählen (VST3 und VST2)", "Choose a folder with plugins (VST3 and VST2)"),
                                                 File (props.getValue ("lastScanFolder", lang::isLinux ? defaultVst3Folder() : String ("C:\\Program Files"))));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [sp = SafePointer<Content> (this)] (const FileChooser& fc)
                              {
                                  if (sp == nullptr || ! fc.getResult().isDirectory())
                                      return;
                                  const auto path = fc.getResult().getFullPathName();
                                  sp->props.setValue ("lastScanFolder", path);
                                  sp->folders.addIfNotAlreadyThere (path, true);
                                  sp->saveFolders();
                                  sp->refreshPlugins();
                                  sp->relayout();
                                  sp->runScan (findPluginFiles ({ fc.getResult() }));
                              });
    }

    void runScan (const Array<File>& files)
    {
        if (files.isEmpty())
        {
            scanResult = L ("keine Plugins gefunden (.vst3 oder .dll)", "no plugins found (.vst3 or .dll)");
            refreshPlugins();
            relayout();
            return;
        }

        (new PluginScanJob (engine.getFormatManager(), engine.getKnownPlugins(), files, deadMansPedal,
                            [sp = SafePointer<Content> (this), p = &props] (const String& result)
                            {
                                p->setValue ("lastScanTime", String (Time::currentTimeMillis()));
                                if (sp == nullptr)
                                    return;
                                sp->scanResult = result;
                                sp->refreshPlugins();
                                sp->relayout();
                            }))->launchThread();
    }

    void showPluginList()
    {
        if (isDemo())
            return;
        auto* list = new PluginListComponent (engine.getFormatManager(), engine.getKnownPlugins(), deadMansPedal, &props, false);
        list->setSize (560, 480);
        DialogWindow::LaunchOptions o;
        o.content.setOwned (list);
        o.dialogTitle = L ("Gefundene Plugins", "Found plugins");
        o.dialogBackgroundColour = T().contentBg;
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.escapeKeyTriggersCloseButton = true;
        o.componentToCentreAround = this;
        if (auto* w = o.launchAsync())
            ds::themeWindow (*w);
    }

    //==============================================================================
    void refreshLanguage()
    {
        languageSegment.setSelected (lang::getMode() == lang::Mode::english ? 1 : lang::getMode() == lang::Mode::german ? 2 : 0);
    }

    void refreshUpdate()
    {
        using State = UpdateChecker::State;
        currentVersion = isDemo() ? String ("1.4.4") : UpdateChecker::getCurrentVersion();

        if (isDemo())
        {
            versionStatus = L ("1.5.0 verfügbar", "1.5.0 available");
            versionIsNew = true;
            showInstall = true;
            isProgress = false;
            updateMessage = {};
            releaseVersion = "1.5.0";
            releaseNotes = lang::releaseNotesFor (L ("- Einstellungen öffnen im Fenster\n- Versionshinweise folgen der App-Sprache",
                                                     "- Settings open inside the window\n- Release notes follow the app language"),
                                                  lang::isGerman());
            return;
        }

        const auto state = updater.getState();
        const auto release = updater.getRelease();
        const bool busy = state == State::checking || state == State::downloading || state == State::installing;
        versionIsNew = state == State::available || state == State::downloading || state == State::installing;

        versionStatus = versionIsNew ? L ("{0} verfügbar", "{0} available").replace ("{0}", release.version)
                      : state == State::upToDate ? L ("aktuell", "up to date") : String();
        showInstall = state == State::available;
        isProgress = state == State::downloading || state == State::installing;
        if (isProgress)
        {
            fh::setProgress (progressButton, state == State::installing ? 1.0f : updater.getProgress());
            progressButton.setButtonText (state == State::installing ? L ("Installiere …", "Installing …")
                                                                     : L ("Lade {0} … ", "Downloading {0} … ").replace ("{0}", release.version)
                                                                           + String (roundToInt (updater.getProgress() * 100.0f)) + " %");
        }
        checkButton.setEnabled (! busy);

        releaseVersion = release.version;
        releaseNotes = versionIsNew ? lang::releaseNotesFor (release.notes, lang::isGerman()) : String();

        updateIsError = state == State::error;
        updateMessage = state == State::error || state == State::checking ? updater.getMessage() : String();
    }

    //==============================================================================
    SettingsComponent& owner;
    AudioEngine& engine;
    PropertiesFile& props;
    UpdateChecker& updater;
    File deadMansPedal;
    String demoScenario;
    Section section = Section::audio;

    SelectField driverField, inputField, micField, monitorField, bufferField;
    Segment themeSegment, languageSegment;
    ToggleButton exclusiveToggle;
    StringArray playbackNames;
    TextButton windowsSoundButton;
    TextButton addFolderButton, faderhausButton, openFaderhausButton, scanButton, listButton;
    OwnedArray<IconButton> folderRemoveButtons;
    ToggleButton onTop, autostart, closeToTray;
    TextButton installButton, checkButton, progressButton, notesLink, githubLink;
    std::unique_ptr<FileChooser> chooser;

    String driverProblem, micProblem, monitorProblem, micInfo, latencyText, pluginStatus, scanResult;
    StringArray folders;
    String currentVersion, versionStatus, updateMessage, releaseVersion, releaseNotes;
    bool updateIsError = false, versionIsNew = false, showInstall = false, isProgress = false;
    Rectangle<int> versionArea;

    std::vector<Label> labels;
    std::vector<Text> texts;
    std::vector<int> seps;
    std::vector<Rectangle<int>> folderRows;
};

//==============================================================================
/** Navigation links (wie die Leiste der Faderhaus-App): Einträge 32 hoch, Icon 17, gewählt navSelected. */
class SettingsComponent::Nav : public Component
{
public:
    std::function<void (Section)> onSelect;
    Section selected = Section::audio;

    Nav()
    {
        setWantsKeyboardFocus (true);
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    static constexpr Section order[] = { Section::audio, Section::plugins, Section::window, Section::appearance, Section::update };

    Rectangle<float> itemArea (int i) const { return { 0.0f, (float) (i * (AM::navItemH + 2)), (float) getWidth(), (float) AM::navItemH }; }

    int indexOf (Section s) const
    {
        if (s == Section::language) s = Section::appearance;
        for (int i = 0; i < 5; ++i)
            if (order[i] == s)
                return i;
        return 0;
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        for (int i = 0; i < 5; ++i)
        {
            const auto r = itemArea (i);
            const bool sel = indexOf (selected) == i;
            if (sel)
            {
                g.setColour (t.navSelected);
                g.fillRoundedRectangle (r, AM::navRadius);
            }
            else if (i == hover)
            {
                g.setColour (t.fillSoft);
                g.fillRoundedRectangle (r, AM::navRadius);
            }

            const auto ia = Rectangle<float> (17.0f, 17.0f).withCentre ({ r.getX() + 17.0f, r.getCentreY() });
            const auto ink = sel ? t.textTitle : t.textBody;
            switch (order[i])
            {
                case Section::audio:      fh::paint::icon (g, ds::Icon::settings, ia, ink); break;
                case Section::plugins:    fh::paint::svgIcon (g, fh::icons::grid, ia, ink); break;
                case Section::window:     fh::paint::svgIcon (g, fh::icons::window, ia, ink); break;
                case Section::appearance:
                case Section::language:   fh::paint::svgIcon (g, fh::icons::contrast, ia, ink);
                                          g.setColour (ink);
                                          { Path half; half.addPieSegment (ia.reduced (17.0f * 3.5f / 20.0f), MathConstants<float>::pi, MathConstants<float>::twoPi, 0.0f); g.fillPath (half); }
                                          break;
                case Section::update:     fh::paint::svgIcon (g, fh::icons::updateCircle, ia, ink); break;
            }

            g.setColour (sel ? t.textTitle : t.textBody);
            g.setFont (Font (fh::sans (M::navText, sel ? ds::Weight::semiBold : ds::Weight::medium)));
            g.drawText (Content::sectionTitle (order[i]), r.withTrimmedLeft (34.0f), Justification::centredLeft, true);
        }

        if (hasKeyboardFocus (false))
            fh::paint::focusRing (g, itemArea (indexOf (selected)), AM::navRadius);
    }

    int itemAt (Point<float> p) const
    {
        for (int i = 0; i < 5; ++i)
            if (itemArea (i).contains (p))
                return i;
        return -1;
    }

    void mouseMove (const MouseEvent& e) override { const int h = itemAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const MouseEvent&) override   { hover = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override { if (const int i = itemAt (e.position); i >= 0 && onSelect) onSelect (order[i]); }

    bool keyPressed (const KeyPress& k) override
    {
        const int i = indexOf (selected);
        if (k == KeyPress::downKey && i < 4) { if (onSelect) onSelect (order[i + 1]); return true; }
        if (k == KeyPress::upKey && i > 0)   { if (onSelect) onSelect (order[i - 1]); return true; }
        return false;
    }

    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

private:
    int hover = -1;
};

//==============================================================================
SettingsComponent::SettingsComponent (AudioEngine& engine, PropertiesFile& props, UpdateChecker& updater,
                                      const File& deadMansPedalFile, const String& demoScenario)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);

    content = std::make_unique<Content> (*this, engine, props, updater, deadMansPedalFile, demoScenario);
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    addAndMakeVisible (viewport);

    nav = std::make_unique<Nav>();
    nav->onSelect = [this] (Section s) { showSection (s); };
    addAndMakeVisible (*nav);

    backButton.setSvgIcon (fh::icons::arrowLeft);
    backButton.setIconSize (18.0f);
    backButton.setTooltip (L ("Zurück zur Kette (Esc)", "Back to the chain (Esc)"));
    backButton.onClick = [this] { if (onBack) onBack(); };
    addAndMakeVisible (backButton);
}

SettingsComponent::~SettingsComponent()
{
    viewport.setViewedComponent (nullptr, false);
}

void SettingsComponent::showSection (Section s)
{
    current = s == Section::language ? Section::appearance : s;
    nav->selected = current;
    nav->repaint();
    content->setSection (current);
    viewport.setViewPosition (0, 0);
    resized();
    if (content->demoScrollsToEnd())
        viewport.setViewPosition (0, content->getHeight());
}

SettingsComponent::Section SettingsComponent::getCurrentSection() const
{
    return current;
}

void SettingsComponent::startPluginScan()
{
    showSection (Section::plugins);
    content->startPluginScan();
}

bool SettingsComponent::isTitleBarControlAt (Point<int> p) const
{
    return backButton.getBounds().contains (p);
}

bool SettingsComponent::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey)
    {
        if (onBack) onBack();
        return true;
    }
    return false;
}

void SettingsComponent::paint (Graphics& g)
{
    const auto& t = T();
    g.fillAll (t.contentBg);
    fh::paint::appIcon (g, Rectangle<float> (47.0f, 14.0f, 23.0f, 23.0f), fh::paint::App::vocalChain);
    g.setColour (t.textTitle);
    g.setFont (Font (fh::sans (15.0f, ds::Weight::bold)));
    g.drawText (L ("Einstellungen", "Settings"), Rectangle<int> (76, 10, 300, 32), Justification::centredLeft, true);
}

void SettingsComponent::resized()
{
    backButton.setBounds (8, 10, M::iconBtn, M::iconBtn);
    nav->setBounds (10, 56, 132, 5 * (AM::navItemH + 2));

    const auto area = Rectangle<int> (164, 52, getWidth() - 164, getHeight() - 52);
    viewport.setBounds (area);
    content->minimumHeight = area.getHeight();
    const int w = area.getWidth() - 22;   // Platz für den Scrollbalken
    content->setSize (w, content->getHeight());
    content->layoutAll (w);
}
