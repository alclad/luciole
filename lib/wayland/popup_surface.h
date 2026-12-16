#pragma once

#include "display/role_config.h"
#include "display/role_platform.h"
#include "wayland/popup_parent_attach.h"
#include "wayland/handle_cast.h"
#include "wayland/surface.h"

#include <cstdint>
#include <functional>
#include <memory>

class WaylandPopupPlatform;

class PopupSurface : public Surface {
public:
  explicit PopupSurface(WaylandConnection& connection);
  ~PopupSurface() override;

  using Surface::initialize;
  bool initialize() override { return false; }
  // Creates the popup without an xdg parent and lets attachToParent assign one.
  bool initialize(const PopupParentAttach& attachToParent, display::OutputHandle output, PopupSurfaceConfig config);
  bool initializeAsChild(display::RoleHandle parentRole, display::OutputHandle output, PopupSurfaceConfig config);
  // When commit is false, the geometry change (size, viewport destination, reposition) is left
  // pending on the wl_surface so the caller can publish it atomically with the next rendered
  // buffer. Committing here with the previous buffer still attached makes the compositor scale
  // that stale buffer to the new geometry (visible as a stretched popup on NVIDIA).
  bool resize(std::uint32_t width, std::uint32_t height, bool commit = true);
  bool repositionAnchor(const PopupSurfaceConfig& anchorConfig, bool commit = true);

  void setDismissedCallback(std::function<void()> callback);

  display::RoleHandle roleHandle() const noexcept { return m_platform->roleHandle(); }
  std::int32_t configuredX() const noexcept { return m_configuredX; }
  std::int32_t configuredY() const noexcept { return m_configuredY; }

protected:
  friend class WaylandPopupPlatform;
  friend class X11PopupPlatform;

  // xdg_surface.configure, after the platform acked it: commit the pending size.
  void applyRoleConfigure();
  // xdg_popup.configure payload.
  void setPopupConfigure(std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height);
  // xdg_popup.popup_done for this popup: stop running and notify the owner once.
  void dismiss();

private:
  void destroyRoleObjects();

  std::unique_ptr<PopupPlatform> m_platform;
  PopupSurfaceConfig m_config;
  std::function<void()> m_dismissedCallback;
  std::uint32_t m_pendingWidth = 0;
  std::uint32_t m_pendingHeight = 0;
  std::uint32_t m_repositionToken = 0;
  std::int32_t m_configuredX = 0;
  std::int32_t m_configuredY = 0;
  // Set false by the destructor. The init roundtrip re-enters event dispatch and can
  // destroy this popup mid-init; a captured copy of this token lets init detect that
  // and avoid touching freed `this`.
  std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};
