#pragma once

#include "display/role_platform.h"

#include <cstdint>
#include <string>

struct wl_array;
struct xdg_surface;
struct xdg_toplevel;
class ToplevelSurface;
class WaylandConnection;

class WaylandToplevelPlatform final : public ToplevelPlatform {
public:
  WaylandToplevelPlatform(ToplevelSurface& owner, WaylandConnection& connection);
  ~WaylandToplevelPlatform() override;

  WaylandToplevelPlatform(const WaylandToplevelPlatform&) = delete;
  WaylandToplevelPlatform& operator=(const WaylandToplevelPlatform&) = delete;

  display::RoleHandle create(const ToplevelSurfaceConfig& config) override;
  void destroy() override;
  // The role's xdg_surface handle: what ToplevelSurface::roleHandle() publishes and
  // what popup parenting (xdg_surface.get_popup) consumes.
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

  // Wayland-only wiring for platform extensions (ToplevelSurface::xdgToplevel()).
  xdg_toplevel* xdgToplevel() const noexcept { return m_toplevel; }

  // Protocol listener entrypoints (referenced by the file-scope listener tables).
  static void handleXdgSurfaceConfigure(void* data, xdg_surface* surface, std::uint32_t serial);
  static void handleToplevelConfigure(
      void* data, xdg_toplevel* toplevel, std::int32_t width, std::int32_t height, wl_array* states
  );
  static void handleToplevelClose(void* data, xdg_toplevel* toplevel);
  static void
  handleToplevelConfigureBounds(void* data, xdg_toplevel* toplevel, std::int32_t width, std::int32_t height);
  static void handleToplevelWmCapabilities(void* data, xdg_toplevel* toplevel, wl_array* capabilities);

private:
  ToplevelSurface& m_owner;
  WaylandConnection& m_connection;
  xdg_surface* m_xdgSurface = nullptr;
  xdg_toplevel* m_toplevel = nullptr;
};
