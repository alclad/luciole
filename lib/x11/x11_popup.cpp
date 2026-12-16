#include "x11/x11_popup.h"

#include "display/popup_positioner.h"
#include "wayland/popup_surface.h"
#include "x11/x11_common.h"
#include "x11/x11_display_backend.h"
#include "x11/x11_surface_platform.h"

#include <algorithm>
#include <cstdlib>

X11PopupPlatform::X11PopupPlatform(PopupSurface& owner, X11DisplayBackend& backend)
    : m_owner(owner), m_backend(backend) {}

X11PopupPlatform::~X11PopupPlatform() { destroy(); }

X11PopupPlatform::ParentGeometry X11PopupPlatform::geometryForWindow(xcb_window_t window) const {
  ParentGeometry parent;
  parent.window = window;
  parent.surface = m_backend.surfaceForWindow(window);
  parent.constrainToScreen = !m_backend.windowIsToplevel(window);
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || window == 0) {
    return parent;
  }

  const xcb_get_geometry_cookie_t geometryCookie = xcb_get_geometry(connection, window);
  xcb_get_geometry_reply_t* geometry = xcb_get_geometry_reply(connection, geometryCookie, nullptr);
  if (geometry != nullptr) {
    parent.width = geometry->width;
    parent.height = geometry->height;
    free(geometry);
  }

  // Absolute origin in root coordinates (robust to WM reparenting of toplevels).
  const xcb_translate_coordinates_cookie_t translateCookie =
      xcb_translate_coordinates(connection, window, m_backend.root(), 0, 0);
  xcb_translate_coordinates_reply_t* translated = xcb_translate_coordinates_reply(connection, translateCookie, nullptr);
  if (translated != nullptr) {
    parent.x = translated->dst_x;
    parent.y = translated->dst_y;
    free(translated);
  }
  return parent;
}

X11PopupPlatform::ParentGeometry X11PopupPlatform::resolveParent(display::RoleHandle parentRole) const {
  xcb_window_t window = parentRole != nullptr ? m_backend.windowForRole(parentRole) : 0;
  if (window == 0) {
    // Attach mode names no parent role: fall back to the focused window, then the window
    // under the pointer, then the root at 0,0.
    window = m_backend.focusedWindow();
    if (window == 0) {
      if (const display::SurfaceHandle pointerSurface = m_backend.lastPointerSurface(); pointerSurface != nullptr) {
        window = reinterpret_cast<const X11SurfacePlatform*>(pointerSurface)->window();
      }
    }
    if (window == 0) {
      window = m_backend.root();
    }
  }
  return geometryForWindow(window);
}

void X11PopupPlatform::place(const PopupSurfaceConfig& config, const ParentGeometry& parent) {
  xcb_connection_t* connection = m_backend.connection();
  const xcb_screen_t* screen = m_backend.screen();
  const std::int32_t screenWidth = screen->width_in_pixels;
  const std::int32_t screenHeight = screen->height_in_pixels;

  std::int32_t parentWidth = config.parentWidth > 0 ? config.parentWidth : static_cast<std::int32_t>(parent.width);
  std::int32_t parentHeight = config.parentHeight > 0 ? config.parentHeight : static_cast<std::int32_t>(parent.height);
  if (parent.constrainToScreen) {
    // Nesting popups (submenus) may extend past their parent menu; constrain to the screen
    // region reachable from the parent's origin, mirroring compositor output constraints.
    parentWidth = screenWidth - parent.x;
    parentHeight = screenHeight - parent.y;
  }

  const display::PositionerInput input{
      .anchorX = config.anchorX,
      .anchorY = config.anchorY,
      .anchorWidth = config.anchorWidth,
      .anchorHeight = config.anchorHeight,
      .width = config.width,
      .height = config.height,
      .anchor = config.anchor,
      .gravity = config.gravity,
      .constraintAdjustment = config.constraintAdjustment,
      .offsetX = config.offsetX,
      .offsetY = config.offsetY,
      .parentWidth = parentWidth,
      .parentHeight = parentHeight,
  };
  const display::PositionerResult position = display::computePopupPosition(input);

  const std::int32_t maxX = std::max(0, screenWidth - static_cast<std::int32_t>(config.width));
  const std::int32_t maxY = std::max(0, screenHeight - static_cast<std::int32_t>(config.height));
  m_absX = std::clamp(parent.x + position.x, 0, maxX);
  m_absY = std::clamp(parent.y + position.y, 0, maxY);
  m_width = config.width;
  m_height = config.height;
  m_parentAbsX = parent.x;
  m_parentAbsY = parent.y;

  const std::uint32_t values[] = {
      static_cast<std::uint32_t>(m_absX),
      static_cast<std::uint32_t>(m_absY),
      config.width,
      config.height,
      XCB_STACK_MODE_ABOVE,
  };
  xcb_configure_window(
      connection, m_window,
      XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT
          | XCB_CONFIG_WINDOW_STACK_MODE,
      values
  );
  // The EGL target is (re)created against the live window size inside applyRoleConfigure,
  // so the configure request must reach the server first.
  xcb_flush(connection);

  m_owner.setPopupConfigure(
      position.x, position.y, static_cast<std::int32_t>(config.width), static_cast<std::int32_t>(config.height)
  );
  m_owner.applyRoleConfigure();
}

