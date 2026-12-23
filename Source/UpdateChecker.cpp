#include "UpdateChecker.h"
#include "Platform.h"
#include "Lang.h"

#include <juce_gui_basics/juce_gui_basics.h>

using namespace juce;

namespace
{
    enum Job { noJob = 0, checkJob = 1, downloadJob = 2 };

    String userAgentHeader()
    {
        return "User-Agent: VocalChain-Updater/" + UpdateChecker::getCurrentVersion();
    }

    String findHeader (const StringPairArray& headers, const String& key)
    {
        for (int i = 0; i < headers.size(); ++i)
            if (headers.getAllKeys()[i].equalsIgnoreCase (key))
                return headers.getAllValues()[i].trim();

        return {};
    }

    File getCurrentExe()  { return File::getSpecialLocation (File::currentExecutableFile); }

    File getOldExe()
    {
        const auto exe = getCurrentExe();
        return exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".old" : ".old.exe"));
    }
}

//==============================================================================
UpdateChecker::UpdateChecker (PropertiesFile& p) : Thread ("Update"), props (p) {}

UpdateChecker::~UpdateChecker()
{
    cancelPendingUpdate();
    stopThread (15000);
}

String UpdateChecker::getCurrentVersion()  { return JUCE_APPLICATION_VERSION_STRING; }
String UpdateChecker::getRepoName()        { return String (VC_GITHUB_OWNER) + "/" + VC_GITHUB_REPO; }

int UpdateChecker::compareVersions (const String& a, const String& b)
{
    const auto parts = [] (const String& v)
    {
        return StringArray::fromTokens (v.trim().trimCharactersAtStart ("vV").upToFirstOccurrenceOf ("-", false, false), ".", {});
    };

    const auto pa = parts (a), pb = parts (b);

    for (int i = 0; i < jmax (pa.size(), pb.size()); ++i)
    {
        const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
        if (x != y)
            return x < y ? -1 : 1;
    }

    return 0;
}

void UpdateChecker::cleanUpAfterUpdate()
{
    const auto old = getOldExe();

    for (int attempt = 0; attempt < 10 && old.exists(); ++attempt)
    {
        if (old.deleteFile())
            break;

        Thread::sleep (200);
    }
}

//==============================================================================
void UpdateChecker::checkForUpdates()
{
    if (isThreadRunning())
        return;

    job = checkJob;
    setState (State::checking, L ("Suche nach Updates...", "Checking for updates..."));
    startThread();
}

void UpdateChecker::downloadAndInstall()
{
    if (isThreadRunning() || getState() != State::available)
        return;

    job = downloadJob;
    progress = 0.0f;
    setState (State::downloading, L ("Lade Update...", "Downloading update..."));
    startThread();
}

UpdateChecker::State UpdateChecker::getState() const    { const ScopedLock sl (lock); return state; }
String UpdateChecker::getMessage() const                { const ScopedLock sl (lock); return message; }
UpdateChecker::Release UpdateChecker::getRelease() const { const ScopedLock sl (lock); return release; }

void UpdateChecker::setState (State s, const String& m)
{
    {
        const ScopedLock sl (lock);
        state = s;
        message = m;
    }

    Logger::writeToLog ("Update: " + m);
    triggerAsyncUpdate();
}

//==============================================================================
void UpdateChecker::run()
{
    const auto j = job.exchange (noJob);

    if (j == checkJob)         doCheck();
    else if (j == downloadJob) doDownload();
}

