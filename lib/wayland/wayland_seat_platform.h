#pragma once

#include "display/seat_platform.h"
#include "display/xkb_keyboard.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

struct wl_array;
struct wl_keyboard;
struct wl_pointer;
struct wl_seat;
struct wl_surface;
struct wl_touch;
struct wp_cursor_shape_manager_v1;
struct wp_cursor_shape_device_v1;

// Wayland seat platform: wl_seat/pointer/keyboard/touch listeners, cursor-shape
// device, and user-idle tracking. Keyboard keymap/state/compose/repeat logic lives
// in the shared XkbKeyboard engine.
class WaylandSeatPlatform final : public SeatPlatform {
public:
  WaylandSeatPlatform();
  ~WaylandSeatPlatform() override;

  WaylandSeatPlatform(const WaylandSeatPlatform&) = delete;
  WaylandSeatPlatform& operator=(const WaylandSeatPlatform&) = delete;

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
  wl_seat* seat() const noexcept override { return m_seat; }
  wl_pointer* pointer() const noexcept override { return m_pointer; }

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

  // Pointer listener entrypoints
  static void handleSeatCapabilities(void* data, wl_seat* seat, std::uint32_t caps);
  static void handleSeatName(void* data, wl_seat* seat, const char* name);
  static void handlePointerEnter(
      void* data, wl_pointer* pointer, std::uint32_t serial, wl_surface* surface, std::int32_t sx, std::int32_t sy
  );
  static void handlePointerLeave(void* data, wl_pointer* pointer, std::uint32_t serial, wl_surface* surface);
  static void
  handlePointerMotion(void* data, wl_pointer* pointer, std::uint32_t time, std::int32_t sx, std::int32_t sy);
  static void handlePointerButton(
      void* data, wl_pointer* pointer, std::uint32_t serial, std::uint32_t time, std::uint32_t button,
      std::uint32_t state
  );
  static void
  handlePointerAxis(void* data, wl_pointer* pointer, std::uint32_t time, std::uint32_t axis, std::int32_t value);
  static void handlePointerAxisSource(void* data, wl_pointer* pointer, std::uint32_t axisSource);
  static void handlePointerAxisStop(void* data, wl_pointer* pointer, std::uint32_t time, std::uint32_t axis);
  static void handlePointerAxisDiscrete(void* data, wl_pointer* pointer, std::uint32_t axis, std::int32_t discrete);
  static void handlePointerAxisValue120(void* data, wl_pointer* pointer, std::uint32_t axis, std::int32_t value120);
  static void handlePointerFrame(void* data, wl_pointer* pointer);

  // Touch listener entrypoints
  static void handleTouchDown(
      void* data, wl_touch* touch, std::uint32_t serial, std::uint32_t time, wl_surface* surface, std::int32_t id,
      std::int32_t x, std::int32_t y
  );
  static void handleTouchUp(void* data, wl_touch* touch, std::uint32_t serial, std::uint32_t time, std::int32_t id);
  static void
  handleTouchMotion(void* data, wl_touch* touch, std::uint32_t time, std::int32_t id, std::int32_t x, std::int32_t y);
  static void handleTouchFrame(void* data, wl_touch* touch);
  static void handleTouchCancel(void* data, wl_touch* touch);

  // Keyboard listener entrypoints
  static void handleKeyboardKeymap(void* data, wl_keyboard* keyboard, std::uint32_t format, int fd, std::uint32_t size);
  static void
  handleKeyboardEnter(void* data, wl_keyboard* keyboard, std::uint32_t serial, wl_surface* surface, wl_array* keys);
  static void handleKeyboardLeave(void* data, wl_keyboard* keyboard, std::uint32_t serial, wl_surface* surface);
  static void handleKeyboardKey(
      void* data, wl_keyboard* keyboard, std::uint32_t serial, std::uint32_t time, std::uint32_t key,
      std::uint32_t state
  );
  static void handleKeyboardModifiers(
      void* data, wl_keyboard* keyboard, std::uint32_t serial, std::uint32_t modsDepressed, std::uint32_t modsLatched,
      std::uint32_t modsLocked, std::uint32_t group
  );
  static void handleKeyboardRepeatInfo(void* data, wl_keyboard* keyboard, std::int32_t rate, std::int32_t delay);

private:
  void bumpUserActivity() noexcept;

  using SteadyClock = std::chrono::steady_clock;

  // Pointer
  wl_pointer* m_pointer = nullptr;
  wp_cursor_shape_manager_v1* m_cursorShapeManager = nullptr;
  wp_cursor_shape_device_v1* m_cursorShapeDevice = nullptr;
  PointerEventCallback m_pointerEventCallback;
  std::vector<PointerEvent> m_pendingPointerEvents;
  std::uint32_t m_pendingAxisSource = 0;
  // Detent info for an axis, received ahead of the axis event it belongs to.
  struct AxisDetent {
    bool valid = false;
    std::int32_t discrete = 0;
    std::int32_t value120 = 0;
    float lines = 0.0F;
  };
  // Indexed by wl_pointer axis (vertical, horizontal).
  std::array<AxisDetent, 2> m_pendingAxisDetents{};
  std::array<std::uint32_t, 2> m_axisGestureSerial{};
  display::SurfaceHandle m_lastPointerSurface = nullptr;
  std::uint32_t m_pointerEnterSerial = 0;
  std::uint32_t m_lastCursorShape = 0;
  std::uint32_t m_lastCursorShapeSerial = 0;
  double m_lastPointerX = 0.0;
  double m_lastPointerY = 0.0;
  bool m_hasPointerPosition = false;
  display::SurfaceHandle m_lastKeyboardSurface = nullptr;

  // Touch
  wl_touch* m_touch = nullptr;
  std::int32_t m_activeTouchId = -1;
  display::SurfaceHandle m_touchSurface = nullptr;
  std::vector<PointerEvent> m_pendingTouchEvents;

  wl_seat* m_seat = nullptr;
  std::uint32_t m_lastSerial = 0;
  InputSource m_lastInputSource = InputSource::None;

  // Keyboard (xkb engine shared with X11)
  wl_keyboard* m_keyboard = nullptr;
  XkbKeyboard m_xkb;
  KeyboardFocusCallback m_keyboardFocusCallback;

  // User idle
  SteadyClock::time_point m_lastUserActivitySteady;
};
