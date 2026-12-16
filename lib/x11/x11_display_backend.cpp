#include "x11/x11_display_backend.h"

#include "core/log.h"
#include "display/display_connection.h"
#include "wayland/popup_surface.h"
#include "wayland/surface.h"
#include "wayland/toplevel_surface.h"
#include "x11/x11_common.h"
#include "x11/x11_popup.h"
#include "x11/x11_seat_platform.h"
#include "x11/x11_surface_platform.h"
#include "x11/x11_toplevel.h"

#include <xcb/randr.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <poll.h>
#include <ranges>
#include <stdexcept>
#include <utility>

void X11Atoms::intern(xcb_connection_t* connection) {
  struct Entry {
    const char* name;
    xcb_atom_t* target;
  };
  const Entry entries[] = {
      {"UTF8_STRING", &utf8String},
      {"WM_PROTOCOLS", &wmProtocols},
      {"WM_DELETE_WINDOW", &wmDeleteWindow},
      {"WM_NAME", &wmName},
      {"WM_CLASS", &wmClass},
      {"WM_NORMAL_HINTS", &wmNormalHints},
      {"WM_TRANSIENT_FOR", &wmTransientFor},
      {"WM_CHANGE_STATE", &wmChangeState},
      {"WM_STATE", &wmState},
      {"_NET_WM_NAME", &netWmName},
      {"_NET_WM_STATE", &netWmState},
      {"_NET_WM_STATE_MAXIMIZED_VERT", &netWmStateMaximizedVert},
      {"_NET_WM_STATE_MAXIMIZED_HORZ", &netWmStateMaximizedHorz},
      {"_NET_WM_STATE_FULLSCREEN", &netWmStateFullscreen},
      {"_NET_WM_STATE_MODAL", &netWmStateModal},
      {"_NET_WM_STATE_HIDDEN", &netWmStateHidden},
      {"_NET_ACTIVE_WINDOW", &netActiveWindow},
      {"_NET_WM_MOVERESIZE", &netWmMoveresize},
      {"_NET_WM_WINDOW_TYPE", &netWmWindowType},
      {"_NET_WM_WINDOW_TYPE_NORMAL", &netWmWindowTypeNormal},
      {"_NET_WM_WINDOW_TYPE_DIALOG", &netWmWindowTypeDialog},
      {"_NET_SUPPORTING_WM_CHECK", &netSupportingWmCheck},
      {"_NET_WM_PID", &netWmPid},
      {"_MOTIF_WM_HINTS", &motifWmHints},
      {"CLIPBOARD", &clipboard},
      {"PRIMARY", &primary},
      {"TARGETS", &targets},
      {"MULTIPLE", &multiple},
      {"INCR", &incr},
  };
  std::vector<xcb_intern_atom_cookie_t> cookies;
  cookies.reserve(std::size(entries));
  for (const Entry& entry : entries) {
    cookies.push_back(xcb_intern_atom(connection, 0, static_cast<std::uint16_t>(std::strlen(entry.name)), entry.name));
  }
  for (std::size_t i = 0; i < std::size(entries); ++i) {
    xcb_intern_atom_reply_t* reply = xcb_intern_atom_reply(connection, cookies[i], nullptr);
    if (reply != nullptr) {
      *entries[i].target = reply->atom;
      free(reply);
    }
  }
}

namespace {

  constexpr Logger kLog("x11");

  std::string atomName(xcb_connection_t* connection, xcb_atom_t atom) {
    if (atom == XCB_ATOM_NONE) {
      return {};
    }
    const xcb_get_atom_name_cookie_t cookie = xcb_get_atom_name(connection, atom);
    xcb_get_atom_name_reply_t* reply = xcb_get_atom_name_reply(connection, cookie, nullptr);
    if (reply == nullptr) {
      return {};
    }
    std::string name(xcb_get_atom_name_name(reply), static_cast<std::size_t>(xcb_get_atom_name_name_length(reply)));
    free(reply);
    return name;
  }

} // namespace

X11DisplayBackend::X11DisplayBackend(WaylandConnection& facade)
    : m_facade(facade), m_seatHandler(std::make_unique<X11SeatPlatform>(*this)) {
  m_seatHandler.setKeyboardFocusCallback([this](display::SurfaceHandle surface, bool entered) {
    if (m_keyboardFocusCallback) {
      m_keyboardFocusCallback(surface, entered);
    }
  });
}

X11DisplayBackend::~X11DisplayBackend() { cleanup(); }

