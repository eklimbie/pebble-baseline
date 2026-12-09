// theme.h: colour tokens (D-31, D-48). Light theme only; a dark theme would be
// a swap of these values once PebbleOS exposes a system dark mode to apps.
#pragma once

#include <pebble.h>

#define JDV_C_BG GColorWhite
#define JDV_C_TEXT GColorBlack
#define JDV_C_SECONDARY GColorDarkGray   // secondary text, "asleep"
#define JDV_C_BAND GColorLightGray       // bands, separators, "still"
#define JDV_C_ACCENT GColorJaegerGreen   // data marks, selected row (#00AA55)
#define JDV_C_ON_ACCENT GColorBlack      // text on the accent (≈ 6.9:1)

// Layout (emery, 200×228; from design/mockups/html at 1/2 scale).
#define JDV_MARGIN 8
#define JDV_HEADER_H 22
#define JDV_ROW_H 48
#define JDV_FOOTER_Y 200
