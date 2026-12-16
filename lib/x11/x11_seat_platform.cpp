#include "x11/x11_seat_platform.h"

#include "display/protocol_constants.h"
#include "render/scene/input_dispatcher.h"
#include "x11/x11_common.h"
#include "x11/x11_display_backend.h"
#include "x11/x11_surface_platform.h"

#include <linux/input-event-codes.h>
#include <xcb/xcb_cursor.h>
// xcb/xkb.h declares struct members named `explicit`, a C++ keyword; rename them
// for the duration of the include (we never touch those members).
#define explicit xcb_xkb_explicit_field
#include <xcb/xkb.h>
#undef explicit
#include <xkbcommon/xkbcommon-x11.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace {

  constexpr float kWheelAxisUnitsPerStep = 15.0F;

  std::uint32_t mapButton(std::uint8_t detail) {
    switch (detail) {
    case 1:
      return BTN_LEFT;
    case 2:
      return BTN_MIDDLE;
    case 3:
      return BTN_RIGHT;
    case 8:
      return BTN_SIDE;
    case 9:
      return BTN_EXTRA;
    default:
      return 0;
    }
  }

  const char* cursorName(std::uint32_t shape) {
    switch (shape) {
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CONTEXT_MENU:
      return "context-menu";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_HELP:
      return "help";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER:
      return "pointer";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_PROGRESS:
      return "progress";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT:
      return "watch";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CELL:
      return "cell";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CROSSHAIR:
      return "crosshair";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT:
      return "text";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_VERTICAL_TEXT:
      return "vertical-text";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ALIAS:
      return "alias";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_COPY:
      return "copy";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE:
      return "move";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NO_DROP:
      return "no-drop";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NOT_ALLOWED:
      return "not-allowed";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRAB:
      return "grab";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRABBING:
      return "grabbing";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_E_RESIZE:
      return "e-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_N_RESIZE:
      return "n-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NE_RESIZE:
      return "ne-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NW_RESIZE:
      return "nw-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_S_RESIZE:
      return "s-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_SE_RESIZE:
      return "se-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_SW_RESIZE:
      return "sw-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_W_RESIZE:
      return "w-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE:
      return "ew-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE:
      return "ns-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NESW_RESIZE:
      return "nesw-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NWSE_RESIZE:
      return "nwse-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_COL_RESIZE:
      return "col-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ROW_RESIZE:
      return "row-resize";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ALL_SCROLL:
      return "all-scroll";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_IN:
      return "zoom-in";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_OUT:
      return "zoom-out";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DND_ASK:
      return "dnd-ask";
    case WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ALL_RESIZE:
      return "all-resize";
    default:
      return "default";
    }
  }

} // namespace

X11SeatPlatform::X11SeatPlatform(X11DisplayBackend& backend) : m_backend(backend) {
  m_xkb.setActivityCallback([this] { bumpUserActivity(); });
  m_lastUserActivitySteady = SteadyClock::now();
  m_backend.setSeatPlatform(this);
}

X11SeatPlatform::~X11SeatPlatform() { cleanup(); }

void X11SeatPlatform::setup() {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr) {
    return;
  }
  m_xkb.ensureContext();
  m_xkbContext = xkb_context_new(XKB_CONTEXT_NO_FLAGS);

  if (xkb_x11_setup_xkb_extension(
          connection, XKB_X11_MIN_MAJOR_XKB_VERSION, XKB_X11_MIN_MINOR_XKB_VERSION,
          XKB_X11_SETUP_XKB_EXTENSION_NO_FLAGS, nullptr, nullptr, nullptr, nullptr
      )
      != 1) {
    x11::kLog.warn("keyboard: XKB extension unavailable");
    return;
  }
  m_deviceId = xkb_x11_get_core_keyboard_device_id(connection);

  // Detectable autorepeat: the server delivers auto-repeat as real KeyPress events,
  // so client-side repeat stays disabled (rate 0) to avoid doubling them.
  xcb_xkb_per_client_flags(
      connection, XCB_XKB_ID_USE_CORE_KBD, XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT,
      XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT, 0, 0, 0
  );

  refreshKeymap();

  if (xcb_cursor_context_new(connection, m_backend.screen(), &m_cursorContext) < 0) {
    m_cursorContext = nullptr;
    x11::kLog.warn("pointer: Xcursor context unavailable");
  }
  x11::kLog.info("seat: X11 core pointer/keyboard ready (device {})", m_deviceId);
}

