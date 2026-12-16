#pragma once

// Opaque identity tokens for display-server objects. Under Wayland these are
// the wl_surface*/wl_output*/xdg_* pointers reinterpret_cast at the backend
// boundary; under X11 they point at stable per-window implementation objects.
// Callers treat them as opaque: compare, pass around, never dereference.

namespace display {

struct NativeSurface;
struct NativeOutput;
struct NativeRole;

using SurfaceHandle = NativeSurface*;
using OutputHandle = NativeOutput*;
using RoleHandle = NativeRole*;

}  // namespace display
