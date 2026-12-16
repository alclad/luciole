#pragma once

#include <cstdint>

// Native window/display descriptors handed to the render backend. The render
// layer stays free of display-server headers; backends cast the void* members
// to their concrete types (wl_display*/wl_surface* or xcb_connection_t*/xcb_window_t).

namespace display {

enum class NativeWindowKind : std::uint8_t { Wayland, X11 };

struct NativeWindow {
  NativeWindowKind kind = NativeWindowKind::Wayland;
  void* wlSurface = nullptr;
  std::uint64_t xcbWindow = 0;
};

enum class NativeDisplayKind : std::uint8_t { Wayland, X11 };

struct NativeDisplay {
  NativeDisplayKind kind = NativeDisplayKind::Wayland;
  void* wlDisplay = nullptr;
  void* xcbConnection = nullptr;
};

}  // namespace display