void X11SeatPlatform::refreshKeymap() {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr || m_xkbContext == nullptr || m_deviceId < 0) {
    return;
  }
  xkb_keymap* keymap =
      xkb_x11_keymap_new_from_device(m_xkbContext, connection, m_deviceId, XKB_KEYMAP_COMPILE_NO_FLAGS);
  if (keymap == nullptr) {
    x11::kLog.warn("keyboard: failed to build xkb_x11 keymap");
    return;
  }
  m_xkb.installKeymap(keymap, {});
  refreshModifiers();
}

void X11SeatPlatform::refreshModifiers() {
  xcb_connection_t* connection = m_backend.connection();
  if (connection == nullptr) {
    return;
  }
  const xcb_xkb_get_state_cookie_t cookie = xcb_xkb_get_state(connection, XCB_XKB_ID_USE_CORE_KBD);
  xcb_xkb_get_state_reply_t* reply = xcb_xkb_get_state_reply(connection, cookie, nullptr);
  if (reply == nullptr) {
    return;
  }
  m_xkb.updateModifiers(reply->baseMods, reply->latchedMods, reply->lockedMods, reply->group);
  free(reply);
}

void X11SeatPlatform::bind(wl_seat*) {}

void X11SeatPlatform::setCursorShapeManager(wp_cursor_shape_manager_v1*) {}

void X11SeatPlatform::setPointerEventCallback(PointerEventCallback callback) {
  m_pointerEventCallback = std::move(callback);
}

void X11SeatPlatform::setKeyboardEventCallback(KeyboardEventCallback callback) {
  m_xkb.setEventCallback(std::move(callback));
}

void X11SeatPlatform::setKeyboardFocusCallback(KeyboardFocusCallback callback) {
  m_keyboardFocusCallback = std::move(callback);
}

void X11SeatPlatform::setKeyboardModifiersCallback(KeyboardModifiersCallback callback) {
  m_xkb.setModifiersCallback(std::move(callback));
}

void X11SeatPlatform::setLockKeysChangeCallback(LockKeysChangeCallback callback) {
  m_xkb.setLockKeysChangeCallback(std::move(callback));
}

void X11SeatPlatform::setKeyboardLayoutChangeCallback(KeyboardLayoutChangeCallback callback) {
  m_xkb.setLayoutChangeCallback(std::move(callback));
}

void X11SeatPlatform::bumpUserActivity() noexcept { m_lastUserActivitySteady = SteadyClock::now(); }

double X11SeatPlatform::userIdleSeconds() const noexcept {
  const auto duration = std::chrono::duration<double>(SteadyClock::now() - m_lastUserActivitySteady);
  return std::max(0.0, duration.count());
}

void X11SeatPlatform::dispatchPointer(const PointerEvent& event) {
  switch (event.type) {
  case PointerEvent::Type::Enter:
  case PointerEvent::Type::Motion:
  case PointerEvent::Type::Button:
  case PointerEvent::Type::Axis:
    bumpUserActivity();
    break;
  case PointerEvent::Type::Leave:
    break;
  }
  if (event.type == PointerEvent::Type::Button && event.pressed) {
    InputDispatcher::notePointerPress();
  }
  if (m_pointerEventCallback) {
    m_pointerEventCallback(event);
  }
}

