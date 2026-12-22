#ifndef _CLAUDEWIDGET_H
#define _CLAUDEWIDGET_H

#include <Arduino.h>
#include <time.h>

#include <qbkGf.h>

//cat position on the screen, x and width have to be even ( see redrawLCDRect )
#define CLAUDE_CAT_X      8
#define CLAUDE_CAT_Y      216
#define CLAUDE_CAT_WIDTH  72
#define CLAUDE_CAT_HEIGHT 72

//order has to match animation clips in /neko.gfa
#define CLAUDE_MOOD_IDLE      0
#define CLAUDE_MOOD_WORKING   1
#define CLAUDE_MOOD_ATTENTION 2
#define CLAUDE_MOOD_DONE      3
#define CLAUDE_MOOD_ASLEEP    4

//loads cat animation from sd card, returns 0 if ok
int claudeInit();

//returns mood number or -1 if name is unknown
int claudeMoodFromName( const char *name );

//percent < 0 - unknown, resetTime 0 - unknown
void claudeSetUsage( int mood, float percent5h, time_t reset5h, float percent7d, time_t reset7d );

//returns 1 if there was no data from pc for too long
int claudeIsStale();

//draws cat and usage bars on already drawn background
int claudeDrawStrip();

//moves animation forward, returns 1 if cat area of the screen bitmap was redrawn
int claudeAnimateCat();

#endif
