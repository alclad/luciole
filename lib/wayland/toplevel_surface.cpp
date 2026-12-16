#include "wayland/toplevel_surface.h"

#include "core/log.h"
#include "wayland/wayland_connection.h"
#include "wayland/wayland_toplevel.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace {

  constexpr Logger kLog("wayland");

} // namespace

ToplevelSurface::ToplevelSurface(WaylandConnection& connection) : Surface(connection) {
  m_platform = connection.createToplevelPlatform(*this);
}

ToplevelSurface::~ToplevelSurface() {
  *m_alive = false;
  m_connection.unregisterSurface(surfaceHandle());
  destroyRoleObjects();
}

bool ToplevelSurface::initialize(display::OutputHandle output, const ToplevelSurfaceConfig& config) {
  if (surfaceHandle() != nullptr) {
    return false;
  }
  if (!m_connection.supportsToplevels()) {
    kLog.warn("toplevel: missing xdg-shell");
    return false;
  }

  if (!createNativeSurface()) {
    return false;
  }

  std::int32_t bufferScale = 1;
  if (output != nullptr) {
    if (const auto* wlOutput = m_connection.findOutputByWl(output); wlOutput != nullptr) {
      bufferScale = wlOutput->scale;
    }
    m_connection.registerSurfaceOutput(surfaceHandle(), output);
  }
  setBufferScale(bufferScale);

  m_pendingWidth = std::max<std::uint32_t>(1, config.width);
  m_pendingHeight = std::max<std::uint32_t>(1, config.height);
  m_lastToplevelWidth = 0;
  m_lastToplevelHeight = 0;
  m_maximized = m_fullscreen = m_activated = m_suspended = false;
  m_pendingMaximized = m_pendingFullscreen = m_pendingActivated = m_pendingSuspended = false;

  const display::RoleHandle role = m_platform->create(config);
  if (role == nullptr) {
    destroySurface();
    return false;
  }

  const auto alive = m_alive;
  setRunning(true);
  if (const auto callback = m_roleCreatedCallback) {
    callback(role);
  }
  if (!*alive) {
    return false;
  }
  if (!isRunning()) {
    destroyRoleObjects();
    destroySurface();
    return false;
  }
  m_platform->commit();
  m_connection.flush();
  const int result = m_connection.roundtrip();
  if (!*alive) {
    return false;
  }
  if (result < 0 || !isRunning()) {
    setRunning(false);
    if (result < 0) {
      kLog.warn("toplevel: initial roundtrip failed");
    }
    destroyRoleObjects();
    destroySurface();
    return false;
  }

  return true;
}

void ToplevelSurface::setClosedCallback(std::function<void()> callback) { m_closedCallback = std::move(callback); }

void ToplevelSurface::setMinSize(std::uint32_t minWidth, std::uint32_t minHeight) {
  m_platform->setMinSize(minWidth, minHeight);
}

void ToplevelSurface::beginMove(std::uint32_t serial) { m_platform->beginMove(serial); }

void ToplevelSurface::beginResize(std::uint32_t serial, std::uint32_t edges) { m_platform->beginResize(serial, edges); }

void ToplevelSurface::minimize() { m_platform->minimize(); }

void ToplevelSurface::toggleMaximized() { m_platform->setMaximized(!m_maximized); }

void ToplevelSurface::toggleFullscreen() { m_platform->setFullscreen(!m_fullscreen); }

void ToplevelSurface::setTitle(const std::string& title) { m_platform->setTitle(title); }

void ToplevelSurface::showWindowMenu(std::uint32_t serial, std::int32_t x, std::int32_t y) {
  m_platform->showWindowMenu(serial, x, y);
}

void ToplevelSurface::close() {
  if (!isRunning()) {
    return;
  }
  setRunning(false);
  if (const auto callback = m_closedCallback) {
    callback();
  }
}

void ToplevelSurface::setRoleLifecycleCallbacks(
    std::function<void(display::RoleHandle)> created, std::function<void()> destroying
) {
  if (m_platform->roleHandle() != nullptr) {
    throw std::logic_error("toplevel role hooks must be registered before initialization");
  }
  m_roleCreatedCallback = std::move(created);
  m_roleDestroyingCallback = std::move(destroying);
}

xdg_toplevel* ToplevelSurface::xdgToplevel() const noexcept {
  // Wayland-only wiring: the connection factory always builds the Wayland platform here.
  return static_cast<const WaylandToplevelPlatform*>(m_platform.get())->xdgToplevel();
}

void ToplevelSurface::applyRoleConfigure() {
  std::uint32_t width = m_pendingWidth;
  std::uint32_t height = m_pendingHeight;
  if (m_lastToplevelWidth > 0) {
    width = static_cast<std::uint32_t>(m_lastToplevelWidth);
  }
  if (m_lastToplevelHeight > 0) {
    height = static_cast<std::uint32_t>(m_lastToplevelHeight);
  }
  width = std::max<std::uint32_t>(1, width);
  height = std::max<std::uint32_t>(1, height);
  m_maximized = m_pendingMaximized;
  m_fullscreen = m_pendingFullscreen;
  m_activated = m_pendingActivated;
  m_suspended = m_pendingSuspended;
  Surface::onConfigure(width, height);
}

void ToplevelSurface::setPendingToplevelConfigure(
    std::int32_t width, std::int32_t height, bool maximized, bool fullscreen, bool activated, bool suspended
) {
  m_lastToplevelWidth = width;
  m_lastToplevelHeight = height;
  m_pendingMaximized = maximized;
  m_pendingFullscreen = fullscreen;
  m_pendingActivated = activated;
  m_pendingSuspended = suspended;
  if (width > 0) {
    m_pendingWidth = static_cast<std::uint32_t>(width);
  }
  if (height > 0) {
    m_pendingHeight = static_cast<std::uint32_t>(height);
  }
}

void ToplevelSurface::destroyRoleObjects() {
  if (m_platform->roleHandle() != nullptr) {
    if (const auto callback = m_roleDestroyingCallback) {
      callback();
    }
  }
  m_platform->destroy();
}
