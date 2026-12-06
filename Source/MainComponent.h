#pragma once

#include "AudioEngine.h"
#include "PresetManager.h"
#include "SettingsComponent.h"
#include "UiCommon.h"
#include "UpdateChecker.h"

class MainComponent;

//==============================================================================
/** Was eine Ketten-Zeile zeigt (aus der Engine oder aus dem Demo-Modus). */
struct RowInfo
{
    enum class State { ok, bypassed, missing, failed };

    juce::String name, sub, tooltip;
    State state = State::ok;
};

/** Icon-Knopf in der Zeile: rund 28, ohne Fläche ("clear"), hover fillSoft. */
class RowIconButton : public fh::IconButton
{
public:
    explicit RowIconButton (ds::Icon i) : fh::IconButton ({}, i, false) { setIconSize (16.0f); setWantsKeyboardFocus (false); }
};

//==============================================================================
/** Ketten-Zeile (46 hoch): Griff · Statuspunkt auf der Signallinie · Nummer + Name / Format · Hersteller · Pegel · Bypass · Öffnen · Entfernen. */
class ChainRow : public juce::Component,
                 public juce::SettableTooltipClient,
                 private juce::Timer
{
public:
    ChainRow();

    void setInfo (int index, int total, const RowInfo&, bool canInstallInFaderhaus);
    void setLevel (float fraction, float peakFraction);
    void setForcedHover (bool b)  { forcedHover = b; updateHover(); }
    void setLifted (bool b);
    bool isLifted() const noexcept { return lifted; }
    int getIndex() const noexcept { return index; }

    /** Höhe für eine Breite (fehlende Plugins: Zeile wächst mit dem Text). */
    int heightForWidth (int width) const;

    std::function<void()> onOpen, onUp, onDown, onRemove, onInstall, onScan, onReload;
    std::function<void (bool active)> onActiveChanged;
    std::function<void (const juce::MouseEvent&)> onGripDown, onGripDrag, onGripUp;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override  { updateHover(); }
    void mouseExit (const juce::MouseEvent&) override   { updateHover(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

private:
    bool isProblem() const noexcept { return info.state == RowInfo::State::missing || info.state == RowInfo::State::failed; }
    juce::Rectangle<int> gripArea() const;
    juce::String problemText() const;
    void updateHover();

    int index = 0, total = 0;
    RowInfo info;
    float level = 0.0f, peak = 0.0f;
    void timerCallback() override;   // langes Drücken auf die Zeile hebt sie an
    void beginDrag();

    bool hover = false, forcedHover = false, lifted = false, draggingGrip = false, canInstall = false;
    bool bodyPress = false;
    std::unique_ptr<juce::MouseEvent> pressEvent;

    RowIconButton powerButton { ds::Icon::power }, openButton { ds::Icon::external },
                  upButton { ds::Icon::chevronUp }, downButton { ds::Icon::chevronDown }, removeButton { ds::Icon::close };
    juce::TextButton installButton, scanButton, reloadButton, removeTextButton;
};

//==============================================================================
/** "Plugin hinzufügen": letzte Zeile, 40 hoch, Knoten = "+" in primary auf der Signallinie; hover fillSoft. */
class AddRowButton : public juce::Button
{
public:
    AddRowButton() : juce::Button ({}) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setWantsKeyboardFocus (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool forcedHover = false;
};

//==============================================================================
/** Inhalt der Kette (im Viewport): Mikrofon-Zeile, Abhören-Hinweis, Plugin-Zeilen, "Plugin hinzufügen", leere Kette, Ziehen. */
class ChainView : public juce::Component
{
public:
    explicit ChainView (MainComponent&);

    void layout (int width, int minHeight);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override {}

    // Ziehen am Griff
    void startDrag (ChainRow&, const juce::MouseEvent&);
    void continueDrag (ChainRow&, const juce::MouseEvent&);
    void endDrag (ChainRow&, const juce::MouseEvent&);
    /** Nur für Seitenbilder: Zeile 'from' angehoben, Einfügelinie vor 'insertAt'. */
    void showDemoDrag (int from, int insertAt);

    juce::Rectangle<int> getAddRowBounds() const { return addRow.getBounds(); }
    juce::String monitorHintText() const;

    juce::OwnedArray<ChainRow> rows;
    AddRowButton addRow;
    juce::TextButton emptyPrimary, emptySecondary;
    juce::String inputName, inputSub;
    float inputLevel = 0.0f;
    bool empty = true;

    /** Abhören-Hinweis oben in der Kette ("Abhören ist an. Du hörst dich selbst über …" + "Aus"). */
    juce::String monitorOutput;
    bool monitorHint = false;
    juce::TextButton monitorOffButton;

private:
    int insertionIndexFor (float y) const;

    MainComponent& owner;
    int dragFrom = -1, dropIndex = -1;
    juce::Point<float> grabOffset;
    juce::Rectangle<int> liftedOriginal;
    int ioTop = 0, ioBottom = 0, emptyTop = 0, addTop = 0;
    juce::Rectangle<int> hintArea;
};

//==============================================================================
/** "Plugin hinzufügen": glattes Popover mit Suche, Gruppen und Tastatur-Bedienung. */
class AddPluginPopover : public juce::Component,
                         private juce::KeyListener
{
public:
    struct Entry
    {
        juce::PluginDescription desc;
        juce::String name, format;
        const char* glyph = nullptr;   // Zeichen des Faderhaus-Produkts (viewBox 24), sonst Anfangsbuchstabe
        juce::Colour colour;
        int group = 0;   // 0 = aus Faderhaus, 1 = weitere VST3, 2 = VST2
    };

    AddPluginPopover();
    ~AddPluginPopover() override;

    /** Rand um die Fläche, damit der Schatten nicht abgeschnitten wird. */
    static constexpr int shadowPad = 16;

    void setEntries (juce::Array<Entry>, int totalFound);
    void setSearchText (const juce::String&);
    void grabSearchFocus();
    /** Nur für Seitenbilder: Suchtext zeigen, Liste aber nicht filtern. */
    bool filterEnabled = true;

    std::function<void (const juce::PluginDescription&)> onChoose;
    std::function<void()> onScan, onClose;

    /** Höhe für den Inhalt (höchstens maxHeight). */
    int preferredHeight (int maxHeight) const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class List;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    void refilter();
    void choose (int visibleIndex);

    juce::Array<Entry> all;
    juce::Array<Entry> visible;
    juce::StringArray groupLabels;
    int total = 0, highlighted = 0;

    juce::TextEditor search;
    std::unique_ptr<List> list;
    juce::Viewport viewport;
    juce::TextButton scanButton;
    juce::Rectangle<int> searchArea, footerArea;
};

//==============================================================================
/** Fenster, in dem die Oberfläche eines Plugins angezeigt wird. */
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (juce::AudioPluginInstance&, std::function<void()> onCloseRequested);
    ~PluginWindow() override;
    void closeButtonPressed() override;

private:
    std::function<void()> onClose;
};

//==============================================================================
class MainComponent : public juce::Component,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    MainComponent (AudioEngine&, juce::PropertiesFile&, const juce::File& dataDirectory);
    ~MainComponent() override;

    /** Speichert Kette, Regler und Geräte (wird auch beim Beenden aufgerufen). */
    void saveSession();
    /** Lädt die zuletzt benutzte Kette. */
    void restoreSession();

    /** Schließt alle offenen Plugin-Fenster (z.B. wenn das Hauptfenster in den Hintergrund geht). */
    void closePluginWindows() { pluginWindows.clear(); }

    /** Öffnet die Plugin-Ordner-Auswahl (z.B. beim allerersten Start). */
    void startPluginScan() { openSettings (SettingsComponent::Section::plugins, true); }

    /** Sprache gewechselt (Einstellungen): alle Texte neu, offene Einstellungen neu aufbauen. */
    void languageChanged();

    /** Seitenbilder ohne echte Plugins/Geräte: chain | monitor | missing | failed | empty | add | settings. */
    void setDemo (const juce::String& scenario);
    bool isDemo() const noexcept { return demoScenario.isNotEmpty(); }
    /** Nur für Bilder (--settings … --snapshot): Einstellungen im Fenster öffnen. */
    void openSettingsForSnapshot (SettingsComponent::Section);

    /** Fenster ohne Windows-Titelleiste: wo man zieht und wo die Fensterknöpfe liegen. */
    enum class WindowPart { none, caption, minimise, close };
    WindowPart windowPartAt (juce::Point<int>) const;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    // für ChainView / Zeilen
    void moveSlot (int from, int to);
    void showAddPlugin();
    void openPluginWindow (int slotIndex);
    void openSettings (SettingsComponent::Section, bool startScan = false);
    void closeSettings();
    bool faderhausAvailable() const;
    bool hasKnownPlugins() const;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void applyTexts();
    void rebuildChain();
    juce::Array<RowInfo> collectRows() const;
    void applyAlwaysOnTop (bool);
    void updateStatus();
    void updateMonitor();
    void updateInputInfo();
    void pollWindowButtons();
    void layoutChain();
    void closeAddPlugin();
    juce::String monitorOutputName() const;

    void refreshPresetField();
    void loadPreset (const juce::String& name);
    void importPreset();
    void showSaveMenu();
    void savePresetAs();
    void savePreset (const juce::String& name);
    void overwritePreset (const juce::String& name);
    void deleteCurrentPreset();
    void newEmptyChain();
    void showProblems (const juce::String& title, const juce::StringArray& problems);

    AudioEngine& engine;
    juce::PropertiesFile& props;
    PresetManager presets;
    juce::File lastChainFile, deadMansPedalFile;
    juce::String currentPreset;

    UpdateChecker updater { props };
    bool updateStartedByUser = false;

    juce::TooltipWindow tooltips { this, 600 };

    // Kopf
    vc::SelectField presetField;
    IconButton saveButton { {}, ds::Icon::save }, settingsButton { {}, ds::Icon::settings };

    // Kette
    juce::Viewport chainViewport;
    ChainView chainView { *this };
    juce::Rectangle<int> panelArea;

    // Ausgang
    vc::Fader fader;
    vc::StereoMeter meter;
    vc::MeterScale meterScale { meter };
    vc::MonitorButton monitorButton;
    juce::Rectangle<int> outLabelArea, outValueArea;

    // Statuszeile
    AudioEngine::Status status;
    juce::String statusWarning;
    juce::TextButton statusButton, updateButton, warningLink;
    juce::Rectangle<int> statusArea;

    // Fensterknöpfe (eigene Titelleiste)
    int hoveredWindowButton = -1;
    bool windowButtonDown = false;

    // Plugin hinzufügen
    std::unique_ptr<AddPluginPopover> addPopover;
    std::unique_ptr<juce::Component> popoverCatcher;

    std::map<juce::AudioProcessor*, std::unique_ptr<PluginWindow>> pluginWindows;
    std::unique_ptr<SettingsComponent> settingsView;
    std::unique_ptr<juce::AlertWindow> nameDialog;
    std::unique_ptr<juce::FileChooser> chooser;

    vc::LevelFollower inputFollower;
    std::vector<vc::LevelFollower> rowFollowers;
    double lastTimerSeconds = 0.0;
    int timerTicks = 0;
    int focusRowAfterRebuild = -1;

    juce::String demoScenario;

    friend class ChainView;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
