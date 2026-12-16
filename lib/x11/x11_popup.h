#pragma once

#include "display/role_platform.h"

#include <xcb/xcb.h>

#include <cstdint>

class PopupSurface;
class X11DisplayBackend;

// X11 popup role: an override-redirect window placed with the neutral xdg_positioner
// math. The window itself is owned by the owner's X11SurfacePlatform (the EGL target is
// bound to it); this role only marks it override-redirect, positions/maps it, and drives
// the facade configure/dismiss hooks. Pointer/keyboard grabs and outside-click/Escape
// dismissal are coordinated by the backend's grab stack.
class X11PopupPlatform final : public PopupPlatform {
public:
  X11PopupPlatform(PopupSurface& owner, X11DisplayBackend& backend);
  ~X11PopupPlatform() override;

  X11PopupPlatform(const X11PopupPlatform&) = delete;
  X11PopupPlatform& operator=(const X11PopupPlatform&) = delete;

  display::RoleHandle create(const PopupSurfaceConfig& config, display::RoleHandle parentRole) override;
  void destroy() override;
  display::RoleHandle roleHandle() const noexcept override;
  void wireGrab(const PopupSurfaceConfig& config) override;
  void unenrollGrabHost() override;
  bool reposition(const PopupSurfaceConfig& config, std::uint32_t token) override;
  void commit() override;

  // Backend router hooks.
  void handleOutsidePress();
  void handleDismissKey();

  xcb_window_t window() const noexcept { return m_window; }
  display::SurfaceHandle surfaceHandle() const noexcept;
  display::SurfaceHandle parentSurface() const noexcept { return m_parentSurface; }
  std::int32_t absX() const noexcept { return m_absX; }
  std::int32_t absY() const noexcept { return m_absY; }
  std::int32_t parentAbsX() const noexcept { return m_parentAbsX; }
  std::int32_t parentAbsY() const noexcept { return m_parentAbsY; }
  std::uint32_t width() const noexcept { return m_width; }
  std::uint32_t height() const noexcept { return m_height; }

private:
  struct ParentGeometry {
    xcb_window_t window = 0;
    display::SurfaceHandle surface = nullptr;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // A popup parent (submenu) must be allowed to grow past the parent menu, so the
    // positioner constrains against the screen instead of the parent's own bounds.
    bool constrainToScreen = false;
  };

  ParentGeometry resolveParent(display::RoleHandle parentRole) const;
  ParentGeometry geometryForWindow(xcb_window_t window) const;
  void place(const PopupSurfaceConfig& config, const ParentGeometry& parent);

  PopupSurface& m_owner;
  X11DisplayBackend& m_backend;
  xcb_window_t m_window = 0;
  xcb_window_t m_parentWindow = 0;
  display::SurfaceHandle m_parentSurface = nullptr;
  std::int32_t m_absX = 0;
  std::int32_t m_absY = 0;
  std::int32_t m_parentAbsX = 0;
  std::int32_t m_parentAbsY = 0;
  std::uint32_t m_width = 0;
  std::uint32_t m_height = 0;
  bool m_created = false;
};
