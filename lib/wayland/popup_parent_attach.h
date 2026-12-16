#pragma once

#include "display/handles.h"

#include <functional>

// Gives a parentless popup its parent, for parent roles that xdg_surface.get_popup cannot name
// (a desktop-shell surface whose protocol has its own get_popup request). The owner of that role
// supplies it; PopupSurface::initialize() calls it once, after creating the popup and before the
// popup's first commit. The handle is the parent's role object (xdg_popup* under Wayland).
using PopupParentAttach = std::function<void(display::RoleHandle)>;
