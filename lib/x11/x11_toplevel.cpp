#include "x11/x11_toplevel.h"

#include "display/protocol_constants.h"
#include "wayland/toplevel_surface.h"
#include "x11/x11_common.h"
#include "x11/x11_display_backend.h"
#include "x11/x11_surface_platform.h"

#include <xcb/xcb_icccm.h>

#include <algorithm>

namespace {

  // _NET_WM_MOVERESIZE directions (EWMH).
  constexpr std::uint32_t kMoveResizeTopLeft = 0;
  constexpr std::uint32_t kMoveResizeTop = 1;
  constexpr std::uint32_t kMoveResizeTopRight = 2;
  constexpr std::uint32_t kMoveResizeRight = 3;
  constexpr std::uint32_t kMoveResizeBottomRight = 4;
  constexpr std::uint32_t kMoveResizeBottom = 5;
  constexpr std::uint32_t kMoveResizeBottomLeft = 6;
  constexpr std::uint32_t kMoveResizeLeft = 7;
  constexpr std::uint32_t kMoveResizeMove = 8;

  constexpr std::uint32_t kNetWmStateRemove = 0;
  constexpr std::uint32_t kNetWmStateAdd = 1;

  constexpr std::uint32_t kMwmHintsDecorations = 2;
  constexpr std::uint32_t kIconicState = 3;

  std::uint32_t resizeDirection(std::uint32_t edges) {
    switch (edges) {
    case XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT:
      return kMoveResizeTopLeft;
    case XDG_TOPLEVEL_RESIZE_EDGE_TOP:
      return kMoveResizeTop;
    case XDG_TOPLEVEL_RESIZE_EDGE_TOP_RIGHT:
      return kMoveResizeTopRight;
    case XDG_TOPLEVEL_RESIZE_EDGE_RIGHT:
      return kMoveResizeRight;
    case XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT:
      return kMoveResizeBottomRight;
    case XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM:
      return kMoveResizeBottom;
    case XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT:
      return kMoveResizeBottomLeft;
    case XDG_TOPLEVEL_RESIZE_EDGE_LEFT:
      return kMoveResizeLeft;
    default:
      return kMoveResizeMove;
    }
  }

  display::WindowResizeEdges resizeEdgeFlags(std::uint32_t direction) {
    switch (direction) {
    case kMoveResizeTopLeft:
      return {.left = true, .top = true};
    case kMoveResizeTop:
      return {.top = true};
    case kMoveResizeTopRight:
      return {.right = true, .top = true};
    case kMoveResizeRight:
      return {.right = true};
    case kMoveResizeBottomRight:
      return {.right = true, .bottom = true};
    case kMoveResizeBottom:
      return {.bottom = true};
    case kMoveResizeBottomLeft:
      return {.left = true, .bottom = true};
    case kMoveResizeLeft:
      return {.left = true};
    default:
      return {};
    }
  }

  bool queryPointerRoot(xcb_connection_t* connection, xcb_window_t root, std::int32_t& rootX, std::int32_t& rootY) {
    const xcb_query_pointer_cookie_t cookie = xcb_query_pointer(connection, root);
    xcb_query_pointer_reply_t* reply = xcb_query_pointer_reply(connection, cookie, nullptr);
    if (reply == nullptr) {
      return false;
    }
    rootX = reply->root_x;
    rootY = reply->root_y;
    free(reply);
    return true;
  }

  bool queryWindowGeometry(
      xcb_connection_t* connection, xcb_window_t window, xcb_window_t root, display::WindowGeometry& geometry
  ) {
    const xcb_get_geometry_cookie_t geometryCookie = xcb_get_geometry(connection, window);
    xcb_get_geometry_reply_t* geometryReply = xcb_get_geometry_reply(connection, geometryCookie, nullptr);
    if (geometryReply == nullptr) {
      return false;
    }
    const std::uint32_t width = geometryReply->width;
    const std::uint32_t height = geometryReply->height;
    free(geometryReply);
    const xcb_translate_coordinates_cookie_t translateCookie =
        xcb_translate_coordinates(connection, window, root, 0, 0);
    xcb_translate_coordinates_reply_t* translated =
        xcb_translate_coordinates_reply(connection, translateCookie, nullptr);
    if (translated == nullptr) {
      return false;
    }
    geometry = display::WindowGeometry{
        .x = static_cast<std::int32_t>(translated->dst_x),
        .y = static_cast<std::int32_t>(translated->dst_y),
        .width = width,
        .height = height,
    };
    free(translated);
    return true;
  }

} // namespace

X11ToplevelPlatform::X11ToplevelPlatform(ToplevelSurface& owner, X11DisplayBackend& backend)
    : m_owner(owner), m_backend(backend) {}

