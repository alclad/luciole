#include "wayland/wayland_toplevel.h"

#include "wayland/handle_cast.h"
#include "wayland/toplevel_surface.h"
#include "wayland/wayland_connection.h"
#include "xdg-shell-client-protocol.h"

#include <algorithm>
#include <span>

namespace {

  const xdg_surface_listener kXdgSurfaceListener = {
      .configure = &WaylandToplevelPlatform::handleXdgSurfaceConfigure,
  };

  const xdg_toplevel_listener kToplevelListener = {
      .configure = &WaylandToplevelPlatform::handleToplevelConfigure,
      .close = &WaylandToplevelPlatform::handleToplevelClose,
      .configure_bounds = &WaylandToplevelPlatform::handleToplevelConfigureBounds,
      .wm_capabilities = &WaylandToplevelPlatform::handleToplevelWmCapabilities,
  };

} // namespace

WaylandToplevelPlatform::WaylandToplevelPlatform(ToplevelSurface& owner, WaylandConnection& connection)
    : m_owner(owner), m_connection(connection) {}

WaylandToplevelPlatform::~WaylandToplevelPlatform() { destroy(); }

display::RoleHandle WaylandToplevelPlatform::create(const ToplevelSurfaceConfig& config) {
  m_xdgSurface =
      xdg_wm_base_get_xdg_surface(m_connection.xdgWmBase(), wayland::toWlSurface(m_owner.surfaceHandle()));
  if (m_xdgSurface == nullptr) {
    return nullptr;
  }
  xdg_surface_add_listener(m_xdgSurface, &kXdgSurfaceListener, this);

  m_toplevel = xdg_surface_get_toplevel(m_xdgSurface);
  if (m_toplevel == nullptr) {
    // Match the facade's old failure path: release the partial role objects without
    // firing the destroying hook (the role never existed); the facade destroys the surface.
    destroy();
    return nullptr;
  }

  xdg_toplevel_add_listener(m_toplevel, &kToplevelListener, this);
  if (!config.title.empty()) {
    xdg_toplevel_set_title(m_toplevel, config.title.c_str());
  }
  if (!config.appId.empty()) {
    xdg_toplevel_set_app_id(m_toplevel, config.appId.c_str());
  }
  if (config.minWidth > 0 || config.minHeight > 0) {
    xdg_toplevel_set_min_size(
        m_toplevel, static_cast<std::int32_t>(config.minWidth), static_cast<std::int32_t>(config.minHeight)
    );
  }
  return wayland::toRoleHandle(m_toplevel);
}

void WaylandToplevelPlatform::destroy() {
  if (m_toplevel != nullptr) {
    xdg_toplevel_destroy(m_toplevel);
    m_toplevel = nullptr;
  }
  if (m_xdgSurface != nullptr) {
    xdg_surface_destroy(m_xdgSurface);
    m_xdgSurface = nullptr;
  }
}

display::RoleHandle WaylandToplevelPlatform::roleHandle() const noexcept {
  return wayland::toRoleHandle(m_xdgSurface);
}

void WaylandToplevelPlatform::setMinSize(std::uint32_t w, std::uint32_t h) {
  if (m_toplevel != nullptr) {
    xdg_toplevel_set_min_size(m_toplevel, static_cast<std::int32_t>(w), static_cast<std::int32_t>(h));
  }
}

void WaylandToplevelPlatform::beginMove(std::uint32_t serial) {
  if (m_toplevel != nullptr && m_connection.seat() != nullptr && serial != 0) {
    xdg_toplevel_move(m_toplevel, m_connection.seat(), serial);
  }
}

void WaylandToplevelPlatform::beginResize(std::uint32_t serial, std::uint32_t edges) {
  if (m_toplevel != nullptr && m_connection.seat() != nullptr && serial != 0) {
    xdg_toplevel_resize(m_toplevel, m_connection.seat(), serial, edges);
  }
}

void WaylandToplevelPlatform::minimize() {
  if (m_toplevel != nullptr) {
    xdg_toplevel_set_minimized(m_toplevel);
  }
}

void WaylandToplevelPlatform::setMaximized(bool on) {
  if (m_toplevel == nullptr) {
    return;
  }
  if (on) {
    xdg_toplevel_set_maximized(m_toplevel);
  } else {
    xdg_toplevel_unset_maximized(m_toplevel);
  }
}

void WaylandToplevelPlatform::setFullscreen(bool on) {
  if (m_toplevel == nullptr) {
    return;
  }
  if (on) {
    xdg_toplevel_set_fullscreen(m_toplevel, nullptr);
  } else {
    xdg_toplevel_unset_fullscreen(m_toplevel);
  }
}

void WaylandToplevelPlatform::setTitle(const std::string& title) {
  if (m_toplevel != nullptr) {
    xdg_toplevel_set_title(m_toplevel, title.c_str());
  }
}

void WaylandToplevelPlatform::showWindowMenu(std::uint32_t serial, std::int32_t x, std::int32_t y) {
  if (m_toplevel != nullptr && m_connection.seat() != nullptr && serial != 0) {
    xdg_toplevel_show_window_menu(m_toplevel, m_connection.seat(), serial, x, y);
  }
}

void WaylandToplevelPlatform::commit() { wl_surface_commit(wayland::toWlSurface(m_owner.surfaceHandle())); }

void WaylandToplevelPlatform::handleXdgSurfaceConfigure(void* data, xdg_surface* surface, std::uint32_t serial) {
  auto* self = static_cast<WaylandToplevelPlatform*>(data);
  xdg_surface_ack_configure(surface, serial);
  self->m_owner.applyRoleConfigure();
}

void WaylandToplevelPlatform::handleToplevelConfigure(
    void* data, xdg_toplevel* /*toplevel*/, std::int32_t width, std::int32_t height, wl_array* states
) {
  auto* self = static_cast<WaylandToplevelPlatform*>(data);
  const auto values = std::span(static_cast<const std::uint32_t*>(states->data), states->size / sizeof(std::uint32_t));
  self->m_owner.setPendingToplevelConfigure(
      width, height, std::ranges::contains(values, XDG_TOPLEVEL_STATE_MAXIMIZED),
      std::ranges::contains(values, XDG_TOPLEVEL_STATE_FULLSCREEN),
      std::ranges::contains(values, XDG_TOPLEVEL_STATE_ACTIVATED),
      std::ranges::contains(values, XDG_TOPLEVEL_STATE_SUSPENDED)
  );
}

void WaylandToplevelPlatform::handleToplevelClose(void* data, xdg_toplevel* /*toplevel*/) {
  auto* self = static_cast<WaylandToplevelPlatform*>(data);
  self->m_owner.close();
}

void WaylandToplevelPlatform::handleToplevelConfigureBounds(
    void* /*data*/, xdg_toplevel* /*toplevel*/, std::int32_t /*width*/, std::int32_t /*height*/
) {}

void WaylandToplevelPlatform::
    handleToplevelWmCapabilities(void* /*data*/, xdg_toplevel* /*toplevel*/, wl_array* /*capabilities*/) {}