bool X11DisplayBackend::connect() {
  if (m_connection != nullptr) {
    return true;
  }
  m_connection = xcb_connect(nullptr, nullptr);
  if (m_connection == nullptr || xcb_connection_has_error(m_connection) != 0) {
    const std::string display = std::getenv("DISPLAY") != nullptr ? std::getenv("DISPLAY") : "";
    cleanup();
    throw std::runtime_error(std::format("failed to connect to the X11 display (DISPLAY=\"{}\")", display));
  }

  const xcb_setup_t* setup = xcb_get_setup(m_connection);
  xcb_screen_iterator_t iterator = xcb_setup_roots_iterator(setup);
  if (iterator.rem == 0) {
    cleanup();
    throw std::runtime_error("X11 connection has no screens");
  }
  m_screen = iterator.data;
  m_root = m_screen->root;

  m_atoms.intern(m_connection);

  const xcb_query_extension_reply_t* randr = xcb_get_extension_data(m_connection, &xcb_randr_id);
  if (randr != nullptr && randr->present != 0) {
    m_randrBaseEvent = randr->first_event;
    xcb_randr_query_version(m_connection, 1, 5);
    xcb_randr_select_input(m_connection, m_root, XCB_RANDR_NOTIFY_MASK_SCREEN_CHANGE);
  }
  refreshOutputs();

  if (m_x11Seat != nullptr) {
    m_x11Seat->setup();
  }

  xcb_flush(m_connection);
  kLog.info("connected X11 display root=0x{:x} outputs={} screen={}x{}", m_root, m_outputs.size(), m_screen->width_in_pixels, m_screen->height_in_pixels);
  return true;
}

bool X11DisplayBackend::connectUntil(
    std::chrono::steady_clock::time_point, WaylandConnection*, std::string& error
) {
  error = "X11 does not support sibling connections";
  return isConnected();
}

bool X11DisplayBackend::isConnected() const noexcept {
  return m_connection != nullptr && xcb_connection_has_error(m_connection) == 0;
}

std::string X11DisplayBackend::describeDisplayError(int operationErrno) const {
  if (m_connection == nullptr) {
    return "xcb_connection=null";
  }
  const int error = xcb_connection_has_error(m_connection);
  std::string detail = std::format("xcb_connection_error={}", error);
  if (operationErrno != 0) {
    detail += std::format(", operation_errno={} ({})", operationErrno, std::strerror(operationErrno));
  }
  return detail;
}

void X11DisplayBackend::cleanup() {
  m_facade.releaseExtensions();
  if (m_connection == nullptr) {
    return;
  }
  m_seatHandler.cleanup();
  m_grabStack.clear();
  m_activeDrag = nullptr;
  m_roleWindows.clear();
  m_windows.clear();
  m_toplevels.clear();
  m_surfaceOutputMap.clear();
  m_surfaceOutputs.clear();
  m_outputs.clear();
  m_outputHandleByName.clear();
  m_outputIdentities.clear();
  xcb_disconnect(m_connection);
  m_connection = nullptr;
  m_screen = nullptr;
  m_root = 0;
  m_x11Seat = nullptr;
}

int X11DisplayBackend::displayFd() const noexcept {
  return m_connection != nullptr ? xcb_get_file_descriptor(m_connection) : -1;
}

int X11DisplayBackend::drainEvents() {
  if (m_connection == nullptr) {
    return -1;
  }
  while (xcb_generic_event_t* event = xcb_poll_for_event(m_connection)) {
    routeEvent(event);
    free(event);
  }
  return xcb_connection_has_error(m_connection) != 0 ? -1 : 0;
}

int X11DisplayBackend::dispatchPending() { return drainEvents(); }

int X11DisplayBackend::prepareRead() { return 0; }

int X11DisplayBackend::flush() {
  if (m_connection == nullptr) {
    return -1;
  }
  const int result = xcb_flush(m_connection);
  return result == 0 || xcb_connection_has_error(m_connection) != 0 ? -1 : 0;
}

int X11DisplayBackend::roundtrip() {
  if (m_connection == nullptr) {
    return -1;
  }
  xcb_flush(m_connection);
  // Drain what is queued, then briefly poll so the server/WM ConfigureNotify for a
  // freshly mapped window lands before the caller proceeds.
  for (int i = 0; i < 12; ++i) {
    if (drainEvents() < 0) {
      return -1;
    }
    pollfd fd{.fd = xcb_get_file_descriptor(m_connection), .events = POLLIN, .revents = 0};
    const int ready = ::poll(&fd, 1, 5);
    if (ready <= 0) {
      break;
    }
  }
  return drainEvents();
}

int X11DisplayBackend::readEvents() { return drainEvents(); }

void X11DisplayBackend::cancelRead() noexcept {}

X11SurfacePlatform* X11DisplayBackend::findSurface(xcb_window_t window) const {
  const auto it = m_windows.find(window);
  return it != m_windows.end() ? it->second : nullptr;
}