X11ToplevelPlatform::~X11ToplevelPlatform() { destroy(); }

display::RoleHandle X11ToplevelPlatform::create(const ToplevelSurfaceConfig& config) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr) {
    return nullptr;
  }
  auto* surfacePlatform = reinterpret_cast<X11SurfacePlatform*>(m_owner.surfaceHandle());
  if (surfacePlatform == nullptr) {
    return nullptr;
  }
  m_window = surfacePlatform->window();
  const X11Atoms& atoms = m_backend.atoms();

  if (!config.appId.empty()) {
    const std::string wmClass = config.appId + '\0' + config.appId + '\0';
    xcb_icccm_set_wm_class(
        connection, m_window, static_cast<std::uint32_t>(wmClass.size()), wmClass.c_str()
    );
  }
  setTitle(config.title);

  m_minWidth = config.minWidth;
  m_minHeight = config.minHeight;
  updateNormalHints();

  xcb_atom_t deleteWindow = atoms.wmDeleteWindow;
  xcb_icccm_set_wm_protocols(connection, m_window, atoms.wmProtocols, 1, &deleteWindow);
  xcb_change_property(
      connection, XCB_PROP_MODE_REPLACE, m_window, atoms.netWmWindowType, XCB_ATOM_ATOM, 32, 1,
      &atoms.netWmWindowTypeNormal
  );

  // _MOTIF_WM_HINTS: decorations = 0 → the app draws its own title bar (CSD).
  const std::uint32_t motifHints[] = {kMwmHintsDecorations, 0, 0, 0, 0};
  xcb_change_property(
      connection, XCB_PROP_MODE_REPLACE, m_window, atoms.motifWmHints, atoms.motifWmHints, 32, 5, motifHints
  );

  m_width = std::max<std::uint32_t>(1, config.width);
  m_height = std::max<std::uint32_t>(1, config.height);
  const std::uint32_t size[] = {m_width, m_height};
  xcb_configure_window(connection, m_window, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, size);

  m_backend.registerToplevel(m_window, this);
  xcb_map_window(connection, m_window);
  m_created = true;
  m_backend.registerRole(reinterpret_cast<display::RoleHandle>(this), m_window);

  // Guarantee a configured size even before the server's ConfigureNotify lands; the
  // queued frame work only drains once the facade marks the surface running.
  handleConfigure(m_width, m_height);
  m_backend.updateSurfaceOutput(m_window);

  return reinterpret_cast<display::RoleHandle>(this);
}

void X11ToplevelPlatform::destroy() {
  handleDragEnd();
  if (m_created) {
    m_backend.unregisterToplevel(m_window);
    m_backend.unregisterRole(reinterpret_cast<display::RoleHandle>(this));
    m_created = false;
  }
}

display::RoleHandle X11ToplevelPlatform::roleHandle() const noexcept {
  return m_created ? reinterpret_cast<display::RoleHandle>(const_cast<X11ToplevelPlatform*>(this)) : nullptr;
}

void X11ToplevelPlatform::setMinSize(std::uint32_t w, std::uint32_t h) {
  m_minWidth = w;
  m_minHeight = h;
  updateNormalHints();
}

void X11ToplevelPlatform::updateNormalHints() {
  if (m_window == 0) {
    return;
  }
  xcb_size_hints_t hints{};
  hints.flags = XCB_ICCCM_SIZE_HINT_P_MIN_SIZE | XCB_ICCCM_SIZE_HINT_BASE_SIZE;
  hints.min_width = static_cast<std::int32_t>(m_minWidth);
  hints.min_height = static_cast<std::int32_t>(m_minHeight);
  hints.base_width = static_cast<std::int32_t>(m_minWidth);
  hints.base_height = static_cast<std::int32_t>(m_minHeight);
  xcb_icccm_set_wm_normal_hints(m_backend.connection(), m_window, &hints);
}

void X11ToplevelPlatform::beginMoveResize(std::uint32_t direction) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  if (!m_backend.hasWindowManager()) {
    // No window manager owns _NET_WM_MOVERESIZE: handle the drag ourselves from
    // subsequent pointer motion events while the button's implicit grab is active.
    // A maximized/fullscreen window has no normal geometry to drag from.
    if (m_maximized || m_fullscreen) {
      return;
    }
    if (!m_dragActive) {
      beginManualDrag(direction);
    }
    return;
  }
  std::int32_t rootX = 0;
  std::int32_t rootY = 0;
  (void)queryPointerRoot(connection, m_backend.root(), rootX, rootY);
  // The implicit pointer grab created by the ButtonPress that started the move/resize
  // would make the WM's XGrabPointer fail with AlreadyGrabbed; release ours first.
  xcb_ungrab_pointer(connection, XCB_CURRENT_TIME);
  x11::sendClientMessage(
      connection, m_backend.root(), m_window, m_backend.atoms().netWmMoveresize,
      static_cast<std::uint32_t>(rootX), static_cast<std::uint32_t>(rootY), direction, 1, 1
  );
  xcb_flush(connection);
}

