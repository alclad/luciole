#pragma once

#include <wayland-version.h>

// release requests for wl_compositor and wl_data_device_manager exist only
// since libwayland 1.25; mock-compositor tests guard those initializers.
#define LUCIOLE_WL_CORE_RELEASE (WAYLAND_VERSION_MAJOR > 1 || WAYLAND_VERSION_MINOR >= 25)
