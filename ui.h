#ifndef _UI_H
#define _UI_H

#include <Arduino.h>

#include <qbkGf.h>
#include "ESPDateTime.h"

#include "FS.h"
#include "SD.h"

#include "CSensors.h"

//clock area, x and width have to be even ( see redrawLCDRect )
#define UI_CLOCK_X      296
#define UI_CLOCK_Y      12
#define UI_CLOCK_WIDTH  184
#define UI_CLOCK_HEIGHT 38

int uiInit();
int uiTextWidth( tgfFont *font, char *text );
int uiDrawClock();
int uiMainScreen();

#endif