void X11ToplevelPlatform::beginManualDrag(std::uint32_t direction) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  std::int32_t rootX = 0;
  std::int32_t rootY = 0;
  display::WindowGeometry rect;
  if (!queryPointerRoot(connection, m_backend.root(), rootX, rootY)
      || !queryWindowGeometry(connection, m_window, m_backend.root(), rect)) {
    return;
  }
  m_dragActive = true;
  m_dragResize = direction != kMoveResizeMove;
  m_dragDirection = direction;
  m_dragStartRootX = rootX;
  m_dragStartRootY = rootY;
  m_dragStartRect = rect;
  m_dragLastRect = rect;
  m_dragHasLastRect = true;
  m_backend.setActiveDrag(this);
}

void X11ToplevelPlatform::configureGeometry(const display::WindowGeometry& geometry) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  const std::uint32_t width = std::max<std::uint32_t>(1, geometry.width);
  const std::uint32_t height = std::max<std::uint32_t>(1, geometry.height);
  const std::uint32_t values[] = {
      static_cast<std::uint32_t>(geometry.x),
      static_cast<std::uint32_t>(geometry.y),
      width,
      height,
  };
  xcb_configure_window(
      connection, m_window,
      XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values
  );
  xcb_flush(connection);
  m_width = width;
  m_height = height;
}

void X11ToplevelPlatform::handleDragMotion(std::int32_t rootX, std::int32_t rootY) {
  if (!m_dragActive) {
    return;
  }
  const std::int32_t dx = rootX - m_dragStartRootX;
  const std::int32_t dy = rootY - m_dragStartRootY;
  const display::WindowGeometry geometry = m_dragResize
      ? display::resizedWindowGeometry(
            m_dragStartRect, resizeEdgeFlags(m_dragDirection), dx, dy, m_minWidth, m_minHeight
        )
      : display::movedWindowGeometry(m_dragStartRect, dx, dy);
  if (m_dragHasLastRect && geometry == m_dragLastRect) {
    return;
  }
  m_dragLastRect = geometry;
  m_dragHasLastRect = true;
  configureGeometry(geometry);
}

void X11ToplevelPlatform::handleDragEnd() {
  if (!m_dragActive) {
    return;
  }
  m_dragActive = false;
  m_dragHasLastRect = false;
  if (m_backend.activeDrag() == this) {
    m_backend.setActiveDrag(nullptr);
  }
}

void X11ToplevelPlatform::beginMove(std::uint32_t /*serial*/) { beginMoveResize(kMoveResizeMove); }

void X11ToplevelPlatform::beginResize(std::uint32_t /*serial*/, std::uint32_t edges) {
  beginMoveResize(resizeDirection(edges));
}

void X11ToplevelPlatform::minimize() {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  x11::sendClientMessage(
      connection, m_backend.root(), m_window, m_backend.atoms().wmChangeState, kIconicState, 0, 0, 0, 0
  );
  xcb_flush(connection);
}

void X11ToplevelPlatform::sendNetWmState(std::uint32_t action, xcb_atom_t first, xcb_atom_t second) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  x11::sendClientMessage(
      connection, m_backend.root(), m_window, m_backend.atoms().netWmState, action, first, second, 1, 0
  );
  xcb_flush(connection);
}

void X11ToplevelPlatform::setNetWmStateProperty(bool maximized, bool fullscreen) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  const X11Atoms& atoms = m_backend.atoms();
  xcb_atom_t states[3];
  std::size_t count = 0;
  if (maximized) {
    states[count++] = atoms.netWmStateMaximizedVert;
    states[count++] = atoms.netWmStateMaximizedHorz;
  }
  if (fullscreen) {
    states[count++] = atoms.netWmStateFullscreen;
  }
  if (count == 0) {
    xcb_delete_property(connection, m_window, atoms.netWmState);
  } else {
    xcb_change_property(
        connection, XCB_PROP_MODE_REPLACE, m_window, atoms.netWmState, XCB_ATOM_ATOM, 32,
        static_cast<std::uint32_t>(count), states
    );
  }
  xcb_flush(connection);
}