void X11DisplayBackend::routeEvent(xcb_generic_event_t* event) {
  const std::uint8_t type = event->response_type & 0x7f;

  if (m_randrBaseEvent != 0 && type == m_randrBaseEvent + XCB_RANDR_SCREEN_CHANGE_NOTIFY) {
    refreshOutputs();
    return;
  }

  switch (type) {
  case XCB_CONFIGURE_NOTIFY: {
    const auto* e = reinterpret_cast<const xcb_configure_notify_event_t*>(event);
    const auto it = m_toplevels.find(e->window);
    if (it != m_toplevels.end()) {
      it->second->handleConfigure(e->width, e->height);
      updateSurfaceOutput(e->window);
    }
    break;
  }
  case XCB_EXPOSE: {
    const auto* e = reinterpret_cast<const xcb_expose_event_t*>(event);
    if (e->count == 0) {
      if (auto* surface = findSurface(e->window); surface != nullptr) {
        surface->owner().requestRedraw();
      }
    }
    break;
  }
  case XCB_CLIENT_MESSAGE: {
    const auto* e = reinterpret_cast<const xcb_client_message_event_t*>(event);
    if (e->type == m_atoms.wmProtocols && e->data.data32[0] == m_atoms.wmDeleteWindow) {
      const auto it = m_toplevels.find(e->window);
      if (it != m_toplevels.end()) {
        it->second->handleClose();
      }
    }
    break;
  }
  case XCB_BUTTON_PRESS:
  case XCB_BUTTON_RELEASE:
  case XCB_MOTION_NOTIFY: {
    const auto* e = reinterpret_cast<const xcb_button_press_event_t*>(event);
    const bool isButton = type != XCB_MOTION_NOTIFY;
    if (X11ToplevelPlatform* drag = m_activeDrag; drag != nullptr
        && (type == XCB_MOTION_NOTIFY || type == XCB_BUTTON_RELEASE)) {
      drag->handleDragMotion(e->root_x, e->root_y);
      if (type == XCB_BUTTON_RELEASE) {
        drag->handleDragEnd();
      }
    }
    display::SurfaceHandle target = nullptr;
    std::int16_t localX = e->event_x;
    std::int16_t localY = e->event_y;
    if (hasGrab()) {
      // owner_events=False delivers every pointer event to the grab window; route it to
      // the popup when inside, else to the popup's parent (xdg grab semantics).
      const GrabRoute route = routeGrabPointer(e->root_x, e->root_y);
      target = route.surface;
      localX = route.x;
      localY = route.y;
      if (type == XCB_BUTTON_PRESS && route.outside) {
        topGrab()->handleOutsidePress();
      }
    } else if (auto* surface = findSurface(e->event); surface != nullptr) {
      target = surface->surfaceHandle();
    }
    if (target != nullptr && m_x11Seat != nullptr) {
      xcb_button_press_event_t adjusted = *e;
      adjusted.event_x = localX;
      adjusted.event_y = localY;
      if (isButton) {
        m_x11Seat->handleButton(&adjusted, target);
      } else {
        m_x11Seat->handleMotion(reinterpret_cast<const xcb_motion_notify_event_t*>(&adjusted), target);
      }
    }
    break;
  }
  case XCB_ENTER_NOTIFY:
  case XCB_LEAVE_NOTIFY: {
    const auto* e = reinterpret_cast<const xcb_enter_notify_event_t*>(event);
    const bool isEnter = type == XCB_ENTER_NOTIFY;
    // Grab start/end crossings arrive with mode NotifyGrab; accept those while grabbing.
    const bool modeOk = e->mode == XCB_NOTIFY_MODE_NORMAL || (hasGrab() && e->mode == XCB_NOTIFY_MODE_GRAB);
    if (!modeOk || (!isEnter && e->detail == XCB_NOTIFY_DETAIL_INFERIOR)) {
      break;
    }
    display::SurfaceHandle target = nullptr;
    std::int16_t localX = e->event_x;
    std::int16_t localY = e->event_y;
    if (hasGrab()) {
      const GrabRoute route = routeGrabPointer(e->root_x, e->root_y);
      target = route.surface;
      localX = route.x;
      localY = route.y;
    } else if (auto* surface = findSurface(e->event); surface != nullptr) {
      target = surface->surfaceHandle();
    }
    if (target != nullptr && m_x11Seat != nullptr) {
      xcb_enter_notify_event_t adjusted = *e;
      adjusted.event_x = localX;
      adjusted.event_y = localY;
      if (isEnter) {
        m_x11Seat->handleEnter(&adjusted, target);
      } else {
        m_x11Seat->handleLeave(reinterpret_cast<const xcb_leave_notify_event_t*>(&adjusted), target);
      }
    }
    break;
  }
  case XCB_KEY_PRESS:
  case XCB_KEY_RELEASE: {
    const auto* e = reinterpret_cast<const xcb_key_press_event_t*>(event);
    // Escape (keycode 9) dismisses the grabbing popup. The app handles Escape too and
    // dismiss() fires its callback once, so forwarding the key as well is safe.
    if (type == XCB_KEY_PRESS && e->detail == 9 && hasGrab()) {
      topGrab()->handleDismissKey();
    }
    if (m_x11Seat != nullptr) {
      m_x11Seat->handleKey(e);
    }
    break;
  }
  case XCB_FOCUS_IN: {
    const auto* e = reinterpret_cast<const xcb_focus_in_event_t*>(event);
    if ((e->mode == XCB_NOTIFY_MODE_NORMAL || e->mode == XCB_NOTIFY_MODE_WHILE_GRABBED)
        && e->detail != XCB_NOTIFY_DETAIL_INFERIOR) {
      m_focusedWindow = e->event;
      if (auto* surface = findSurface(e->event); surface != nullptr && m_x11Seat != nullptr) {
        m_x11Seat->handleFocus(surface->surfaceHandle(), true);
      }
      const auto it = m_toplevels.find(e->event);
      if (it != m_toplevels.end()) {
        it->second->handleFocus(true);
      }
    }
    break;
  }
  case XCB_FOCUS_OUT: {
    const auto* e = reinterpret_cast<const xcb_focus_out_event_t*>(event);
    if ((e->mode == XCB_NOTIFY_MODE_NORMAL || e->mode == XCB_NOTIFY_MODE_WHILE_GRABBED)
        && e->detail != XCB_NOTIFY_DETAIL_INFERIOR) {
      if (m_focusedWindow == e->event) {
        m_focusedWindow = 0;
      }
      if (auto* surface = findSurface(e->event); surface != nullptr && m_x11Seat != nullptr) {
        m_x11Seat->handleFocus(surface->surfaceHandle(), false);
      }
      const auto it = m_toplevels.find(e->event);
      if (it != m_toplevels.end()) {
        it->second->handleFocus(false);
      }
    }
    break;
  }
  case XCB_MAPPING_NOTIFY: {
    const auto* e = reinterpret_cast<const xcb_mapping_notify_event_t*>(event);
    if ((e->request == XCB_MAPPING_KEYBOARD || e->request == XCB_MAPPING_MODIFIER) && m_x11Seat != nullptr) {
      m_x11Seat->refreshKeymap();
    }
    break;
  }
  case XCB_PROPERTY_NOTIFY: {
    const auto* e = reinterpret_cast<const xcb_property_notify_event_t*>(event);
    if (e->atom == m_atoms.netWmState) {
      const auto it = m_toplevels.find(e->window);
      if (it != m_toplevels.end()) {
        it->second->handleStateChange();
      }
    }
    break;
  }
  case XCB_DESTROY_NOTIFY: {
    const auto* e = reinterpret_cast<const xcb_destroy_notify_event_t*>(event);
    unregisterWindow(e->window);
    unregisterToplevel(e->window);
    break;
  }
  default:
    // Selection events live on the clipboard's private connection; Map/Unmap/Reparent ignored.
    break;
  }
}

