#ifndef _AIBACKGROUND_H
#define _AIBACKGROUND_H

//ai generated background, https://gen.pollinations.ai/docs ( Free API Classic )

//allocates buffers and starts with a random setting, returns 0 if ok
int aiInit();

//has to be called from the main loop: starts downloads, shows finished pictures and keeps their copies on sd card
//returns 1 if background was changed and screen needs full redraw
int aiLoop();

//returns 1 if bg1 is ai picture, 0 if it is a standard background
int aiIsActive();

#endif
