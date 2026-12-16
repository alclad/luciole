#pragma once

#include "display/manual_window_geometry.h"
#include "display/role_platform.h"

#include <xcb/xcb.h>

#include <cstdint>
#include <string>

class ToplevelSurface;
class X11DisplayBackend;

// X11 toplevel role: ICCCM/EWMH window-manager hints on the owner's xcb window.
// The app draws its own title bar (CSD), so _MOTIF_WM_HINTS disables server
// decorations. ConfigureNotify/focus/close are routed here by the backend.
class X11ToplevelPlatform final : public ToplevelPlatform {
public:
  X11ToplevelPlatform(ToplevelSurface& owner, X11DisplayBackend& backend);
  ~X11ToplevelPlatform() override;

  X11ToplevelPlatform(const X11ToplevelPlatform&) = delete;
  X11ToplevelPlatform& operator=(const X11ToplevelPlatform&) = delete;

  display::RoleHandle create(const ToplevelSurfaceConfig& config) override;
  void destroy() override;
  display::RoleHandle roleHandle() const noexcept override;
  void setMinSize(std::uint32_t w, std::uint32_t h) override;
  void beginMove(std::uint32_t serial) override;
  void beginResize(std::uint32_t serial, std::uint32_t edges) override;
  void minimize() override;
  void setMaximized(bool on) override;
  void setFullscreen(bool on) override;
  void setTitle(const std::string& title) override;
  void showWindowMenu(std::uint32_t serial, std::int32_t x, std::int32_t y) override;
  void commit() override;

  // Backend router hooks.
  void handleConfigure(std::uint32_t width, std::uint32_t height);
  void handleFocus(bool entered);
  void handleClose();
  void handleStateChange();
  void refreshState();
  void handleDragMotion(std::int32_t rootX, std::int32_t rootY);
  void handleDragEnd();

  xcb_window_t window() const noexcept { return m_window; }

private:
  void applyConfigure();
  void updateNormalHints();
  void sendNetWmState(std::uint32_t action, xcb_atom_t first, xcb_atom_t second);
  void beginMoveResize(std::uint32_t direction);
  void beginManualDrag(std::uint32_t direction);
  void configureGeometry(const display::WindowGeometry& geometry);
  void setNetWmStateProperty(bool maximized, bool fullscreen);
  void applyManagedState(bool maximized, bool fullscreen);

  ToplevelSurface& m_owner;
  X11DisplayBackend& m_backend;
  xcb_window_t m_window = 0;
  std::uint32_t m_minWidth = 0;
  std::uint32_t m_minHeight = 0;
  std::uint32_t m_width = 0;
  std::uint32_t m_height = 0;
  bool m_maximized = false;
  bool m_fullscreen = false;
  bool m_activated = false;
  bool m_created = false;

  // WM-less fallback: client-side interactive move/resize and state geometry.
  bool m_dragActive = false;
  bool m_dragResize = false;
  std::uint32_t m_dragDirection = 0;
  std::int32_t m_dragStartRootX = 0;
  std::int32_t m_dragStartRootY = 0;
  display::WindowGeometry m_dragStartRect;
  display::WindowGeometry m_dragLastRect;
  bool m_dragHasLastRect = false;
  bool m_hasNormalRect = false;
  display::WindowGeometry m_normalRect;
};