void X11DisplayBackend::registerWindow(xcb_window_t window, X11SurfacePlatform* platform) {
  m_windows[window] = platform;
}

void X11DisplayBackend::unregisterWindow(xcb_window_t window) { m_windows.erase(window); }

void X11DisplayBackend::registerToplevel(xcb_window_t window, X11ToplevelPlatform* platform) {
  m_toplevels[window] = platform;
}

void X11DisplayBackend::unregisterToplevel(xcb_window_t window) {
  const auto it = m_toplevels.find(window);
  if (it != m_toplevels.end()) {
    if (m_activeDrag == it->second) {
      m_activeDrag = nullptr;
    }
    m_toplevels.erase(it);
  }
}

bool X11DisplayBackend::hasWindowManager() const noexcept {
  if (m_connection == nullptr || m_root == 0) {
    return false;
  }
  const xcb_get_property_cookie_t cookie = xcb_get_property(
      m_connection, 0, m_root, m_atoms.netSupportingWmCheck, XCB_ATOM_WINDOW, 0, 1
  );
  xcb_get_property_reply_t* reply = xcb_get_property_reply(m_connection, cookie, nullptr);
  if (reply == nullptr) {
    return false;
  }
  bool present = reply->type == XCB_ATOM_WINDOW && reply->format == 32
      && xcb_get_property_value_length(reply) >= static_cast<int>(sizeof(xcb_window_t));
  xcb_window_t managerWindow = 0;
  if (present) {
    managerWindow = *static_cast<const xcb_window_t*>(xcb_get_property_value(reply));
    present = managerWindow != 0;
  }
  free(reply);
  if (!present) {
    return false;
  }
  const xcb_get_window_attributes_cookie_t attributesCookie = xcb_get_window_attributes(m_connection, managerWindow);
  xcb_get_window_attributes_reply_t* attributes =
      xcb_get_window_attributes_reply(m_connection, attributesCookie, nullptr);
  if (attributes == nullptr) {
    return false;
  }
  free(attributes);
  return true;
}

void X11DisplayBackend::registerRole(display::RoleHandle role, xcb_window_t window) {
  if (role != nullptr) {
    m_roleWindows[role] = window;
  }
}

void X11DisplayBackend::unregisterRole(display::RoleHandle role) { m_roleWindows.erase(role); }

xcb_window_t X11DisplayBackend::windowForRole(display::RoleHandle role) const {
  const auto it = m_roleWindows.find(role);
  return it != m_roleWindows.end() ? it->second : 0;
}

display::SurfaceHandle X11DisplayBackend::surfaceForWindow(xcb_window_t window) const {
  auto* surface = findSurface(window);
  return surface != nullptr ? surface->surfaceHandle() : nullptr;
}

