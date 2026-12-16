#pragma once

#include "display/handles.h"
#include "display/input_event.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct wl_pointer;
struct wl_seat;
struct wp_cursor_shape_manager_v1;

// Per-seat backend seam. Seat owns the public input API and forwards to the
// platform; the platform owns every display-server input object, listener, and
// protocol call for one seat. bind()/setCursorShapeManager()/seat()/pointer()
// are Wayland-only raw seams (no-ops / nullptr under other backends).
class SeatPlatform {
public:
  using PointerEventCallback = std::function<void(const PointerEvent&)>;
  using KeyboardEventCallback = std::function<void(const KeyboardEvent&)>;
  using KeyboardFocusCallback = std::function<void(display::SurfaceHandle surface, bool entered)>;
  using KeyboardModifiersCallback = std::function<void(std::uint32_t modifiers)>;
  using LockKeysChangeCallback = std::function<void()>;
  using KeyboardLayoutChangeCallback = std::function<void()>;

  virtual ~SeatPlatform() = default;

  virtual void bind(wl_seat* seat) = 0;
  virtual void setCursorShapeManager(wp_cursor_shape_manager_v1* manager) = 0;
  virtual void setPointerEventCallback(PointerEventCallback callback) = 0;
  virtual void setKeyboardEventCallback(KeyboardEventCallback callback) = 0;
  virtual void setKeyboardFocusCallback(KeyboardFocusCallback callback) = 0;
  virtual void setKeyboardModifiersCallback(KeyboardModifiersCallback callback) = 0;
  virtual void setLockKeysChangeCallback(LockKeysChangeCallback callback) = 0;
  virtual void setKeyboardLayoutChangeCallback(KeyboardLayoutChangeCallback callback) = 0;
  virtual void setCursorShape(std::uint32_t serial, std::uint32_t shape) = 0;
  virtual void hideCursor(std::uint32_t serial) = 0;
  virtual void forgetSurface(display::SurfaceHandle surface) noexcept = 0;
  virtual void cleanup() = 0;

  virtual std::uint32_t lastSerial() const noexcept = 0;
  virtual wl_seat* seat() const noexcept = 0;
  virtual wl_pointer* pointer() const noexcept = 0;

  // Key repeat — driven by the connection's repeat poll source.
  virtual int repeatPollTimeoutMs() const = 0;
  virtual void repeatTick() = 0;
  virtual void stopKeyRepeat() = 0;

  virtual display::SurfaceHandle lastPointerSurface() const noexcept = 0;
  virtual display::SurfaceHandle lastKeyboardSurface() const noexcept = 0;
  virtual bool hasPointerPosition() const noexcept = 0;
  virtual double lastPointerX() const noexcept = 0;
  virtual double lastPointerY() const noexcept = 0;
  virtual std::string currentLayoutName() const = 0;
  virtual std::vector<std::string> layoutNames() const = 0;
  virtual LockKeysState lockKeysState() const = 0;
  virtual InputSource lastInputSource() const noexcept = 0;
  virtual std::uint32_t keyboardModifiers() const noexcept = 0;
  virtual double userIdleSeconds() const noexcept = 0;
};
