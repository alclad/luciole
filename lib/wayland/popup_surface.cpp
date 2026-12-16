#include "wayland/popup_surface.h"

#include "core/log.h"
#include "wayland/wayland_connection.h"

#include <algorithm>
#include <utility>

namespace {

  constexpr Logger kLog("wayland");

} // namespace

PopupSurface::PopupSurface(WaylandConnection& connection) : Surface(connection) {
  m_platform = connection.createPopupPlatform(*this);
}

PopupSurface::~PopupSurface() {
  *m_alive = false;
  m_platform->unenrollGrabHost();
  m_connection.unregisterSurface(surfaceHandle());
  destroyRoleObjects();
}

bool PopupSurface::initialize(const PopupParentAttach& attachToParent, display::OutputHandle output, PopupSurfaceConfig config) {
  if (!attachToParent || !m_connection.supportsPopups()) {
    kLog.warn("context menu skipped: missing popup parent or xdg-shell");
    return false;
  }

  std::int32_t bufferScale = 1;
  if (const auto* wlOutput = m_connection.findOutputByWl(output); wlOutput != nullptr) {
    bufferScale = wlOutput->scale;
    setConfiguredScaleNumerator(
        wlOutput->configuredScaleNumerator > 0 ? static_cast<std::uint32_t>(wlOutput->configuredScaleNumerator) : 1U
    );
  }
  setBufferScale(bufferScale);

  if (!createNativeSurface()) {
    return false;
  }

  m_connection.registerSurfaceOutput(surfaceHandle(), output);

  m_config = config;
  m_config.anchorWidth = std::max(m_config.anchorWidth, 1);
  m_config.anchorHeight = std::max(m_config.anchorHeight, 1);
  m_config.width = std::max(m_config.width, 1U);
  m_config.height = std::max(m_config.height, 1U);

  m_pendingWidth = m_config.width;
  m_pendingHeight = m_config.height;

  const display::RoleHandle role = m_platform->create(m_config, nullptr);
  if (role == nullptr) {
    destroySurface();
    return false;
  }
  attachToParent(role);

  m_platform->wireGrab(m_config);

  m_platform->commit();
  // Flush before the roundtrip to ensure any pending destroy messages from a previous
  // popup are delivered to the compositor before we ask it to configure the new one.
  m_connection.flush();
  // The roundtrip pumps the event queue, which can re-enter input dispatch and destroy
  // this popup mid-init (e.g. the owning menu closes on the same press that opened it).
  // Hold a liveness token so we never touch freed `this` once the roundtrip returns.
  auto alive = m_alive;
  const int roundtripResult = m_connection.roundtrip();
  if (!*alive) {
    return false;
  }
  if (roundtripResult < 0) {
    kLog.warn("popup: initial roundtrip failed (compositor protocol error)");
    m_platform->unenrollGrabHost();
    destroyRoleObjects();
    destroySurface();
    return false;
  }

  setRunning(true);
  return true;
}

void PopupSurface::setDismissedCallback(std::function<void()> callback) { m_dismissedCallback = std::move(callback); }

bool PopupSurface::resize(std::uint32_t width, std::uint32_t height, bool commit) {
  if (surfaceHandle() == nullptr || m_platform->roleHandle() == nullptr) {
    return false;
  }

  width = std::max(width, 1U);
  height = std::max(height, 1U);
  if (m_config.width == width
      && m_config.height == height
      && Surface::width() == width
      && Surface::height() == height) {
    return true;
  }

  m_config.width = width;
  m_config.height = height;
  m_pendingWidth = width;
  m_pendingHeight = height;

  // Update our render target immediately so async menu hydration does not leave
  // the next frame clipped to the placeholder popup size while waiting for the
  // compositor's reposition configure.
  Surface::onConfigure(width, height);

  // Advance the token only when a reposition was actually issued, matching the old
  // inline xdg_popup_reposition path (version check + positioner creation).
  const std::uint32_t token = m_repositionToken + 1;
  if (m_platform->reposition(m_config, token)) {
    m_repositionToken = token;
  }

  if (commit) {
    m_platform->commit();
    m_connection.flush();
  }
  return true;
}

