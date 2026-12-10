// theme.h: colour tokens (D-31, D-48). Light theme only; a dark theme would be
// a swap of these values once the SDK exposes the system dark mode to apps.
//
// In a launch (§3): every screen (step 4). Spec: D-31, D-48, D-102.
#pragma once

#include <pebble.h>

#define JDV_C_BG GColorWhite
#define JDV_C_TEXT GColorBlack           // all text (D-102)
#define JDV_C_MUTED GColorDarkGray       // marks only, never text: "asleep", the pause icon
#define JDV_C_BAND GColorLightGray       // bands, separators, "still"
#define JDV_C_ACCENT GColorJaegerGreen   // data marks, selected row (#00AA55)
#define JDV_C_ON_ACCENT GColorBlack      // text on the accent (≈ 6.9:1)

// Layout: everything else is measured from text and layer bounds (D-91).
#define JDV_MARGIN 8
#define JDV_IND_W 18  // room at a page footer's right for the "more below" arrow (D-94)