void UpdateChecker::doCheck()
{
    WebInputStream stream (URL ("https://api.github.com/repos/" + getRepoName() + "/releases/latest"), false);
    stream.withExtraHeaders ("Accept: application/vnd.github+json\r\n"
                             "X-GitHub-Api-Version: 2022-11-28\r\n"
                             + userAgentHeader());
    stream.withConnectionTimeout (15000);

    if (! stream.connect (nullptr) || stream.isError())
    {
        setState (State::error, L ("Keine Verbindung zu GitHub.", "No connection to GitHub."));
        return;
    }

    const auto status = stream.getStatusCode();
    const auto body = stream.readEntireStreamAsString();

    if (status == 403 || status == 429)
    {
        setState (State::error, L ("GitHub-Limit erreicht – später noch einmal versuchen.", "GitHub limit reached – please try again later."));
        return;
    }

    if (status == 404)
    {
        setState (State::error, L ("Kein Release in {0} gefunden.", "No release found in {0}.").replace ("{0}", getRepoName()));
        return;
    }

    if (status != 200)
    {
        setState (State::error, L ("GitHub meldet Fehler {0}.", "GitHub reports error {0}.").replace ("{0}", String (status)));
        return;
    }

    var json;
    if (JSON::parse (body, json).failed())
    {
        setState (State::error, L ("Antwort von GitHub nicht lesbar.", "Could not read the response from GitHub."));
        return;
    }

    Release r;
    r.version = json["tag_name"].toString().trim().trimCharactersAtStart ("vV");
    r.notes = json["body"].toString();
    r.htmlUrl = json["html_url"].toString();

    if (auto* assets = json["assets"].getArray())
    {
        for (auto& asset : *assets)
        {
            const auto name = asset["name"].toString();

            if (name.endsWithIgnoreCase (lang::isLinux ? "-Linux.zip" : ".exe"))
            {
                r.assetName = name;
                r.assetApiUrl = asset["url"].toString();
                r.assetSize = (int64) asset["size"];
                break;
            }
        }
    }

    {
        const ScopedLock sl (lock);
        release = r;
    }

    if (r.version.isEmpty())
        setState (State::error, L ("Das neueste Release hat keine Versionsnummer.", "The latest release has no version number."));
    else if (compareVersions (r.version, getCurrentVersion()) <= 0)
        setState (State::upToDate, L ("Du hast die neueste Version ({0}).", "You have the latest version ({0}).").replace ("{0}", getCurrentVersion()));
    else if (r.assetApiUrl.isEmpty())
        setState (State::error, L ("Release {0} enthält keine .exe-Datei.", "Release {0} contains no .exe file.").replace ("{0}", r.version));
    else
        setState (State::available, L ("Version {0} ist verfügbar.", "Version {0} is available.").replace ("{0}", r.version));
}

void UpdateChecker::doDownload()
{
    const auto r = getRelease();
    const auto exe = getCurrentExe();

    if (! exe.getParentDirectory().hasWriteAccess())
    {
        setState (State::error, L ("Kein Schreibrecht im Programmordner: ", "No write access to the program folder: ") + exe.getParentDirectory().getFullPathName());
        return;
    }

    const auto target = exe.getSiblingFile (exe.getFileNameWithoutExtension() + (lang::isLinux ? ".new" : ".new.exe"));
    target.deleteFile();

    // 1. Anfrage an die GitHub-API -> antwortet mit einer Weiterleitung auf den eigentlichen Download.
    //    Die Weiterleitung wird bewusst selbst behandelt (Fortschritt und Fehler je Schritt).
    WebInputStream api (URL (r.assetApiUrl), false);
    api.withExtraHeaders ("Accept: application/octet-stream\r\n"
                          "X-GitHub-Api-Version: 2022-11-28\r\n"
                          + userAgentHeader());
    api.withConnectionTimeout (15000);
    api.withNumRedirectsToFollow (0);

    if (! api.connect (nullptr) || api.isError())
    {
        setState (State::error, L ("Download fehlgeschlagen: keine Verbindung.", "Download failed: no connection."));
        return;
    }

    const auto status = api.getStatusCode();
    std::unique_ptr<WebInputStream> redirected;
    WebInputStream* source = &api;

    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
    {
        const auto location = findHeader (api.getResponseHeaders(), "Location");

        if (location.isEmpty())
        {
            setState (State::error, L ("Download fehlgeschlagen: keine Weiterleitung erhalten.", "Download failed: no redirect received."));
            return;
        }

        redirected = std::make_unique<WebInputStream> (URL::createWithoutParsing (location), false);
        redirected->withExtraHeaders (userAgentHeader());
        redirected->withConnectionTimeout (15000);

        if (! redirected->connect (nullptr) || redirected->getStatusCode() != 200)
        {
            setState (State::error, L ("Download fehlgeschlagen (Fehler {0}).", "Download failed (error {0}).").replace ("{0}", String (redirected->getStatusCode())));
            return;
        }

        source = redirected.get();
    }
    else if (status != 200)
    {
        setState (State::error, L ("Download fehlgeschlagen (Fehler {0}).", "Download failed (error {0}).").replace ("{0}", String (status)));
        return;
    }

    // 2. Datei schreiben
    {
        FileOutputStream out (target);

        if (! out.openedOk())
        {
            setState (State::error, L ("Kann nicht schreiben: ", "Cannot write: ") + target.getFullPathName());
            return;
        }

        const auto total = r.assetSize > 0 ? r.assetSize : source->getTotalLength();
        HeapBlock<char> buffer (65536);
        int64 done = 0;

        for (;;)
        {
            if (threadShouldExit())
            {
                out.flush();
                return;
            }

            const auto n = source->read (buffer.getData(), 65536);

            if (n <= 0)
                break;

            out.write (buffer.getData(), (size_t) n);
            done += n;

            if (total > 0)
            {
                progress = (float) ((double) done / (double) total);
                triggerAsyncUpdate();
            }
        }

        out.flush();
    }

    // 3. Prüfen, ob die Datei vollständig und eine echte .exe ist
    char header[2] = {};
    {
        FileInputStream in (target);
        in.read (header, 2);
    }

   #if JUCE_LINUX
    // Die Release-Datei ist ein Zip: das Programm herausholen und an die Stelle des Zips legen
    const auto unpackProgram = [&]
    {
        const auto folder = target.getSiblingFile (target.getFileName() + ".unpacked");
        folder.deleteRecursively();
        bool ok = false;
        {
            ZipFile zip (target);
            ok = zip.getNumEntries() > 0 && zip.uncompressTo (folder, true).wasOk();
        }
        const auto found = folder.findChildFiles (File::findFiles, true, exe.getFileName());
        ok = ok && ! found.isEmpty() && target.deleteFile() && found[0].moveFileTo (target) && target.setExecutePermission (true);
        folder.deleteRecursively();
        return ok;
    };

    if ((r.assetSize > 0 && target.getSize() != r.assetSize) || header[0] != 'P' || header[1] != 'K' || ! unpackProgram())
   #else
    if ((r.assetSize > 0 && target.getSize() != r.assetSize) || header[0] != 'M' || header[1] != 'Z')
   #endif
    {
        target.deleteFile();
        setState (State::error, L ("Download unvollständig oder beschädigt.", "Download incomplete or damaged."));
        return;
    }

    {
        const ScopedLock sl (lock);
        downloadedFile = target;
    }

    setState (State::installing, L ("Update wird installiert...", "Installing update..."));
}