display::RoleHandle X11PopupPlatform::create(const PopupSurfaceConfig& config, display::RoleHandle parentRole) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr) {
    return nullptr;
  }
  auto* surfacePlatform = reinterpret_cast<X11SurfacePlatform*>(m_owner.surfaceHandle());
  if (surfacePlatform == nullptr || surfacePlatform->window() == 0) {
    return nullptr;
  }
  m_window = surfacePlatform->window();

  const ParentGeometry parent = resolveParent(parentRole);
  m_parentWindow = parent.window;
  m_parentSurface = parent.surface;

  // Override-redirect keeps the WM from decorating/managing the popup; set before mapping.
  const std::uint32_t overrideRedirect = 1;
  xcb_change_window_attributes(connection, m_window, XCB_CW_OVERRIDE_REDIRECT, &overrideRedirect);

  place(config, parent);
  xcb_map_window(connection, m_window);

  m_created = true;
  m_backend.registerRole(reinterpret_cast<display::RoleHandle>(this), m_window);
  m_backend.updateSurfaceOutput(m_window);
  return reinterpret_cast<display::RoleHandle>(this);
}

void X11PopupPlatform::destroy() {
  if (!m_created) {
    return;
  }
  m_backend.removeGrab(this);
  m_backend.unregisterRole(reinterpret_cast<display::RoleHandle>(this));
  m_created = false;
  m_window = 0;
  // The xcb window itself belongs to the owner's X11SurfacePlatform and is destroyed there.
}

display::RoleHandle X11PopupPlatform::roleHandle() const noexcept {
  return m_created ? reinterpret_cast<display::RoleHandle>(const_cast<X11PopupPlatform*>(this)) : nullptr;
}

void X11PopupPlatform::wireGrab(const PopupSurfaceConfig& config) {
  if (m_created && config.grab && config.serial != 0) {
    m_backend.pushGrab(this);
  }
}

void X11PopupPlatform::unenrollGrabHost() { m_backend.removeGrab(this); }

bool X11PopupPlatform::reposition(const PopupSurfaceConfig& config, std::uint32_t /*token*/) {
  if (!m_created || m_window == 0 || m_backend.connection() == nullptr) {
    return false;
  }
  place(config, geometryForWindow(m_parentWindow));
  xcb_flush(m_backend.connection());
  return true;
}

void X11PopupPlatform::commit() {
  if (xcb_connection_t* connection = m_backend.connection(); connection != nullptr) {
    xcb_flush(connection);
  }
}

void X11PopupPlatform::handleOutsidePress() { m_owner.dismiss(); }

void X11PopupPlatform::handleDismissKey() { m_owner.dismiss(); }

display::SurfaceHandle X11PopupPlatform::surfaceHandle() const noexcept { return m_owner.surfaceHandle(); }