void X11SeatPlatform::handleButton(const xcb_button_press_event_t* event, display::SurfaceHandle surface) {
  const bool pressed = event->response_type == XCB_BUTTON_PRESS;
  ++m_lastSerial;
  m_lastInputSource = InputSource::Pointer;
  m_lastPointerSurface = surface;
  m_lastPointerX = event->event_x;
  m_lastPointerY = event->event_y;
  m_hasPointerPosition = true;

  const std::uint8_t detail = event->detail;
  if (detail >= 4 && detail <= 7) {
    const bool vertical = detail <= 5;
    const bool negative = detail == 4 || detail == 6;
    const double sign = negative ? -1.0 : 1.0;
    dispatchPointer(
        PointerEvent{
            .type = PointerEvent::Type::Axis,
            .serial = m_lastSerial,
            .surface = surface,
            .sx = m_lastPointerX,
            .sy = m_lastPointerY,
            .time = event->time,
            .axis = vertical ? WL_POINTER_AXIS_VERTICAL_SCROLL : WL_POINTER_AXIS_HORIZONTAL_SCROLL,
            .axisSource = WL_POINTER_AXIS_SOURCE_WHEEL,
            .axisValue = sign * kWheelAxisUnitsPerStep,
            .axisDiscrete = static_cast<std::int32_t>(sign),
            .axisValue120 = static_cast<std::int32_t>(sign) * 120,
            .axisLines = static_cast<float>(sign),
        }
    );
    return;
  }

  const std::uint32_t button = mapButton(detail);
  if (button == 0) {
    return;
  }
  if (pressed) {
    m_xkb.resetCompose();
  }
  dispatchPointer(
      PointerEvent{
          .type = PointerEvent::Type::Button,
          .serial = m_lastSerial,
          .surface = surface,
          .sx = m_lastPointerX,
          .sy = m_lastPointerY,
          .time = event->time,
          .button = button,
          .pressed = pressed,
      }
  );
}

void X11SeatPlatform::handleMotion(const xcb_motion_notify_event_t* event, display::SurfaceHandle surface) {
  m_lastPointerSurface = surface;
  m_lastPointerX = event->event_x;
  m_lastPointerY = event->event_y;
  m_hasPointerPosition = true;
  dispatchPointer(
      PointerEvent{
          .type = PointerEvent::Type::Motion,
          .surface = surface,
          .sx = m_lastPointerX,
          .sy = m_lastPointerY,
          .time = event->time,
      }
  );
}

void X11SeatPlatform::handleEnter(const xcb_enter_notify_event_t* event, display::SurfaceHandle surface) {
  ++m_lastSerial;
  m_lastInputSource = InputSource::Pointer;
  m_lastPointerSurface = surface;
  m_lastPointerX = event->event_x;
  m_lastPointerY = event->event_y;
  m_hasPointerPosition = true;
  m_lastCursorShape = 0;
  dispatchPointer(
      PointerEvent{
          .type = PointerEvent::Type::Enter,
          .serial = m_lastSerial,
          .surface = surface,
          .sx = m_lastPointerX,
          .sy = m_lastPointerY,
          .time = event->time,
      }
  );
}

void X11SeatPlatform::handleLeave(const xcb_leave_notify_event_t* event, display::SurfaceHandle surface) {
  ++m_lastSerial;
  m_lastInputSource = InputSource::Pointer;
  m_lastPointerSurface = surface;
  m_hasPointerPosition = false;
  m_lastCursorShape = 0;
  dispatchPointer(
      PointerEvent{
          .type = PointerEvent::Type::Leave,
          .serial = m_lastSerial,
          .surface = surface,
          .time = event->time,
      }
  );
}

void X11SeatPlatform::handleKey(const xcb_key_press_event_t* event) {
  if (event->detail < 8) {
    return;
  }
  ++m_lastSerial;
  m_lastInputSource = InputSource::Keyboard;
  const bool pressed = event->response_type == XCB_KEY_PRESS;
  // Use the event's own modifier state: the synchronous server query below reflects
  // the live state and can be ahead of queued synthetic/fast key events.
  m_xkb.applyCoreModifiers(event->state);
  m_xkb.handleKey(static_cast<std::uint32_t>(event->detail) - 8, pressed);
  refreshModifiers();
}

void X11SeatPlatform::handleFocus(display::SurfaceHandle surface, bool entered) {
  m_xkb.stopKeyRepeat();
  if (entered) {
    m_lastKeyboardSurface = surface;
  } else {
    m_xkb.resetCompose();
    if (m_lastKeyboardSurface == surface) {
      m_lastKeyboardSurface = nullptr;
    }
  }
  if (m_keyboardFocusCallback) {
    m_keyboardFocusCallback(surface, entered);
  }
}

xcb_window_t X11SeatPlatform::windowUnderPointer() const noexcept {
  if (m_lastPointerSurface == nullptr) {
    return 0;
  }
  const auto* platform = reinterpret_cast<const X11SurfacePlatform*>(m_lastPointerSurface);
  return platform->window();
}

