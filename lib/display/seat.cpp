#include "display/seat.h"

#include "wayland/wayland_seat_platform.h"

Seat::Seat() : m_platform(createSeatPlatform()) {}

Seat::Seat(std::unique_ptr<SeatPlatform> platform) : m_platform(std::move(platform)) {}

Seat::~Seat() = default;

void Seat::bind(wl_seat* seat) { m_platform->bind(seat); }

void Seat::setCursorShapeManager(wp_cursor_shape_manager_v1* manager) { m_platform->setCursorShapeManager(manager); }

void Seat::setPointerEventCallback(PointerEventCallback callback) {
  m_platform->setPointerEventCallback(std::move(callback));
}

void Seat::setKeyboardEventCallback(KeyboardEventCallback callback) {
  m_platform->setKeyboardEventCallback(std::move(callback));
}

void Seat::setKeyboardFocusCallback(KeyboardFocusCallback callback) {
  m_platform->setKeyboardFocusCallback(std::move(callback));
}

void Seat::setKeyboardModifiersCallback(KeyboardModifiersCallback callback) {
  m_platform->setKeyboardModifiersCallback(std::move(callback));
}

void Seat::setLockKeysChangeCallback(LockKeysChangeCallback callback) {
  m_platform->setLockKeysChangeCallback(std::move(callback));
}

void Seat::setKeyboardLayoutChangeCallback(KeyboardLayoutChangeCallback callback) {
  m_platform->setKeyboardLayoutChangeCallback(std::move(callback));
}

void Seat::setCursorShape(std::uint32_t serial, std::uint32_t shape) { m_platform->setCursorShape(serial, shape); }

void Seat::hideCursor(std::uint32_t serial) { m_platform->hideCursor(serial); }

void Seat::forgetSurface(display::SurfaceHandle surface) noexcept { m_platform->forgetSurface(surface); }

void Seat::cleanup() { m_platform->cleanup(); }

std::uint32_t Seat::lastSerial() const noexcept { return m_platform->lastSerial(); }

wl_seat* Seat::seat() const noexcept { return m_platform->seat(); }

wl_pointer* Seat::pointer() const noexcept { return m_platform->pointer(); }

int Seat::repeatPollTimeoutMs() const { return m_platform->repeatPollTimeoutMs(); }

void Seat::repeatTick() { m_platform->repeatTick(); }

void Seat::stopKeyRepeat() { m_platform->stopKeyRepeat(); }

display::SurfaceHandle Seat::lastPointerSurface() const noexcept { return m_platform->lastPointerSurface(); }

display::SurfaceHandle Seat::lastKeyboardSurface() const noexcept { return m_platform->lastKeyboardSurface(); }

bool Seat::hasPointerPosition() const noexcept { return m_platform->hasPointerPosition(); }

double Seat::lastPointerX() const noexcept { return m_platform->lastPointerX(); }

double Seat::lastPointerY() const noexcept { return m_platform->lastPointerY(); }

std::string Seat::currentLayoutName() const { return m_platform->currentLayoutName(); }

std::vector<std::string> Seat::layoutNames() const { return m_platform->layoutNames(); }

Seat::LockKeysState Seat::lockKeysState() const { return m_platform->lockKeysState(); }

Seat::InputSource Seat::lastInputSource() const noexcept { return m_platform->lastInputSource(); }

std::uint32_t Seat::keyboardModifiers() const noexcept { return m_platform->keyboardModifiers(); }

double Seat::userIdleSeconds() const noexcept { return m_platform->userIdleSeconds(); }

std::unique_ptr<SeatPlatform> createSeatPlatform() {
  // X11 branch point (step 9): #ifdef LUCIOLE_HAVE_X11 → X11SeatPlatform when the
  // active backend is X11. For now every seat is a Wayland seat.
  return std::make_unique<WaylandSeatPlatform>();
}
