#include "wayland/wayland_popup.h"

#include "wayland/handle_cast.h"
#include "wayland/popup_grab_host.h"
#include "wayland/popup_surface.h"
#include "wayland/wayland_connection.h"
#include "xdg-shell-client-protocol.h"

namespace {

  const xdg_surface_listener kXdgSurfaceListener = {
      .configure = &WaylandPopupPlatform::handleXdgSurfaceConfigure,
  };

  const xdg_popup_listener kPopupListener = {
      .configure = &WaylandPopupPlatform::handlePopupConfigure,
      .popup_done = &WaylandPopupPlatform::handlePopupDone,
      .repositioned = &WaylandPopupPlatform::handlePopupRepositioned,
  };

  xdg_positioner* createPositioner(xdg_wm_base* wmBase, const PopupSurfaceConfig& config) {
    if (wmBase == nullptr) {
      return nullptr;
    }

    xdg_positioner* positioner = xdg_wm_base_create_positioner(wmBase);
    if (positioner == nullptr) {
      return nullptr;
    }

    xdg_positioner_set_size(
        positioner, static_cast<std::int32_t>(config.width), static_cast<std::int32_t>(config.height)
    );
    xdg_positioner_set_anchor_rect(positioner, config.anchorX, config.anchorY, config.anchorWidth, config.anchorHeight);
    xdg_positioner_set_anchor(positioner, config.anchor);
    xdg_positioner_set_gravity(positioner, config.gravity);
    xdg_positioner_set_constraint_adjustment(positioner, config.constraintAdjustment);
    xdg_positioner_set_offset(positioner, config.offsetX, config.offsetY);
    if (config.reactive && xdg_positioner_get_version(positioner) >= XDG_POSITIONER_SET_REACTIVE_SINCE_VERSION) {
      xdg_positioner_set_reactive(positioner);
    }
    if (xdg_positioner_get_version(positioner) >= XDG_POSITIONER_SET_PARENT_SIZE_SINCE_VERSION
        && config.parentWidth > 0
        && config.parentHeight > 0) {
      xdg_positioner_set_parent_size(positioner, config.parentWidth, config.parentHeight);
    }
    return positioner;
  }

} // namespace

WaylandPopupPlatform::WaylandPopupPlatform(PopupSurface& owner, WaylandConnection& connection)
    : m_owner(owner), m_connection(connection) {}

WaylandPopupPlatform::~WaylandPopupPlatform() { destroy(); }

display::RoleHandle WaylandPopupPlatform::create(const PopupSurfaceConfig& config, display::RoleHandle parentRole) {
  m_xdgSurface =
      xdg_wm_base_get_xdg_surface(m_connection.xdgWmBase(), wayland::toWlSurface(m_owner.surfaceHandle()));
  if (m_xdgSurface == nullptr) {
    return nullptr;
  }
  xdg_surface_add_listener(m_xdgSurface, &kXdgSurfaceListener, this);

  xdg_positioner* positioner = createPositioner(m_connection.xdgWmBase(), config);
  if (positioner == nullptr) {
    destroy();
    return nullptr;
  }

  m_popup = xdg_surface_get_popup(m_xdgSurface, parentRole != nullptr ? wayland::toXdgSurface(parentRole) : nullptr, positioner);
  xdg_positioner_destroy(positioner);
  if (m_popup == nullptr) {
    destroy();
    return nullptr;
  }

  xdg_popup_add_listener(m_popup, &kPopupListener, this);
  return wayland::toRoleHandle(m_popup);
}

void WaylandPopupPlatform::destroy() {
  if (m_popup != nullptr) {
    xdg_popup* popup = m_popup;
    m_popup = nullptr;
    xdg_popup_destroy(popup);
  }
  if (m_xdgSurface != nullptr) {
    xdg_surface* surface = m_xdgSurface;
    m_xdgSurface = nullptr;
    xdg_surface_destroy(surface);
  }
}

display::RoleHandle WaylandPopupPlatform::roleHandle() const noexcept { return wayland::toRoleHandle(m_xdgSurface); }

void WaylandPopupPlatform::wireGrab(const PopupSurfaceConfig& config) {
  // When a focus_grab host is active, xdg_popup_grab conflicts with it on
  // Hyprland (the compositor sends popup_done shortly after the focus_grab
  // commit, tearing this popup down). Enroll with the host instead so its
  // whitelist covers this popup, and skip xdg_popup_grab.
  PopupGrabHost* host = m_connection.popupGrabHost();
  const display::SurfaceHandle surface = m_owner.surfaceHandle();
  if (host != nullptr && surface != nullptr) {
    host->registerPopupSurface(surface);
    m_enrolledInGrabHost = true;
    return;
  }
  if (config.grab && config.serial != 0 && m_connection.seat() != nullptr && m_popup != nullptr) {
    xdg_popup_grab(m_popup, m_connection.seat(), config.serial);
  }
}

void WaylandPopupPlatform::unenrollGrabHost() {
  if (!m_enrolledInGrabHost) {
    return;
  }
  m_enrolledInGrabHost = false;
  const display::SurfaceHandle surface = m_owner.surfaceHandle();
  if (auto* host = m_connection.popupGrabHost(); host != nullptr && surface != nullptr) {
    host->unregisterPopupSurface(surface);
  }
}

bool WaylandPopupPlatform::reposition(const PopupSurfaceConfig& config, std::uint32_t token) {
  if (m_popup == nullptr || xdg_popup_get_version(m_popup) < XDG_POPUP_REPOSITION_SINCE_VERSION) {
    return false;
  }
  xdg_positioner* positioner = createPositioner(m_connection.xdgWmBase(), config);
  if (positioner == nullptr) {
    return false;
  }
  xdg_popup_reposition(m_popup, positioner, token);
  xdg_positioner_destroy(positioner);
  return true;
}

void WaylandPopupPlatform::commit() { wl_surface_commit(wayland::toWlSurface(m_owner.surfaceHandle())); }

void WaylandPopupPlatform::handleXdgSurfaceConfigure(void* data, xdg_surface* surface, std::uint32_t serial) {
  auto* self = static_cast<WaylandPopupPlatform*>(data);
  xdg_surface_ack_configure(surface, serial);
  self->m_owner.applyRoleConfigure();
}

void WaylandPopupPlatform::handlePopupConfigure(
    void* data, xdg_popup* /*popup*/, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height
) {
  auto* self = static_cast<WaylandPopupPlatform*>(data);
  self->m_owner.setPopupConfigure(x, y, width, height);
}

void WaylandPopupPlatform::handlePopupDone(void* data, xdg_popup* popup) {
  auto* self = static_cast<WaylandPopupPlatform*>(data);
  if (self->m_popup == nullptr || self->m_popup != popup) {
    return;
  }
  self->m_owner.dismiss();
}

void WaylandPopupPlatform::handlePopupRepositioned(void* /*data*/, xdg_popup* /*popup*/, std::uint32_t /*token*/) {}
