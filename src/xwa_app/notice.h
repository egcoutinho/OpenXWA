#ifndef XWA_APP_NOTICE_H
#define XWA_APP_NOTICE_H

/* A short text over the game that says what a shortcut did. It shows on every
 * screen: flight, map, pause and menus. It takes no input and doesn't pause
 * the game, unlike the notices of the options window. */

#include "aeron/scene/font_atlas.h"

/* `font` stays valid until XwaNotice_Shutdown. */
void XwaNotice_Init(const AeronFontAtlas* font);
void XwaNotice_Shutdown(void);

/* Shows `text` for two seconds, in place of the notice before it. */
void XwaNotice_Show(const char* text);

/* Hides the notice, if one shows. */
void XwaNotice_Hide(void);

/* Submits the notice for this frame. Call after the game's layers, and not
 * while the options window is open: the notice waits for it to close. */
void XwaNotice_Frame(void);

#endif