void X11SeatPlatform::applyCursor(xcb_cursor_t cursor) {
  const xcb_window_t window = windowUnderPointer();
  if (window == 0 || cursor == 0) {
    return;
  }
  xcb_change_window_attributes(m_backend.connection(), window, XCB_CW_CURSOR, &cursor);
  xcb_flush(m_backend.connection());
}

xcb_cursor_t X11SeatPlatform::loadCursor(std::uint32_t shape) {
  if (m_cursorContext == nullptr) {
    return 0;
  }
  const auto it = m_cursorCache.find(shape);
  if (it != m_cursorCache.end()) {
    return it->second;
  }
  const xcb_cursor_t cursor = xcb_cursor_load_cursor(m_cursorContext, cursorName(shape));
  if (cursor != 0) {
    m_cursorCache.emplace(shape, cursor);
  }
  return cursor;
}

xcb_cursor_t X11SeatPlatform::blankCursor() {
  if (m_blankCursor != 0) {
    return m_blankCursor;
  }
  xcb_connection_t* connection = m_backend.connection();
  const xcb_screen_t* screen = m_backend.screen();
  if (connection == nullptr || screen == nullptr) {
    return 0;
  }
  const xcb_pixmap_t pixmap = xcb_generate_id(connection);
  xcb_create_pixmap(connection, 1, pixmap, screen->root, 1, 1);
  const xcb_gcontext_t gc = xcb_generate_id(connection);
  const std::uint32_t foreground = 0;
  xcb_create_gc(connection, gc, pixmap, XCB_GC_FOREGROUND, &foreground);
  const xcb_rectangle_t rect{.x = 0, .y = 0, .width = 1, .height = 1};
  xcb_poly_fill_rectangle(connection, pixmap, gc, 1, &rect);
  xcb_free_gc(connection, gc);
  m_blankCursor = xcb_generate_id(connection);
  xcb_create_cursor(connection, m_blankCursor, pixmap, pixmap, 0, 0, 0, 0, 0, 0, 0, 0);
  xcb_free_pixmap(connection, pixmap);
  return m_blankCursor;
}

void X11SeatPlatform::setCursorShape(std::uint32_t /*serial*/, std::uint32_t shape) {
  if (shape == m_lastCursorShape) {
    return;
  }
  m_lastCursorShape = shape;
  applyCursor(loadCursor(shape));
}

void X11SeatPlatform::hideCursor(std::uint32_t /*serial*/) {
  m_lastCursorShape = 0;
  applyCursor(blankCursor());
}

void X11SeatPlatform::forgetSurface(display::SurfaceHandle surface) noexcept {
  if (surface == nullptr) {
    return;
  }
  if (m_lastPointerSurface == surface) {
    m_lastPointerSurface = nullptr;
    m_hasPointerPosition = false;
    m_lastCursorShape = 0;
  }
  if (m_lastKeyboardSurface == surface) {
    m_lastKeyboardSurface = nullptr;
    m_xkb.stopKeyRepeat();
  }
}

void X11SeatPlatform::cleanup() {
  if (m_cursorContext != nullptr) {
    for (auto& [shape, cursor] : m_cursorCache) {
      xcb_free_cursor(m_backend.connection(), cursor);
    }
    m_cursorCache.clear();
    if (m_blankCursor != 0) {
      xcb_free_cursor(m_backend.connection(), m_blankCursor);
      m_blankCursor = 0;
    }
    xcb_cursor_context_free(m_cursorContext);
    m_cursorContext = nullptr;
  }
  m_xkb.cleanup();
  m_xkb.stopKeyRepeat();
  if (m_xkbContext != nullptr) {
    xkb_context_unref(m_xkbContext);
    m_xkbContext = nullptr;
  }
}

int X11SeatPlatform::repeatPollTimeoutMs() const { return m_xkb.repeatPollTimeoutMs(); }

void X11SeatPlatform::repeatTick() { m_xkb.repeatTick(); }

void X11SeatPlatform::stopKeyRepeat() { m_xkb.stopKeyRepeat(); }

std::string X11SeatPlatform::currentLayoutName() const { return m_xkb.currentLayoutName(); }

std::vector<std::string> X11SeatPlatform::layoutNames() const { return m_xkb.layoutNames(); }

LockKeysState X11SeatPlatform::lockKeysState() const { return m_xkb.lockKeysState(); }

std::uint32_t X11SeatPlatform::keyboardModifiers() const noexcept { return m_xkb.keyboardModifiers(); }
