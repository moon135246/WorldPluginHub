#pragma once
#include "keys.h"

namespace hub::overlays {
void initialize(bool showHint);
void tick(const Shortcuts& hotkeys);
void panelVisible(bool shown);
void release();
bool beginResize(int edge,POINT at);
void drag(POINT at);
void finishResize(bool apply);
bool resizing();
}
