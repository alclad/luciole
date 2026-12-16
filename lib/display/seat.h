#pragma once

#include "display/input_event.h"
#include "display/seat_platform.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct wl_pointer;
struct wl_seat;
struct wp_cursor_shape_manager_v1;

// Backend-neutral seat facade: the public input API of the former WaylandSeat.
// Holds a per-backend SeatPlatform created by createSeatPlatform() (Wayland now;
// X11 via the backend split). bind()/setCursorShapeManager()/seat()/pointer()
// are Wayland-only raw seams kept for the Wayland connection backend.
class Seat {
public:
  using InputSource = ::InputSource;
  using LockKeysState = ::LockKeysState;

  using PointerEventCallback = SeatPlatform::PointerEventCallback;
  using KeyboardEventCallback = SeatPlatform::KeyboardEventCallback;
  using KeyboardFocusCallback = SeatPlatform::KeyboardFocusCallback;
  using KeyboardModifiersCallback = SeatPlatform::KeyboardModifiersCallback;
  using LockKeysChangeCallback = SeatPlatform::LockKeysChangeCallback;
  using KeyboardLayoutChangeCallback = SeatPlatform::KeyboardLayoutChangeCallback;

  Seat();
  // Backend-injected platform: the X11 backend constructs its own SeatPlatform and
  // hands it here, since createSeatPlatform() alone cannot know the backend kind.
  explicit Seat(std::unique_ptr<SeatPlatform> platform);
  ~Seat();

  Seat(const Seat&) = delete;
  Seat& operator=(const Seat&) = delete;

  void bind(wl_seat* seat);
  void setCursorShapeManager(wp_cursor_shape_manager_v1* manager);
  void setPointerEventCallback(PointerEventCallback callback);
  void setKeyboardEventCallback(KeyboardEventCallback callback);
  void setKeyboardFocusCallback(KeyboardFocusCallback callback);
  void setKeyboardModifiersCallback(KeyboardModifiersCallback callback);
  void setLockKeysChangeCallback(LockKeysChangeCallback callback);
  // Fired when the effective xkb layout name changes (group switch or new keymap).
  void setKeyboardLayoutChangeCallback(KeyboardLayoutChangeCallback callback);
  void setCursorShape(std::uint32_t serial, std::uint32_t shape);
  // Hides the pointer over the surface it is in until the next setCursorShape or pointer enter.
  void hideCursor(std::uint32_t serial);
  void forgetSurface(display::SurfaceHandle surface) noexcept;
  void cleanup();

  std::uint32_t lastSerial() const noexcept;
  wl_seat* seat() const noexcept;
  wl_pointer* pointer() const noexcept;

  // Key repeat — driven by KeyRepeatPollSource
  int repeatPollTimeoutMs() const;
  void repeatTick();
  void stopKeyRepeat();

  display::SurfaceHandle lastPointerSurface() const noexcept;
  display::SurfaceHandle lastKeyboardSurface() const noexcept;
  bool hasPointerPosition() const noexcept;
  double lastPointerX() const noexcept;
  double lastPointerY() const noexcept;
  std::string currentLayoutName() const;
  std::vector<std::string> layoutNames() const;
  LockKeysState lockKeysState() const;
  InputSource lastInputSource() const noexcept;
  // Live modifier mask from the xkb state. Unlike KeyboardEvent::modifiers this is readable
  // when no key event is in flight, which drag-time modifiers (Shift to constrain) need.
  std::uint32_t keyboardModifiers() const noexcept;

  double userIdleSeconds() const noexcept;

private:
  std::unique_ptr<SeatPlatform> m_platform;
};

// Single platform creation point; the X11 branch lands here behind LUCIOLE_HAVE_X11.
std::unique_ptr<SeatPlatform> createSeatPlatform();
