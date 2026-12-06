#pragma once

#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>

/**
    Sucht im öffentlichen GitHub-Repo (Organisation Faderhaus-vst) nach einem neueren Release, lädt die neue .exe
    herunter, tauscht sie gegen die laufende aus und startet die App neu. Ohne Token: GitHub erlaubt
    60 Abfragen pro Stunde, die App fragt beim Start und danach alle 6 Stunden.
*/
class UpdateChecker : private juce::Thread,
                      private juce::AsyncUpdater
{
public:
    enum class State { idle, checking, upToDate, available, downloading, installing, error };

    struct Release
    {
        juce::String version, notes, htmlUrl, assetApiUrl, assetName;
        juce::int64 assetSize = 0;
    };

    explicit UpdateChecker (juce::PropertiesFile&);
    ~UpdateChecker() override;

    static juce::String getCurrentVersion();
    static juce::String getRepoName();
    /** -1: a < b, 0: gleich, 1: a > b (z.B. "1.2.0" vs "1.10.0"). */
    static int compareVersions (const juce::String& a, const juce::String& b);
    /** Löscht die alte .exe, die beim letzten Update übrig geblieben ist. */
    static void cleanUpAfterUpdate();

    /** Startet die Suche im Hintergrund. */
    void checkForUpdates();
    /** Lädt das gefundene Update und installiert es (App startet danach neu). */
    void downloadAndInstall();

    State getState() const;
    juce::String getMessage() const;
    Release getRelease() const;
    float getProgress() const noexcept { return progress.load(); }

    /** Wird auf dem Message-Thread aufgerufen, wenn sich etwas ändert. */
    std::function<void()> onStateChanged;
    /** Wird aufgerufen, kurz bevor die App für das Update beendet wird (z.B. um zu speichern). */
    std::function<void()> onAboutToRestart;

private:
    void run() override;
    void handleAsyncUpdate() override;

    void doCheck();
    void doDownload();
    void finishInstall();
    void setState (State, const juce::String& message = {});

    juce::PropertiesFile& props;
    mutable juce::CriticalSection lock;
    State state = State::idle;
    juce::String message;
    Release release;
    juce::File downloadedFile;
    std::atomic<float> progress { 0.0f };
    std::atomic<int> job { 0 };
    bool installStarted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
};