void X11ToplevelPlatform::applyManagedState(bool maximized, bool fullscreen) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  const bool nowAny = maximized || fullscreen;
  if (!m_maximized && !m_fullscreen && nowAny) {
    display::WindowGeometry current;
    if (queryWindowGeometry(connection, m_window, m_backend.root(), current)) {
      m_normalRect = current;
      m_hasNormalRect = true;
    }
  }
  setNetWmStateProperty(maximized, fullscreen);
  display::WindowGeometry target;
  bool haveTarget = false;
  if (nowAny) {
    if (const xcb_screen_t* screen = m_backend.screen(); screen != nullptr) {
      target.x = 0;
      target.y = 0;
      target.width = screen->width_in_pixels;
      target.height = screen->height_in_pixels;
      haveTarget = true;
    }
  } else if (m_hasNormalRect) {
    target = m_normalRect;
    haveTarget = true;
  }
  if (haveTarget) {
    configureGeometry(target);
  }
  m_maximized = maximized;
  m_fullscreen = fullscreen;
  if (!nowAny) {
    m_hasNormalRect = false;
  }
  applyConfigure();
  m_backend.updateSurfaceOutput(m_window);
}

void X11ToplevelPlatform::setMaximized(bool on) {
  const X11Atoms& atoms = m_backend.atoms();
  if (m_backend.hasWindowManager()) {
    sendNetWmState(
        on ? kNetWmStateAdd : kNetWmStateRemove, atoms.netWmStateMaximizedVert, atoms.netWmStateMaximizedHorz
    );
    return;
  }
  refreshState();
  if (m_maximized == on) {
    return;
  }
  applyManagedState(on, m_fullscreen);
}

void X11ToplevelPlatform::setFullscreen(bool on) {
  if (m_backend.hasWindowManager()) {
    sendNetWmState(on ? kNetWmStateAdd : kNetWmStateRemove, m_backend.atoms().netWmStateFullscreen, XCB_ATOM_NONE);
    return;
  }
  refreshState();
  if (m_fullscreen == on) {
    return;
  }
  applyManagedState(m_maximized, on);
}

void X11ToplevelPlatform::setTitle(const std::string& title) {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  const X11Atoms& atoms = m_backend.atoms();
  xcb_change_property(
      connection, XCB_PROP_MODE_REPLACE, m_window, atoms.netWmName, atoms.utf8String, 8,
      static_cast<std::uint32_t>(title.size()), title.data()
  );
  xcb_icccm_set_wm_name(
      connection, m_window, XCB_ATOM_STRING, 8, static_cast<std::uint32_t>(title.size()), title.c_str()
  );
}

void X11ToplevelPlatform::showWindowMenu(std::uint32_t, std::int32_t, std::int32_t) {}

void X11ToplevelPlatform::commit() { xcb_flush(m_backend.connection()); }

void X11ToplevelPlatform::refreshState() {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_window == 0) {
    return;
  }
  const X11Atoms& atoms = m_backend.atoms();
  const xcb_get_property_cookie_t cookie =
      xcb_get_property(connection, 0, m_window, atoms.netWmState, XCB_ATOM_ATOM, 0, 64);
  xcb_get_property_reply_t* reply = xcb_get_property_reply(connection, cookie, nullptr);
  if (reply == nullptr) {
    return;
  }
  bool maximizedVert = false;
  bool maximizedHorz = false;
  bool fullscreen = false;
  const auto* value = static_cast<const xcb_atom_t*>(xcb_get_property_value(reply));
  const int length = xcb_get_property_value_length(reply) / static_cast<int>(sizeof(xcb_atom_t));
  for (int i = 0; i < length; ++i) {
    if (value[i] == atoms.netWmStateMaximizedVert) {
      maximizedVert = true;
    } else if (value[i] == atoms.netWmStateMaximizedHorz) {
      maximizedHorz = true;
    } else if (value[i] == atoms.netWmStateFullscreen) {
      fullscreen = true;
    }
  }
  free(reply);
  m_maximized = maximizedVert && maximizedHorz;
  m_fullscreen = fullscreen;
}

void X11ToplevelPlatform::handleConfigure(std::uint32_t width, std::uint32_t height) {
  m_width = std::max<std::uint32_t>(1, width);
  m_height = std::max<std::uint32_t>(1, height);
  refreshState();
  applyConfigure();
}

void X11ToplevelPlatform::handleStateChange() {
  refreshState();
  applyConfigure();
}

void X11ToplevelPlatform::handleFocus(bool entered) {
  if (m_activated == entered) {
    return;
  }
  m_activated = entered;
  applyConfigure();
}

void X11ToplevelPlatform::handleClose() { m_owner.close(); }

void X11ToplevelPlatform::applyConfigure() {
  m_owner.setPendingToplevelConfigure(
      static_cast<std::int32_t>(m_width), static_cast<std::int32_t>(m_height), m_maximized, m_fullscreen,
      m_activated, false
  );
  m_owner.applyRoleConfigure();
}

