#pragma once

#include "display/handles.h"

struct wl_output;
struct wl_surface;
struct xdg_popup;
struct xdg_surface;
struct xdg_toplevel;

// Wayland backend boundary: neutral handles ARE the protocol object pointers.
// Only Wayland implementation files may cast; neutral code treats handles as opaque.
namespace wayland {

inline display::SurfaceHandle toSurfaceHandle(wl_surface* surface) noexcept {
  return reinterpret_cast<display::SurfaceHandle>(surface);
}
inline wl_surface* toWlSurface(display::SurfaceHandle handle) noexcept {
  return reinterpret_cast<wl_surface*>(handle);
}

inline display::OutputHandle toOutputHandle(wl_output* output) noexcept {
  return reinterpret_cast<display::OutputHandle>(output);
}
inline wl_output* toWlOutput(display::OutputHandle handle) noexcept {
  return reinterpret_cast<wl_output*>(handle);
}

inline display::RoleHandle toRoleHandle(xdg_surface* surface) noexcept {
  return reinterpret_cast<display::RoleHandle>(surface);
}
inline display::RoleHandle toRoleHandle(xdg_toplevel* toplevel) noexcept {
  return reinterpret_cast<display::RoleHandle>(toplevel);
}
inline display::RoleHandle toRoleHandle(xdg_popup* popup) noexcept {
  return reinterpret_cast<display::RoleHandle>(popup);
}
inline xdg_surface* toXdgSurface(display::RoleHandle handle) noexcept {
  return reinterpret_cast<xdg_surface*>(handle);
}
inline xdg_toplevel* toXdgToplevel(display::RoleHandle handle) noexcept {
  return reinterpret_cast<xdg_toplevel*>(handle);
}
inline xdg_popup* toXdgPopup(display::RoleHandle handle) noexcept {
  return reinterpret_cast<xdg_popup*>(handle);
}

}  // namespace wayland
