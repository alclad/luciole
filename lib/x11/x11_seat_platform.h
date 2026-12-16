#pragma once

#include "display/seat_platform.h"
#include "display/xkb_keyboard.h"

#include <xcb/xcb.h>

#include <chrono>
#include <cstdint>
#include <unordered_map>

struct xkb_context;
struct xcb_cursor_context_t;
class X11DisplayBackend;

// X11 seat platform: core-pointer/keyboard events routed from the backend, the
// shared XkbKeyboard engine fed an xkb_x11 keymap, and Xcursor cursors applied to
// the window under the pointer. Serials are synthetic (X11 has none).
class X11SeatPlatform final : public SeatPlatform {
public:
  explicit X11SeatPlatform(X11DisplayBackend& backend);
  ~X11SeatPlatform() override;

  X11SeatPlatform(const X11SeatPlatform&) = delete;
  X11SeatPlatform& operator=(const X11SeatPlatform&) = delete;

  // Called by the backend once the connection is up.
  void setup();

  void bind(wl_seat* seat) override;
  void setCursorShapeManager(wp_cursor_shape_manager_v1* manager) override;
  void setPointerEventCallback(PointerEventCallback callback) override;
  void setKeyboardEventCallback(KeyboardEventCallback callback) override;
  void setKeyboardFocusCallback(KeyboardFocusCallback callback) override;
  void setKeyboardModifiersCallback(KeyboardModifiersCallback callback) override;
  void setLockKeysChangeCallback(LockKeysChangeCallback callback) override;
  void setKeyboardLayoutChangeCallback(KeyboardLayoutChangeCallback callback) override;
  void setCursorShape(std::uint32_t serial, std::uint32_t shape) override;
  void hideCursor(std::uint32_t serial) override;
  void forgetSurface(display::SurfaceHandle surface) noexcept override;
  void cleanup() override;

  std::uint32_t lastSerial() const noexcept override { return m_lastSerial; }
  wl_seat* seat() const noexcept override { return nullptr; }
  wl_pointer* pointer() const noexcept override { return nullptr; }

  int repeatPollTimeoutMs() const override;
  void repeatTick() override;
  void stopKeyRepeat() override;

  display::SurfaceHandle lastPointerSurface() const noexcept override { return m_lastPointerSurface; }
  display::SurfaceHandle lastKeyboardSurface() const noexcept override { return m_lastKeyboardSurface; }
  bool hasPointerPosition() const noexcept override { return m_hasPointerPosition; }
  double lastPointerX() const noexcept override { return m_lastPointerX; }
  double lastPointerY() const noexcept override { return m_lastPointerY; }
  std::string currentLayoutName() const override;
  std::vector<std::string> layoutNames() const override;
  LockKeysState lockKeysState() const override;
  InputSource lastInputSource() const noexcept override { return m_lastInputSource; }
  std::uint32_t keyboardModifiers() const noexcept override;
  double userIdleSeconds() const noexcept override;

  // Backend router entrypoints (raw xcb events + the resolved surface handle).
  void handleButton(const xcb_button_press_event_t* event, display::SurfaceHandle surface);
  void handleMotion(const xcb_motion_notify_event_t* event, display::SurfaceHandle surface);
  void handleEnter(const xcb_enter_notify_event_t* event, display::SurfaceHandle surface);
  void handleLeave(const xcb_leave_notify_event_t* event, display::SurfaceHandle surface);
  void handleKey(const xcb_key_press_event_t* event);
  void handleFocus(display::SurfaceHandle surface, bool entered);
  void refreshKeymap();
  void refreshModifiers();

private:
  void bumpUserActivity() noexcept;
  void dispatchPointer(const PointerEvent& event);
  void applyCursor(xcb_cursor_t cursor);
  xcb_cursor_t loadCursor(std::uint32_t shape);
  xcb_cursor_t blankCursor();
  xcb_window_t windowUnderPointer() const noexcept;

  using SteadyClock = std::chrono::steady_clock;

  X11DisplayBackend& m_backend;
  XkbKeyboard m_xkb;
  xkb_context* m_xkbContext = nullptr;
  std::int32_t m_deviceId = -1;

  PointerEventCallback m_pointerEventCallback;
  KeyboardFocusCallback m_keyboardFocusCallback;

  xcb_cursor_context_t* m_cursorContext = nullptr;
  std::unordered_map<std::uint32_t, xcb_cursor_t> m_cursorCache;
  xcb_cursor_t m_blankCursor = 0;
  std::uint32_t m_lastCursorShape = 0;

  display::SurfaceHandle m_lastPointerSurface = nullptr;
  display::SurfaceHandle m_lastKeyboardSurface = nullptr;
  double m_lastPointerX = 0.0;
  double m_lastPointerY = 0.0;
  bool m_hasPointerPosition = false;
  std::uint32_t m_lastSerial = 0;
  InputSource m_lastInputSource = InputSource::None;
  SteadyClock::time_point m_lastUserActivitySteady;
};
