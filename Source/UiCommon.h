#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "DesignSystem.h"
#include "ui/FhLookAndFeel.h"
#include "ui/AppWidgets.h"

#include "Lang.h"   // L ("Deutsch", "English")

/** Runder Icon-Knopf (Faderhaus-Look). */
using IconButton = fh::IconButton;

/** Faderhaus-Look der App (Handoff „Faderhaus-Apps“): Pillen, Schalter, Menüs als schwebende Fläche. */
class AppLookAndFeel : public fh::FhLookAndFeel
{
public:
    AppLookAndFeel() = default;
};
