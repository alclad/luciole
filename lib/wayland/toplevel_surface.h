#pragma once

#include "display/role_config.h"
#include "display/role_platform.h"
#include "wayland/handle_cast.h"
#include "wayland/surface.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

struct xdg_toplevel;
class WaylandToplevelPlatform;
class X11ToplevelPlatform;

class ToplevelSurface : public Surface {
public:
  explicit ToplevelSurface(WaylandConnection& connection);
  ~ToplevelSurface() override;

  using Surface::initialize;
  bool initialize() override { return false; }
  bool initialize(display::OutputHandle output, const ToplevelSurfaceConfig& config);

  void setClosedCallback(std::function<void()> callback);
  void setMinSize(std::uint32_t minWidth, std::uint32_t minHeight);
  void beginMove(std::uint32_t serial);
  void beginResize(std::uint32_t serial, std::uint32_t edges);
  void minimize();
  void toggleMaximized();
  void toggleFullscreen();
  void setTitle(const std::string& title);
  void showWindowMenu(std::uint32_t serial, std::int32_t x, std::int32_t y);
  // Stops the window and notifies its owner once; does not destroy this object.
  void close();

  // Borrowed role access. Register hooks before initialize(): created runs before the
  // initial commit, destroying before the role is released (also after failed initialization).
  // Hook owners must outlive the surface; destroying must not throw. Applications own
  // attached extension objects and must release them from destroying, not destroy the role.
  // The created hook receives the role object handle (xdg_toplevel* under Wayland).
  void setRoleLifecycleCallbacks(std::function<void(display::RoleHandle)> created, std::function<void()> destroying);
  xdg_toplevel* xdgToplevel() const noexcept;
  // Last state committed with xdg_surface.configure, visible to the configure callback.
  bool maximized() const noexcept { return m_maximized; }
  bool fullscreen() const noexcept { return m_fullscreen; }
  bool activated() const noexcept { return m_activated; }
  bool suspended() const noexcept { return m_suspended; }

  display::RoleHandle roleHandle() const noexcept { return m_platform->roleHandle(); }

protected:
  friend class WaylandToplevelPlatform;
  friend class X11ToplevelPlatform;

  // xdg_surface.configure, after the platform acked it: commit the pending state.
  void applyRoleConfigure();
  // xdg_toplevel.configure payload, parsed by the platform.
  void setPendingToplevelConfigure(
      std::int32_t width, std::int32_t height, bool maximized, bool fullscreen, bool activated, bool suspended
  );

private:
  void destroyRoleObjects();

  std::unique_ptr<ToplevelPlatform> m_platform;
  std::function<void()> m_closedCallback;
  std::function<void(display::RoleHandle)> m_roleCreatedCallback;
  std::function<void()> m_roleDestroyingCallback;
  std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
  std::uint32_t m_pendingWidth = 0;
  std::uint32_t m_pendingHeight = 0;
  std::int32_t m_lastToplevelWidth = 0;
  std::int32_t m_lastToplevelHeight = 0;
  bool m_maximized = false, m_fullscreen = false, m_activated = false, m_suspended = false;
  bool m_pendingMaximized = false, m_pendingFullscreen = false, m_pendingActivated = false, m_pendingSuspended = false;
};