bool PopupSurface::repositionAnchor(const PopupSurfaceConfig& anchorConfig, bool commit) {
  if (m_platform->roleHandle() == nullptr) {
    return false;
  }

  m_config.anchorX = anchorConfig.anchorX;
  m_config.anchorY = anchorConfig.anchorY;
  m_config.anchorWidth = std::max(anchorConfig.anchorWidth, 1);
  m_config.anchorHeight = std::max(anchorConfig.anchorHeight, 1);
  m_config.parentWidth = anchorConfig.parentWidth;
  m_config.parentHeight = anchorConfig.parentHeight;
  m_config.anchor = anchorConfig.anchor;
  m_config.gravity = anchorConfig.gravity;
  m_config.constraintAdjustment = anchorConfig.constraintAdjustment;
  m_config.offsetX = anchorConfig.offsetX;
  m_config.offsetY = anchorConfig.offsetY;

  const std::uint32_t token = m_repositionToken + 1;
  if (m_platform->reposition(m_config, token)) {
    m_repositionToken = token;
  }

  if (commit) {
    m_platform->commit();
    m_connection.flush();
  }
  return true;
}

void PopupSurface::applyRoleConfigure() {
  const std::uint32_t width = m_pendingWidth == 0 ? m_config.width : m_pendingWidth;
  const std::uint32_t height = m_pendingHeight == 0 ? m_config.height : m_pendingHeight;
  Surface::onConfigure(std::max(1U, width), std::max(1U, height));
}

void PopupSurface::setPopupConfigure(std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height) {
  m_configuredX = x;
  m_configuredY = y;
  if (width > 0) {
    m_pendingWidth = static_cast<std::uint32_t>(width);
  }
  if (height > 0) {
    m_pendingHeight = static_cast<std::uint32_t>(height);
  }
}

void PopupSurface::dismiss() {
  setRunning(false);
  auto callback = std::move(m_dismissedCallback);
  if (callback) {
    callback();
  }
}

bool PopupSurface::initializeAsChild(display::RoleHandle parentRole, display::OutputHandle output, PopupSurfaceConfig config) {
  if (parentRole == nullptr || !m_connection.supportsPopups()) {
    kLog.warn("submenu popup skipped: missing parent xdg_surface or xdg-shell");
    return false;
  }

  std::int32_t bufferScale = 1;
  if (const auto* wlOutput = m_connection.findOutputByWl(output); wlOutput != nullptr) {
    bufferScale = wlOutput->scale;
    setConfiguredScaleNumerator(
        wlOutput->configuredScaleNumerator > 0 ? static_cast<std::uint32_t>(wlOutput->configuredScaleNumerator) : 1U
    );
  }
  setBufferScale(bufferScale);

  if (!createNativeSurface()) {
    return false;
  }

  m_connection.registerSurfaceOutput(surfaceHandle(), output);

  m_config = config;
  m_config.anchorWidth = std::max(m_config.anchorWidth, 1);
  m_config.anchorHeight = std::max(m_config.anchorHeight, 1);
  m_config.width = std::max(m_config.width, 1U);
  m_config.height = std::max(m_config.height, 1U);

  m_pendingWidth = m_config.width;
  m_pendingHeight = m_config.height;

  // popup-of-popup: the platform passes the parent xdg_surface directly
  const display::RoleHandle role = m_platform->create(m_config, parentRole);
  if (role == nullptr) {
    destroySurface();
    return false;
  }

  m_platform->wireGrab(m_config);

  m_platform->commit();
  m_connection.flush();
  // The roundtrip pumps the event queue, which can re-enter input dispatch and destroy
  // this popup mid-init (e.g. the owning menu closes on the same press that opened it).
  // Hold a liveness token so we never touch freed `this` once the roundtrip returns.
  auto alive = m_alive;
  const int roundtripResult = m_connection.roundtrip();
  if (!*alive) {
    return false;
  }
  if (roundtripResult < 0) {
    kLog.warn("submenu popup: initial roundtrip failed (compositor protocol error)");
    m_platform->unenrollGrabHost();
    destroyRoleObjects();
    destroySurface();
    return false;
  }

  setRunning(true);
  return true;
}

void PopupSurface::destroyRoleObjects() { m_platform->destroy(); }
