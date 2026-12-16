#pragma once

#include "display/role_platform.h"

#include <cstdint>

struct xdg_popup;
struct xdg_surface;
class PopupSurface;
class WaylandConnection;

class WaylandPopupPlatform final : public PopupPlatform {
public:
  WaylandPopupPlatform(PopupSurface& owner, WaylandConnection& connection);
  ~WaylandPopupPlatform() override;

  WaylandPopupPlatform(const WaylandPopupPlatform&) = delete;
  WaylandPopupPlatform& operator=(const WaylandPopupPlatform&) = delete;

  display::RoleHandle create(const PopupSurfaceConfig& config, display::RoleHandle parentRole) override;
  void destroy() override;
  // The role's xdg_surface handle: what PopupSurface::roleHandle() publishes and
  // what popup-of-popup parenting (xdg_surface.get_popup) consumes.
  display::RoleHandle roleHandle() const noexcept override;
  void wireGrab(const PopupSurfaceConfig& config) override;
  void unenrollGrabHost() override;
  bool reposition(const PopupSurfaceConfig& config, std::uint32_t token) override;
  void commit() override;

  // Protocol listener entrypoints (referenced by the file-scope listener tables).
  static void handleXdgSurfaceConfigure(void* data, xdg_surface* surface, std::uint32_t serial);
  static void handlePopupConfigure(
      void* data, xdg_popup* popup, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height
  );
  static void handlePopupDone(void* data, xdg_popup* popup);
  static void handlePopupRepositioned(void* data, xdg_popup* popup, std::uint32_t token);

private:
  PopupSurface& m_owner;
  WaylandConnection& m_connection;
  xdg_surface* m_xdgSurface = nullptr;
  xdg_popup* m_popup = nullptr;
  bool m_enrolledInGrabHost = false;
};