//==============================================================================
void UpdateChecker::handleAsyncUpdate()
{
    if (onStateChanged)
        onStateChanged();

    if (getState() == State::installing && ! installStarted)
    {
        installStarted = true;
        finishInstall();
    }
}

void UpdateChecker::finishInstall()
{
    const auto exe = getCurrentExe();
    const auto old = getOldExe();
    File newFile;

    {
        const ScopedLock sl (lock);
        newFile = downloadedFile;
    }

    old.deleteFile();

    // Eine laufende .exe darf unter Windows umbenannt (aber nicht überschrieben) werden.
    if (! exe.moveFileTo (old))
    {
        installStarted = false;
        setState (State::error, L ("Die alte Version konnte nicht ersetzt werden.", "The old version could not be replaced."));
        return;
    }

    if (! newFile.moveFileTo (exe))
    {
        old.moveFileTo (exe);
        installStarted = false;
        setState (State::error, L ("Die neue Version konnte nicht installiert werden.", "The new version could not be installed."));
        return;
    }

    if (onAboutToRestart)
        onAboutToRestart();

   #if JUCE_LINUX
    // Faderhaus liest die Version aus der kleinen Datei neben dem Programm
    if (const auto note = exe.getSiblingFile ("." + exe.getFileName() + ".version"); note.existsAsFile())
        note.replaceWithText (getRelease().version + "\n");

    // Neue Version starten, sobald diese hier beendet ist (eigene Sitzung, überlebt das Ende der App)
    const auto quoted = "'" + exe.getFullPathName().replace ("'", "'\\''") + "'";
    const auto script = "i=0; while kill -0 " + String (Platform::getProcessId()) + " 2>/dev/null && [ $i -lt 150 ]; do sleep 0.2; i=$((i+1)); done; exec " + quoted;
    ChildProcess helper;
    const bool started = helper.start (StringArray { "/bin/sh", "-c", "setsid /bin/sh -c \"$0\" >/dev/null 2>&1 &", script }, 0)
                      && helper.waitForProcessToFinish (5000);
    if (! started)
        setState (State::error, L ("Update installiert. Bitte die App einmal selbst neu starten.", "Update installed. Please restart the app yourself once."));
    else
    {
        Logger::writeToLog ("Update installiert, Neustart");
        JUCEApplicationBase::quit();
    }
   #else
    // Neue Version starten, sobald diese hier beendet ist (Audiogeräte müssen frei sein).
    const auto escaped = exe.getFullPathName().replace ("'", "''");
    const auto args = "-NoProfile -WindowStyle Hidden -Command \"Wait-Process -Id " + String (Platform::getProcessId())
                      + " -Timeout 30 -ErrorAction SilentlyContinue; Start-Process -FilePath '" + escaped + "'\"";

    const auto powershell = File::getSpecialLocation (File::windowsSystemDirectory)
                                .getChildFile ("WindowsPowerShell\\v1.0\\powershell.exe");

    if (! powershell.startAsProcess (args))
    {
        setState (State::error, L ("Update installiert. Bitte die App einmal selbst neu starten.", "Update installed. Please restart the app yourself once."));
        return;
    }

    Logger::writeToLog ("Update installiert, Neustart");
    JUCEApplicationBase::quit();
   #endif
}