void X11DisplayBackend::grabTop() {
  xcb_connection_t* connection = m_connection;
  X11PopupPlatform* top = topGrab();
  if (connection == nullptr || top == nullptr || top->window() == 0) {
    return;
  }
  const std::uint32_t pointerMask = XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE
      | XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_ENTER_WINDOW | XCB_EVENT_MASK_LEAVE_WINDOW;
  const xcb_grab_pointer_cookie_t pointerCookie = xcb_grab_pointer(
      connection, 0, top->window(), pointerMask, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, XCB_NONE, XCB_NONE,
      XCB_CURRENT_TIME
  );
  xcb_grab_pointer_reply_t* pointerReply = xcb_grab_pointer_reply(connection, pointerCookie, nullptr);
  if (pointerReply != nullptr) {
    if (pointerReply->status != XCB_GRAB_STATUS_SUCCESS) {
      kLog.warn("popup: pointer grab failed (status {})", pointerReply->status);
    }
    free(pointerReply);
  }
  const xcb_grab_keyboard_cookie_t keyboardCookie =
      xcb_grab_keyboard(connection, 0, top->window(), XCB_CURRENT_TIME, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
  xcb_grab_keyboard_reply_t* keyboardReply = xcb_grab_keyboard_reply(connection, keyboardCookie, nullptr);
  if (keyboardReply != nullptr) {
    if (keyboardReply->status != XCB_GRAB_STATUS_SUCCESS) {
      kLog.warn("popup: keyboard grab failed (status {})", keyboardReply->status);
    }
    free(keyboardReply);
  }
}

void X11DisplayBackend::releaseGrab() {
  if (m_connection == nullptr) {
    return;
  }
  xcb_ungrab_pointer(m_connection, XCB_CURRENT_TIME);
  xcb_ungrab_keyboard(m_connection, XCB_CURRENT_TIME);
}

void X11DisplayBackend::pushGrab(X11PopupPlatform* popup) {
  if (popup == nullptr) {
    return;
  }
  m_grabStack.push_back(popup);
  // A new grab replaces the previous one (X11 grabs are exclusive per client).
  grabTop();
}

void X11DisplayBackend::removeGrab(X11PopupPlatform* popup) {
  const auto it = std::ranges::find(m_grabStack, popup);
  if (it == m_grabStack.end()) {
    return;
  }
  const bool wasTop = std::next(it) == m_grabStack.end();
  m_grabStack.erase(it);
  if (m_grabStack.empty()) {
    releaseGrab();
  } else if (wasTop) {
    grabTop();
  }
}

X11DisplayBackend::GrabRoute X11DisplayBackend::routeGrabPointer(std::int32_t rootX, std::int32_t rootY) const {
  GrabRoute route;
  X11PopupPlatform* top = topGrab();
  if (top == nullptr) {
    return route;
  }
  const std::int32_t width = static_cast<std::int32_t>(top->width());
  const std::int32_t height = static_cast<std::int32_t>(top->height());
  if (rootX >= top->absX() && rootX < top->absX() + width && rootY >= top->absY() && rootY < top->absY() + height) {
    route.surface = top->surfaceHandle();
    route.x = static_cast<std::int16_t>(rootX - top->absX());
    route.y = static_cast<std::int16_t>(rootY - top->absY());
    route.outside = false;
  } else {
    route.surface = top->parentSurface();
    route.x = static_cast<std::int16_t>(rootX - top->parentAbsX());
    route.y = static_cast<std::int16_t>(rootY - top->parentAbsY());
    route.outside = true;
  }
  return route;
}

display::OutputHandle X11DisplayBackend::outputHandleForName(const std::string& name) {
  const auto it = m_outputHandleByName.find(name);
  if (it != m_outputHandleByName.end()) {
    return it->second;
  }
  auto identity = std::make_unique<OutputIdentity>();
  const auto handle = reinterpret_cast<display::OutputHandle>(identity.get());
  m_outputIdentities.push_back(std::move(identity));
  m_outputHandleByName.emplace(name, handle);
  return handle;
}

void X11DisplayBackend::refreshOutputs() {
  std::vector<WaylandOutput> next;
  bool usedMonitors = false;

  if (m_randrBaseEvent != 0) {
    const xcb_randr_get_monitors_cookie_t cookie = xcb_randr_get_monitors(m_connection, m_root, 1);
    xcb_randr_get_monitors_reply_t* reply = xcb_randr_get_monitors_reply(m_connection, cookie, nullptr);
    if (reply != nullptr) {
      xcb_randr_monitor_info_iterator_t iterator = xcb_randr_get_monitors_monitors_iterator(reply);
      for (; iterator.rem != 0; xcb_randr_monitor_info_next(&iterator)) {
        const xcb_randr_monitor_info_t* monitor = iterator.data;
        std::string name = atomName(m_connection, monitor->name);
        if (name.empty()) {
          name = std::format("monitor-{}", static_cast<int>(next.size()));
        }
        WaylandOutput out;
        out.name = static_cast<std::uint32_t>(next.size() + 1);
        out.interfaceName = "wl_output";
        out.connectorName = name;
        out.description = name;
        out.version = 4;
        out.output = outputHandleForName(name);
        out.scale = 1;
        out.width = monitor->width;
        out.height = monitor->height;
        out.logicalWidth = monitor->width;
        out.logicalHeight = monitor->height;
        out.logicalX = monitor->x;
        out.logicalY = monitor->y;
        out.transform = 0;
        out.done = true;
        out.configuredScaleNumerator = 120;
        next.push_back(std::move(out));
      }
      usedMonitors = !next.empty();
      free(reply);
    }
  }

  if (!usedMonitors) {
    WaylandOutput out;
    out.name = 1;
    out.interfaceName = "wl_output";
    out.connectorName = "X11-screen-0";
    out.description = "X11 screen 0";
    out.version = 4;
    out.output = outputHandleForName(out.connectorName);
    out.scale = 1;
    out.width = m_screen->width_in_pixels;
    out.height = m_screen->height_in_pixels;
    out.logicalWidth = out.width;
    out.logicalHeight = out.height;
    out.done = true;
    out.configuredScaleNumerator = 120;
    next.push_back(std::move(out));
  }

  std::vector<std::string> oldNames;
  oldNames.reserve(m_outputs.size());
  for (const auto& out : m_outputs) {
    oldNames.push_back(out.connectorName);
  }
  m_outputs = std::move(next);

  bool changed = false;
  for (const auto& out : m_outputs) {
    if (!std::ranges::contains(oldNames, out.connectorName)) {
      changed = true;
      if (m_outputAddedCallback) {
        m_outputAddedCallback(out.output);
      }
    }
  }
  for (const auto& name : oldNames) {
    const bool stillPresent = std::ranges::any_of(m_outputs, [&name](const WaylandOutput& out) {
      return out.connectorName == name;
    });
    if (!stillPresent) {
      changed = true;
      if (m_outputRemovedCallback) {
        m_outputRemovedCallback(m_outputHandleByName[name]);
      }
    }
  }
  if (changed && m_outputChangeCallback) {
    m_outputChangeCallback();
  }
}

display::OutputHandle X11DisplayBackend::outputAtWindowCenter(xcb_window_t window) const {
  if (m_outputs.empty()) {
    return nullptr;
  }
  xcb_get_geometry_cookie_t cookie = xcb_get_geometry(m_connection, window);
  xcb_get_geometry_reply_t* reply = xcb_get_geometry_reply(m_connection, cookie, nullptr);
  std::int32_t centerX = 0;
  std::int32_t centerY = 0;
  if (reply != nullptr) {
    // Translate the window center to root coordinates.
    const xcb_translate_coordinates_cookie_t translate = xcb_translate_coordinates(
        m_connection, window, m_root, static_cast<std::int16_t>(reply->width / 2),
        static_cast<std::int16_t>(reply->height / 2)
    );
    xcb_translate_coordinates_reply_t* translated = xcb_translate_coordinates_reply(m_connection, translate, nullptr);
    if (translated != nullptr) {
      centerX = translated->dst_x;
      centerY = translated->dst_y;
      free(translated);
    }
    free(reply);
  }
  for (const auto& out : m_outputs) {
    if (centerX >= out.logicalX && centerX < out.logicalX + out.logicalWidth && centerY >= out.logicalY
        && centerY < out.logicalY + out.logicalHeight) {
      return out.output;
    }
  }
  return m_outputs.front().output;
}

void X11DisplayBackend::updateSurfaceOutput(xcb_window_t window) {
  auto* surface = findSurface(window);
  if (surface == nullptr) {
    return;
  }
  const display::SurfaceHandle handle = surface->surfaceHandle();
  const display::OutputHandle output = outputAtWindowCenter(window);
  if (output == nullptr) {
    return;
  }
  const auto it = m_surfaceOutputMap.find(handle);
  if (it != m_surfaceOutputMap.end() && it->second == output) {
    return;
  }
  registerSurfaceOutput(handle, output);
  surface->owner().onSurfaceOutputEnter(handle, output);
}

const std::vector<WaylandOutput>& X11DisplayBackend::outputs() const noexcept { return m_outputs; }

WaylandOutput* X11DisplayBackend::findOutputByWl(display::OutputHandle wlOutput) {
  for (auto& out : m_outputs) {
    if (out.output == wlOutput) {
      return &out;
    }
  }
  return nullptr;
}

const WaylandOutput* X11DisplayBackend::findOutputByWl(display::OutputHandle wlOutput) const {
  for (const auto& out : m_outputs) {
    if (out.output == wlOutput) {
      return &out;
    }
  }
  return nullptr;
}

WaylandOutput* X11DisplayBackend::findOutputByXdg(zxdg_output_v1*) { return nullptr; }

display::OutputHandle X11DisplayBackend::outputForSurface(display::SurfaceHandle surface) const noexcept {
  const auto it = m_surfaceOutputMap.find(surface);
  return it != m_surfaceOutputMap.end() ? it->second : nullptr;
}

display::OutputHandle X11DisplayBackend::lastPointerOutput() const noexcept { return m_lastPointerOutput; }

bool X11DisplayBackend::hasFreshPointerOutput(std::chrono::milliseconds maxAge) const noexcept {
  if (m_lastPointerOutput == nullptr || m_lastPointerOutputAt.time_since_epoch().count() == 0) {
    return false;
  }
  return std::chrono::steady_clock::now() - m_lastPointerOutputAt <= maxAge;
}

bool X11DisplayBackend::recomputeConfiguredScale(WaylandOutput& out) {
  if (out.configuredScaleNumerator == 120) {
    return false;
  }
  out.configuredScaleNumerator = 120;
  return true;
}

void X11DisplayBackend::applyOutputMetadata() {}

void X11DisplayBackend::setOutputMetadataSource(std::function<std::span<const WaylandOutputMetadata>()> source) {
  m_outputMetadataSource = std::move(source);
}

void X11DisplayBackend::setOutputChangeCallback(std::function<void()> callback) {
  m_outputChangeCallback = std::move(callback);
}

void X11DisplayBackend::setOutputLifecycleCallbacks(
    std::function<void(display::OutputHandle)> added, std::function<void(display::OutputHandle)> removed
) {
  m_outputAddedCallback = std::move(added);
  m_outputRemovedCallback = std::move(removed);
}

void X11DisplayBackend::notifyOutputReady(display::OutputHandle output) {
  if (output != nullptr && m_outputChangeCallback) {
    m_outputChangeCallback();
  }
}

void X11DisplayBackend::registerSurfaceOutput(display::SurfaceHandle surface, display::OutputHandle output) {
  if (surface == nullptr || output == nullptr) {
    return;
  }
  m_surfaceOutputMap[surface] = output;
}

void X11DisplayBackend::notifySurfaceOutputEnter(display::SurfaceHandle surface, display::OutputHandle output) {
  if (surface == nullptr || output == nullptr) {
    return;
  }
  auto& outputs = m_surfaceOutputs[surface];
  if (!std::ranges::contains(outputs, output)) {
    outputs.push_back(output);
  }
  m_surfaceOutputMap[surface] = output;
}

void X11DisplayBackend::notifySurfaceOutputLeave(display::SurfaceHandle surface, display::OutputHandle output) {
  if (surface == nullptr || output == nullptr) {
    return;
  }
  const auto it = m_surfaceOutputs.find(surface);
  if (it != m_surfaceOutputs.end()) {
    auto& outputs = it->second;
    std::erase(outputs, output);
    if (outputs.empty()) {
      m_surfaceOutputs.erase(it);
    }
  }
  const auto current = m_surfaceOutputMap.find(surface);
  if (current != m_surfaceOutputMap.end() && current->second == output) {
    m_surfaceOutputMap.erase(current);
  }
}

void X11DisplayBackend::unregisterSurface(display::SurfaceHandle surface) {
  if (surface == nullptr) {
    return;
  }
  m_seatHandler.forgetSurface(surface);
  m_surfaceOutputMap.erase(surface);
  m_surfaceOutputs.erase(surface);
}

void X11DisplayBackend::setPointerEventCallback(Seat::PointerEventCallback callback) {
  m_pointerEventCallback = std::move(callback);
  m_seatHandler.setPointerEventCallback([this](const PointerEvent& event) {
    const auto it = m_surfaceOutputMap.find(event.surface);
    if (it != m_surfaceOutputMap.end() && it->second != nullptr) {
      m_lastPointerOutput = it->second;
      m_lastPointerOutputAt = std::chrono::steady_clock::now();
    }
    if (m_pointerEventCallback) {
      m_pointerEventCallback(event);
    }
  });
}

void X11DisplayBackend::setKeyboardEventCallback(Seat::KeyboardEventCallback callback) {
  m_seatHandler.setKeyboardEventCallback(std::move(callback));
}

void X11DisplayBackend::setKeyboardFocusCallback(Seat::KeyboardFocusCallback callback) {
  m_keyboardFocusCallback = std::move(callback);
}

void X11DisplayBackend::setKeyboardModifiersCallback(Seat::KeyboardModifiersCallback callback) {
  m_seatHandler.setKeyboardModifiersCallback(std::move(callback));
}

void X11DisplayBackend::setLockKeysChangeCallback(Seat::LockKeysChangeCallback callback) {
  m_seatHandler.setLockKeysChangeCallback(std::move(callback));
}

void X11DisplayBackend::setKeyboardLayoutChangeCallback(Seat::KeyboardLayoutChangeCallback callback) {
  m_seatHandler.setKeyboardLayoutChangeCallback(std::move(callback));
}

void X11DisplayBackend::setCursorShape(std::uint32_t serial, std::uint32_t shape) {
  m_seatHandler.setCursorShape(serial, shape);
}

void X11DisplayBackend::hideCursor(std::uint32_t serial) { m_seatHandler.hideCursor(serial); }

std::uint32_t X11DisplayBackend::lastInputSerial() const noexcept { return m_seatHandler.lastSerial(); }

display::SurfaceHandle X11DisplayBackend::lastPointerSurface() const noexcept {
  return m_seatHandler.lastPointerSurface();
}

display::SurfaceHandle X11DisplayBackend::lastKeyboardSurface() const noexcept {
  return m_seatHandler.lastKeyboardSurface();
}

std::uint32_t X11DisplayBackend::keyboardModifiers() const noexcept { return m_seatHandler.keyboardModifiers(); }

bool X11DisplayBackend::hasPointerPosition() const noexcept { return m_seatHandler.hasPointerPosition(); }

double X11DisplayBackend::lastPointerX() const noexcept { return m_seatHandler.lastPointerX(); }

double X11DisplayBackend::lastPointerY() const noexcept { return m_seatHandler.lastPointerY(); }

Seat::InputSource X11DisplayBackend::lastInputSource() const noexcept { return m_seatHandler.lastInputSource(); }

std::string X11DisplayBackend::currentKeyboardLayoutName() const { return m_seatHandler.currentLayoutName(); }

std::vector<std::string> X11DisplayBackend::keyboardLayoutNames() const { return m_seatHandler.layoutNames(); }

Seat::LockKeysState X11DisplayBackend::keyboardLockKeysState() const { return m_seatHandler.lockKeysState(); }

double X11DisplayBackend::userIdleSeconds() const noexcept { return m_seatHandler.userIdleSeconds(); }

int X11DisplayBackend::repeatPollTimeoutMs() const { return m_seatHandler.repeatPollTimeoutMs(); }

void X11DisplayBackend::repeatTick() { m_seatHandler.repeatTick(); }

void X11DisplayBackend::stopKeyRepeat() { m_seatHandler.stopKeyRepeat(); }

std::string X11DisplayBackend::requestActivationToken(display::SurfaceHandle) const { return {}; }

void X11DisplayBackend::activateSurface(display::SurfaceHandle surface) {
  if (surface == nullptr || m_connection == nullptr) {
    return;
  }
  const auto* platform = reinterpret_cast<const X11SurfacePlatform*>(surface);
  const xcb_window_t window = platform->window();
  x11::sendClientMessage(m_connection, m_root, window, m_atoms.netActiveWindow, 1, XCB_CURRENT_TIME, 0, 0, 0);
  xcb_set_input_focus(m_connection, XCB_INPUT_FOCUS_POINTER_ROOT, window, XCB_CURRENT_TIME);
  xcb_flush(m_connection);
}

bool X11DisplayBackend::hasSubcompositor() const noexcept { return false; }

bool X11DisplayBackend::hasXdgOutputManager() const noexcept { return false; }

bool X11DisplayBackend::hasXdgShell() const noexcept { return false; }

bool X11DisplayBackend::hasXdgActivation() const noexcept { return false; }

bool X11DisplayBackend::hasFractionalScale() const noexcept { return false; }

bool X11DisplayBackend::supportsToplevels() const noexcept { return true; }

bool X11DisplayBackend::supportsPopups() const noexcept { return true; }

std::unique_ptr<SurfacePlatform> X11DisplayBackend::createSurfacePlatform(Surface& owner) {
  return std::make_unique<X11SurfacePlatform>(owner, *this);
}

std::unique_ptr<ToplevelPlatform> X11DisplayBackend::createToplevelPlatform(ToplevelSurface& owner) {
  return std::make_unique<X11ToplevelPlatform>(owner, *this);
}

std::unique_ptr<PopupPlatform> X11DisplayBackend::createPopupPlatform(PopupSurface& owner) {
  return std::make_unique<X11PopupPlatform>(owner, *this);
}

void X11DisplayBackend::setTextInputService(TextInputService* textInputService) {
  m_textInputService = textInputService;
}

TextInputService* X11DisplayBackend::textInputService() const noexcept { return m_textInputService; }

void X11DisplayBackend::setPopupGrabHost(PopupGrabHost* host) noexcept { m_popupGrabHost = host; }

PopupGrabHost* X11DisplayBackend::popupGrabHost() const noexcept { return m_popupGrabHost; }

display::NativeDisplay X11DisplayBackend::nativeDisplay() const noexcept {
  return display::NativeDisplay{.kind = display::NativeDisplayKind::X11, .xcbConnection = m_connection};
}

wl_display* X11DisplayBackend::display() const noexcept { return nullptr; }

wl_compositor* X11DisplayBackend::compositor() const noexcept { return nullptr; }

wl_seat* X11DisplayBackend::seat() const noexcept { return nullptr; }

wl_pointer* X11DisplayBackend::pointer() const noexcept { return nullptr; }

wl_shm* X11DisplayBackend::shm() const noexcept { return nullptr; }

wl_subcompositor* X11DisplayBackend::subcompositor() const noexcept { return nullptr; }

xdg_wm_base* X11DisplayBackend::xdgWmBase() const noexcept { return nullptr; }

wp_viewporter* X11DisplayBackend::viewporter() const noexcept { return nullptr; }

wp_fractional_scale_manager_v1* X11DisplayBackend::fractionalScaleManager() const noexcept { return nullptr; }

void X11DisplayBackend::replayGlobals(WaylandExtension&) {}
