#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "BinaryData.h"
#include "UiCommon.h"
#include "Lang.h"

//==============================================================================
/** Autostart über HKCU\...\Run (nur für dieses Benutzerkonto, kein Admin nötig).
    Gestartet wird mit "--background": ohne Fenster, nur das Symbol im Infobereich. */
#if JUCE_WINDOWS
namespace Autostart
{
    inline juce::String runValuePath()
    {
        return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\Vocal Chain";
    }

    inline juce::String commandLine()
    {
        return "\"" + juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName() + "\" --background";
    }

    inline bool isEnabled()
    {
        return juce::WindowsRegistry::valueExists (runValuePath());
    }

    inline bool setEnabled (bool shouldStart)
    {
        return shouldStart ? juce::WindowsRegistry::setValue (runValuePath(), commandLine())
                           : juce::WindowsRegistry::deleteValue (runValuePath());
    }

    /** Zeigt der Eintrag auf eine andere .exe (z.B. nach einem Umzug), auf diese hier korrigieren -
        aber nur, wenn diese hier die installierte Version unter %LOCALAPPDATA%\Programs ist. */
    inline void refreshPathIfEnabled()
    {
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        const auto programs = juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs");

        if (isEnabled() && exe.isAChildOf (programs)
            && juce::WindowsRegistry::getValue (runValuePath()) != commandLine())
            setEnabled (true);
    }
}
#else
/** Linux: Eintrag in ~/.config/autostart (freedesktop.org), den alle Desktops beim Anmelden starten. */
namespace Autostart
{
    inline juce::File entry()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("autostart/Vocal Chain.desktop");
    }

    inline juce::String contents()
    {
        auto path = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        path = path.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("`", "\\`").replace ("$", "\\$").replace ("%", "%%").replace ("\\", "\\\\");
        return "[Desktop Entry]\nType=Application\nName=Vocal Chain\nExec=\"" + path + "\" --background\nTerminal=false\nX-GNOME-Autostart-enabled=true\n";
    }

    inline bool isEnabled()   { return entry().existsAsFile(); }

    inline bool setEnabled (bool shouldStart)
    {
        if (! shouldStart)
            return entry().deleteFile();
        return entry().getParentDirectory().createDirectory().wasOk() && entry().replaceWithText (contents(), false, false, "\n");
    }

    /** Eintrag zeigt auf eine andere Datei (Umzug): korrigieren, aber nur für die installierte Fassung unter ~/.local/opt. */
    inline void refreshPathIfEnabled()
    {
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        const auto programs = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/opt");
        if (isEnabled() && exe.isAChildOf (programs) && entry().loadFileAsString() != contents())
            setEnabled (true);
    }
}
#endif

//==============================================================================
/** Symbol im Infobereich (neben der Uhr): Klick = Fenster öffnen, Rechtsklick = Menü. */
class TrayIcon : public juce::SystemTrayIconComponent
{
public:
    TrayIcon()
    {
        juce::Image image (juce::Image::ARGB, 32, 32, true);

        if (auto drawable = juce::Drawable::createFromImageData (BinaryData::icon_small_svg, BinaryData::icon_small_svgSize))
        {
            juce::Graphics g (image);
            drawable->drawWithin (g, image.getBounds().toFloat(), juce::RectanglePlacement::centred, 1.0f);
        }

        setIconImage (image, image);
        setIconTooltip ("Vocal Chain");
    }

    std::function<void()> onOpen, onQuit, onToggleMonitoring;
    std::function<bool()> isMonitoring, canMonitor;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showMenu();
        else if (onOpen)
            onOpen();
    }

private:
    void showMenu()
    {
        // ohne das schließt sich das Menü unter Windows nicht, wenn man daneben klickt
        juce::Process::makeForegroundProcess();

        const bool monitorPossible = canMonitor && canMonitor();
        const bool monitoringOn = isMonitoring && isMonitoring();

        juce::PopupMenu menu;
        menu.addSectionHeader ("Vocal Chain");
        menu.addItem (1, L ("Öffnen", "Open"));
        menu.addItem (2, L ("Abhören", "Monitor"), monitorPossible, monitoringOn);
        menu.addSeparator();
        menu.addItem (3, L ("Beenden", "Quit"));

        menu.showMenuAsync (juce::PopupMenu::Options(), [this] (int result)
        {
            if (result == 1 && onOpen)             onOpen();
            if (result == 2 && onToggleMonitoring) onToggleMonitoring();
            if (result == 3 && onQuit)             onQuit();
        });
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrayIcon)
};
