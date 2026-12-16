#pragma once

// Backend-neutral copies of Wayland protocol enum constants. Values are pinned
// against the generated protocol enums by static_asserts in
// wayland/wayland_display_backend.cpp (and platform/desktop_integration.cpp for
// xdg-decoration). Files that need only these constants include this header
// instead of generated protocol headers, so they compile on any backend.

#include <cstdint>

// wp_cursor_shape_device_v1.shape (cursor-shape-v1)
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT = 1;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CONTEXT_MENU = 2;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_HELP = 3;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER = 4;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_PROGRESS = 5;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT = 6;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CELL = 7;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CROSSHAIR = 8;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT = 9;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_VERTICAL_TEXT = 10;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ALIAS = 11;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_COPY = 12;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE = 13;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NO_DROP = 14;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NOT_ALLOWED = 15;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRAB = 16;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRABBING = 17;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_E_RESIZE = 18;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_N_RESIZE = 19;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NE_RESIZE = 20;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NW_RESIZE = 21;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_S_RESIZE = 22;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_SE_RESIZE = 23;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_SW_RESIZE = 24;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_W_RESIZE = 25;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE = 26;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE = 27;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NESW_RESIZE = 28;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NWSE_RESIZE = 29;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_COL_RESIZE = 30;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ROW_RESIZE = 31;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ALL_SCROLL = 32;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_IN = 33;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_OUT = 34;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DND_ASK = 35;
inline constexpr std::uint32_t WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ALL_RESIZE = 36;

// xdg_positioner.anchor / xdg_positioner.gravity (xdg-shell)
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_NONE = 0;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_TOP = 1;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_BOTTOM = 2;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_LEFT = 3;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_RIGHT = 4;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_TOP_LEFT = 5;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_BOTTOM_LEFT = 6;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_TOP_RIGHT = 7;
inline constexpr std::uint32_t XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT = 8;

inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_NONE = 0;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_TOP = 1;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_BOTTOM = 2;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_LEFT = 3;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_RIGHT = 4;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_TOP_LEFT = 5;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_BOTTOM_LEFT = 6;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_TOP_RIGHT = 7;
inline constexpr std::uint32_t XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT = 8;

// xdg_positioner.constraint_adjustment (xdg-shell)
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_NONE = 0;
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X = 1;
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y = 2;
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X = 4;
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y = 8;
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_X = 16;
inline constexpr std::uint32_t XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_Y = 32;

// xdg_toplevel.resize_edge (xdg-shell)
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_NONE = 0;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_TOP = 1;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM = 2;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_LEFT = 4;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT = 5;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT = 6;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_RIGHT = 8;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_TOP_RIGHT = 9;
inline constexpr std::uint32_t XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT = 10;

// wl_pointer.axis_source / wl_pointer.axis (wayland).
// Guarded: a TU that already sees <wayland-client-protocol.h> (e.g. transitively
// via a Wayland-only header) gets the generated enums instead; identical values.
#ifndef WL_POINTER_AXIS_SOURCE_ENUM
inline constexpr std::uint32_t WL_POINTER_AXIS_SOURCE_WHEEL = 0;
inline constexpr std::uint32_t WL_POINTER_AXIS_SOURCE_FINGER = 1;
inline constexpr std::uint32_t WL_POINTER_AXIS_SOURCE_CONTINUOUS = 2;
inline constexpr std::uint32_t WL_POINTER_AXIS_SOURCE_WHEEL_TILT = 3;
#endif

#ifndef WL_POINTER_AXIS_ENUM
inline constexpr std::uint32_t WL_POINTER_AXIS_VERTICAL_SCROLL = 0;
inline constexpr std::uint32_t WL_POINTER_AXIS_HORIZONTAL_SCROLL = 1;
#endif

// wl_shm.format (wayland)
#ifndef WL_SHM_FORMAT_ENUM
inline constexpr std::uint32_t WL_SHM_FORMAT_ARGB8888 = 0;
inline constexpr std::uint32_t WL_SHM_FORMAT_XRGB8888 = 1;
#endif

// zxdg_toplevel_decoration_v1.mode (xdg-decoration-unstable-v1)
inline constexpr std::uint32_t ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE = 1;
inline constexpr std::uint32_t ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE = 2;
