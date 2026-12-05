// SPDX-License-Identifier: GPL-3.0-or-later
// The server list of the game's online flow (seam/online_scenes.cpp; docs/architecture.md, Online play), for the
// overrides of TAdMultiChgGameModeGC that open its scenes. C++, since its scenes are the game's TObjects.
#ifndef PREBURST_ONLINE_SCENES_H
#define PREBURST_ONLINE_SCENES_H

#include "pso/system/task/TObject.h"

// The states of TAdMultiChgGameModeGC::create_mode_scene the port adds after the console's 0 to 29.
enum { preburst_server_list_state = 30, preburst_server_add_state = 31 };

// The list of servers to connect to, and the address's keyboard that adds one: the scenes create_mode_scene makes.
TObject* preburst_server_list_scene(TObject* parent);
TObject* preburst_server_add_scene(TObject* parent);

#endif
