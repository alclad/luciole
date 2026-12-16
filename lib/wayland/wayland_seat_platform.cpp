#include "wayland/wayland_seat_platform.h"

#include "wayland/handle_cast.h"

#include "core/log.h"
#include "cursor-shape-v1-client-protocol.h"
#include "render/scene/input_dispatcher.h"

#include <algorithm>
#include <cstring>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <utility>

namespace {

  const wl_keyboard_listener kKeyboardListener = {
      .keymap = &WaylandSeatPlatform::handleKeyboardKeymap,
      .enter = &WaylandSeatPlatform::handleKeyboardEnter,
      .leave = &WaylandSeatPlatform::handleKeyboardLeave,
      .key = &WaylandSeatPlatform::handleKeyboardKey,
      .modifiers = &WaylandSeatPlatform::handleKeyboardModifiers,
      .repeat_info = &WaylandSeatPlatform::handleKeyboardRepeatInfo,
  };

  const wl_seat_listener kSeatListener = {
      .capabilities = &WaylandSeatPlatform::handleSeatCapabilities,
      .name = &WaylandSeatPlatform::handleSeatName,
  };

  const wl_pointer_listener kPointerListener = {
      .enter = &WaylandSeatPlatform::handlePointerEnter,
      .leave = &WaylandSeatPlatform::handlePointerLeave,
      .motion = &WaylandSeatPlatform::handlePointerMotion,
      .button = &WaylandSeatPlatform::handlePointerButton,
      .axis = &WaylandSeatPlatform::handlePointerAxis,
      .frame = &WaylandSeatPlatform::handlePointerFrame,
      .axis_source = &WaylandSeatPlatform::handlePointerAxisSource,
      .axis_stop = &WaylandSeatPlatform::handlePointerAxisStop,
      .axis_discrete = &WaylandSeatPlatform::handlePointerAxisDiscrete,
      .axis_value120 = &WaylandSeatPlatform::handlePointerAxisValue120,
      .axis_relative_direction = [](void*, wl_pointer*, std::uint32_t, std::uint32_t) {},
  };

  const wl_touch_listener kTouchListener = {
      .down = &WaylandSeatPlatform::handleTouchDown,
      .up = &WaylandSeatPlatform::handleTouchUp,
      .motion = &WaylandSeatPlatform::handleTouchMotion,
      .frame = &WaylandSeatPlatform::handleTouchFrame,
      .cancel = &WaylandSeatPlatform::handleTouchCancel,
      .shape = [](void*, wl_touch*, std::int32_t, std::int32_t, std::int32_t) {},
      .orientation = [](void*, wl_touch*, std::int32_t, std::int32_t) {},
  };

  constexpr Logger kLog("seat");

  constexpr float kAxisValue120PerStep = 120.0F;
  // libinput reports one wheel detent as 15 degrees of rotation.
  constexpr float kLegacyWheelAxisUnitsPerStep = 15.0F;

} // namespace

WaylandSeatPlatform::WaylandSeatPlatform() {
  m_xkb.setActivityCallback([this] { bumpUserActivity(); });
}

WaylandSeatPlatform::~WaylandSeatPlatform() { cleanup(); }

void WaylandSeatPlatform::bind(wl_seat* seat) {
  m_seat = seat;
  m_lastUserActivitySteady = SteadyClock::now();
  wl_seat_add_listener(seat, &kSeatListener, this);
}

void WaylandSeatPlatform::bumpUserActivity() noexcept { m_lastUserActivitySteady = SteadyClock::now(); }

double WaylandSeatPlatform::userIdleSeconds() const noexcept {
  const auto now = SteadyClock::now();
  const auto dur = std::chrono::duration<double>(now - m_lastUserActivitySteady);
  return std::max(0.0, dur.count());
}

void WaylandSeatPlatform::setCursorShapeManager(wp_cursor_shape_manager_v1* manager) { m_cursorShapeManager = manager; }

void WaylandSeatPlatform::setPointerEventCallback(PointerEventCallback callback) {
  m_pointerEventCallback = std::move(callback);
}

void WaylandSeatPlatform::setKeyboardEventCallback(KeyboardEventCallback callback) {
  m_xkb.setEventCallback(std::move(callback));
}

void WaylandSeatPlatform::setKeyboardFocusCallback(KeyboardFocusCallback callback) {
  m_keyboardFocusCallback = std::move(callback);
}

void WaylandSeatPlatform::setKeyboardModifiersCallback(KeyboardModifiersCallback callback) {
  m_xkb.setModifiersCallback(std::move(callback));
}

void WaylandSeatPlatform::setLockKeysChangeCallback(LockKeysChangeCallback callback) {
  m_xkb.setLockKeysChangeCallback(std::move(callback));
}

void WaylandSeatPlatform::setKeyboardLayoutChangeCallback(KeyboardLayoutChangeCallback callback) {
  m_xkb.setLayoutChangeCallback(std::move(callback));
}

void WaylandSeatPlatform::setCursorShape(std::uint32_t serial, std::uint32_t shape) {
  if (m_cursorShapeDevice == nullptr) {
    return;
  }
  // Use the wl_pointer.enter serial for the surface hover lifetime.
  const std::uint32_t effectiveSerial = m_pointerEnterSerial != 0 ? m_pointerEnterSerial : serial;
  if (effectiveSerial == 0) {
    return;
  }
  // Repeated set_shape on the same enter serial makes Hyprland bounce pointer
  // enter/leave, which blinks settings hover/focus (#4005).
  if (effectiveSerial == m_lastCursorShapeSerial && shape == m_lastCursorShape) {
    return;
  }
  m_lastCursorShapeSerial = effectiveSerial;
  m_lastCursorShape = shape;
  wp_cursor_shape_device_v1_set_shape(m_cursorShapeDevice, effectiveSerial, shape);
}

void WaylandSeatPlatform::hideCursor(std::uint32_t serial) {
  if (m_pointer == nullptr) {
    return;
  }
  const std::uint32_t effectiveSerial = m_pointerEnterSerial != 0 ? m_pointerEnterSerial : serial;
  if (effectiveSerial == 0) {
    return;
  }
  // A null cursor surface hides the pointer over the focused surface. Forget the last shape so the
  // next setCursorShape on this enter serial is sent instead of deduplicated against a stale value.
  m_lastCursorShapeSerial = effectiveSerial;
  m_lastCursorShape = 0;
  wl_pointer_set_cursor(m_pointer, effectiveSerial, nullptr, 0, 0);
}

void WaylandSeatPlatform::forgetSurface(display::SurfaceHandle surface) noexcept {
  if (surface == nullptr) {
    return;
  }
  if (m_lastPointerSurface == surface) {
    if (m_cursorShapeDevice != nullptr && m_pointerEnterSerial != 0) {
      wp_cursor_shape_device_v1_set_shape(
          m_cursorShapeDevice, m_pointerEnterSerial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT
      );
    }
    m_lastPointerSurface = nullptr;
    m_pointerEnterSerial = 0;
    m_lastCursorShape = 0;
    m_lastCursorShapeSerial = 0;
    m_hasPointerPosition = false;
  }
  if (m_lastKeyboardSurface == surface) {
    m_lastKeyboardSurface = nullptr;
    m_xkb.stopKeyRepeat();
  }
  std::erase_if(m_pendingPointerEvents, [surface](const PointerEvent& event) { return event.surface == surface; });
  if (m_touchSurface == surface) {
    m_touchSurface = nullptr;
    m_activeTouchId = -1;
  }
  std::erase_if(m_pendingTouchEvents, [surface](const PointerEvent& event) { return event.surface == surface; });
}

void WaylandSeatPlatform::cleanup() {
  if (m_cursorShapeDevice != nullptr) {
    wp_cursor_shape_device_v1_destroy(m_cursorShapeDevice);
    m_cursorShapeDevice = nullptr;
  }
  if (m_pointer != nullptr) {
    wl_pointer_destroy(m_pointer);
    m_pointer = nullptr;
  }
  m_cursorShapeManager = nullptr;

  if (m_touch != nullptr) {
    wl_touch_destroy(m_touch);
    m_touch = nullptr;
  }
  m_activeTouchId = -1;
  m_touchSurface = nullptr;
  m_pendingTouchEvents.clear();

  m_xkb.cleanup();
  if (m_keyboard != nullptr) {
    wl_keyboard_destroy(m_keyboard);
    m_keyboard = nullptr;
  }
  m_xkb.stopKeyRepeat();
}

void WaylandSeatPlatform::handleSeatCapabilities(void* data, wl_seat* seat, std::uint32_t caps) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);

  const bool hasKeyboard = (caps & WL_SEAT_CAPABILITY_KEYBOARD) != 0;

  if (hasKeyboard && self->m_keyboard == nullptr) {
    self->m_xkb.ensureContext();
    self->m_keyboard = wl_seat_get_keyboard(seat);
    wl_keyboard_add_listener(self->m_keyboard, &kKeyboardListener, self);
    kLog.info("keyboard: bound");
  } else if (!hasKeyboard && self->m_keyboard != nullptr) {
    wl_keyboard_destroy(self->m_keyboard);
    self->m_keyboard = nullptr;
    kLog.info("keyboard: released");
  }

  const bool hasPointer = (caps & WL_SEAT_CAPABILITY_POINTER) != 0;

  if (hasPointer && self->m_pointer == nullptr) {
    self->m_pointer = wl_seat_get_pointer(seat);
    wl_pointer_add_listener(self->m_pointer, &kPointerListener, self);
    kLog.info("pointer: bound");

    if (self->m_cursorShapeManager != nullptr) {
      self->m_cursorShapeDevice = wp_cursor_shape_manager_v1_get_pointer(self->m_cursorShapeManager, self->m_pointer);
      kLog.info("pointer: cursor-shape-v1 available");
    }
  } else if (!hasPointer && self->m_pointer != nullptr) {
    if (self->m_cursorShapeDevice != nullptr) {
      wp_cursor_shape_device_v1_destroy(self->m_cursorShapeDevice);
      self->m_cursorShapeDevice = nullptr;
    }
    wl_pointer_destroy(self->m_pointer);
    self->m_pointer = nullptr;
    kLog.info("pointer: released");
  }

  const bool hasTouch = (caps & WL_SEAT_CAPABILITY_TOUCH) != 0;

  if (hasTouch && self->m_touch == nullptr) {
    self->m_touch = wl_seat_get_touch(seat);
    wl_touch_add_listener(self->m_touch, &kTouchListener, self);
    kLog.info("touch: bound");
  } else if (!hasTouch && self->m_touch != nullptr) {
    wl_touch_destroy(self->m_touch);
    self->m_touch = nullptr;
    self->m_activeTouchId = -1;
    self->m_touchSurface = nullptr;
    self->m_pendingTouchEvents.clear();
    kLog.info("touch: released");
  }
}

void WaylandSeatPlatform::handleSeatName(void* /*data*/, wl_seat* /*seat*/, const char* /*name*/) {}

void WaylandSeatPlatform::handlePointerEnter(
    void* data, wl_pointer* /*pointer*/, std::uint32_t serial, wl_surface* surface, std::int32_t sx, std::int32_t sy
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_lastSerial = serial;
  self->m_lastInputSource = InputSource::Pointer;
  self->m_lastPointerSurface = wayland::toSurfaceHandle(surface);
  self->m_pointerEnterSerial = serial;
  self->m_lastPointerX = wl_fixed_to_double(sx);
  self->m_lastPointerY = wl_fixed_to_double(sy);
  self->m_hasPointerPosition = true;
  self->m_pendingPointerEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Enter,
          .serial = serial,
          .surface = wayland::toSurfaceHandle(surface),
          .sx = self->m_lastPointerX,
          .sy = self->m_lastPointerY,
      }
  );
}

void WaylandSeatPlatform::handlePointerLeave(
    void* data, wl_pointer* /*pointer*/, std::uint32_t serial, wl_surface* surface
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (self->m_cursorShapeDevice != nullptr
      && self->m_pointerEnterSerial != 0
      && self->m_lastPointerSurface == wayland::toSurfaceHandle(surface)) {
    wp_cursor_shape_device_v1_set_shape(
        self->m_cursorShapeDevice, self->m_pointerEnterSerial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT
    );
  }
  self->m_lastSerial = serial;
  self->m_lastInputSource = InputSource::Pointer;
  self->m_lastPointerSurface = wayland::toSurfaceHandle(surface);
  self->m_pointerEnterSerial = 0;
  self->m_lastCursorShape = 0;
  self->m_lastCursorShapeSerial = 0;
  self->m_hasPointerPosition = false;
  self->m_pendingPointerEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Leave,
          .serial = serial,
          .surface = wayland::toSurfaceHandle(surface),
      }
  );
}

void WaylandSeatPlatform::handlePointerMotion(
    void* data, wl_pointer* /*pointer*/, std::uint32_t time, std::int32_t sx, std::int32_t sy
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_lastPointerX = wl_fixed_to_double(sx);
  self->m_lastPointerY = wl_fixed_to_double(sy);
  self->m_hasPointerPosition = true;
  self->m_pendingPointerEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Motion,
          .surface = self->m_lastPointerSurface,
          .sx = self->m_lastPointerX,
          .sy = self->m_lastPointerY,
          .time = time,
      }
  );
}

void WaylandSeatPlatform::handlePointerButton(
    void* data, wl_pointer* /*pointer*/, std::uint32_t serial, std::uint32_t time, std::uint32_t button,
    std::uint32_t state
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_lastSerial = serial;
  self->m_lastInputSource = InputSource::Pointer;
  if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
    self->m_xkb.resetCompose();
  }
  self->m_pendingPointerEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Button,
          .serial = serial,
          .surface = self->m_lastPointerSurface,
          .sx = self->m_hasPointerPosition ? self->m_lastPointerX : 0.0,
          .sy = self->m_hasPointerPosition ? self->m_lastPointerY : 0.0,
          .time = time,
          .button = button,
          .pressed = (state == WL_POINTER_BUTTON_STATE_PRESSED),
      }
  );
}

void WaylandSeatPlatform::handlePointerAxis(
    void* data, wl_pointer* /*pointer*/, std::uint32_t time, std::uint32_t axis, std::int32_t value
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  PointerEvent event{
      .type = PointerEvent::Type::Axis,
      .surface = self->m_lastPointerSurface,
      .sx = self->m_hasPointerPosition ? self->m_lastPointerX : 0.0,
      .sy = self->m_hasPointerPosition ? self->m_lastPointerY : 0.0,
      .time = time,
      .axis = axis,
      .axisSource = self->m_pendingAxisSource,
      .axisValue = wl_fixed_to_double(value),
      .axisGestureSerial = axis < self->m_axisGestureSerial.size() ? self->m_axisGestureSerial[axis] : 0,
  };

  // axis_discrete/axis_value120 arrive before the axis event they describe, and
  // the protocol couples each of them to exactly one axis event of the same
  // axis within the frame. Claim whatever was stashed for this axis.
  if (axis < self->m_pendingAxisDetents.size()) {
    AxisDetent& detent = self->m_pendingAxisDetents[axis];
    if (detent.valid) {
      event.axisDiscrete = detent.discrete;
      event.axisValue120 = detent.value120;
      event.axisLines = detent.lines;
      detent = {};
    }
  }

  self->m_pendingPointerEvents.push_back(event);
}

void WaylandSeatPlatform::handlePointerAxisSource(void* data, wl_pointer* /*pointer*/, std::uint32_t axisSource) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_pendingAxisSource = axisSource;
}

void WaylandSeatPlatform::handlePointerAxisStop(
    void* data, wl_pointer* /*pointer*/, std::uint32_t /*time*/, std::uint32_t axis
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (axis < self->m_axisGestureSerial.size()) {
    ++self->m_axisGestureSerial[axis];
  }
}

void WaylandSeatPlatform::handlePointerAxisDiscrete(
    void* data, wl_pointer* /*pointer*/, std::uint32_t axis, std::int32_t discrete
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (axis >= self->m_pendingAxisDetents.size()) {
    return;
  }
  AxisDetent& detent = self->m_pendingAxisDetents[axis];
  detent.valid = true;
  detent.discrete = discrete;
  if (detent.lines == 0.0F) {
    detent.lines = static_cast<float>(discrete);
  }
}

void WaylandSeatPlatform::handlePointerAxisValue120(
    void* data, wl_pointer* /*pointer*/, std::uint32_t axis, std::int32_t value120
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (axis >= self->m_pendingAxisDetents.size()) {
    return;
  }
  AxisDetent& detent = self->m_pendingAxisDetents[axis];
  detent.valid = true;
  detent.value120 = value120;
  detent.lines = static_cast<float>(value120) / kAxisValue120PerStep;
}

void WaylandSeatPlatform::handlePointerFrame(void* data, wl_pointer* /*pointer*/) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  std::vector<PointerEvent> events = std::move(self->m_pendingPointerEvents);
  self->m_pendingPointerEvents.clear();
  self->m_pendingAxisSource = 0;
  // Detents never carry across a frame; drop any the compositor left uncoupled.
  self->m_pendingAxisDetents.fill({});

  if (!self->m_pointerEventCallback) {
    return;
  }

  for (auto& event : events) {
    if (event.type == PointerEvent::Type::Axis
        && event.axisLines == 0.0F
        && (event.axisSource == WL_POINTER_AXIS_SOURCE_WHEEL || event.axisSource == WL_POINTER_AXIS_SOURCE_WHEEL_TILT)
        && event.axisValue != 0.0) {
      // Some compositors send wheel-source axis events without discrete/value120.
      // Normalize those legacy wheel deltas into logical wheel steps centrally.
      event.axisLines = static_cast<float>(event.axisValue / kLegacyWheelAxisUnitsPerStep);
    }

    switch (event.type) {
    case PointerEvent::Type::Enter:
    case PointerEvent::Type::Motion:
    case PointerEvent::Type::Button:
    case PointerEvent::Type::Axis:
      self->bumpUserActivity();
      break;
    case PointerEvent::Type::Leave:
      break;
    }
    if (event.type == PointerEvent::Type::Button && event.pressed) {
      InputDispatcher::notePointerPress();
    }
    self->m_pointerEventCallback(event);
  }
}

void WaylandSeatPlatform::handleTouchDown(
    void* data, wl_touch* /*touch*/, std::uint32_t serial, std::uint32_t time, wl_surface* surface, std::int32_t id,
    std::int32_t x, std::int32_t y
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (self->m_activeTouchId != -1) {
    return;
  }
  self->m_xkb.resetCompose();
  self->m_activeTouchId = id;
  self->m_touchSurface = wayland::toSurfaceHandle(surface);
  self->m_lastPointerSurface = wayland::toSurfaceHandle(surface);
  self->m_lastPointerX = wl_fixed_to_double(x);
  self->m_lastPointerY = wl_fixed_to_double(y);
  self->m_hasPointerPosition = true;
  self->m_lastSerial = serial;
  self->m_lastInputSource = InputSource::Touch;
  self->m_pendingTouchEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Enter,
          .serial = serial,
          .surface = wayland::toSurfaceHandle(surface),
          .sx = self->m_lastPointerX,
          .sy = self->m_lastPointerY,
          .time = time,
          .touch = true,
      }
  );
  self->m_pendingTouchEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Button,
          .serial = serial,
          .surface = wayland::toSurfaceHandle(surface),
          .sx = self->m_lastPointerX,
          .sy = self->m_lastPointerY,
          .time = time,
          .button = BTN_LEFT,
          .pressed = true,
          .touch = true,
      }
  );
}

void WaylandSeatPlatform::handleTouchUp(
    void* data, wl_touch* /*touch*/, std::uint32_t serial, std::uint32_t time, std::int32_t id
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (id != self->m_activeTouchId) {
    return;
  }
  self->m_lastSerial = serial;
  auto* surface = self->m_touchSurface;
  self->m_pendingTouchEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Button,
          .serial = serial,
          .surface = surface,
          .sx = self->m_lastPointerX,
          .sy = self->m_lastPointerY,
          .time = time,
          .button = BTN_LEFT,
          .pressed = false,
          .touch = true,
      }
  );
  self->m_pendingTouchEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Leave,
          .serial = serial,
          .surface = surface,
          .touch = true,
      }
  );
  self->m_activeTouchId = -1;
  self->m_touchSurface = nullptr;
  self->m_lastPointerSurface = nullptr;
  self->m_hasPointerPosition = false;
}

void WaylandSeatPlatform::handleTouchMotion(
    void* data, wl_touch* /*touch*/, std::uint32_t time, std::int32_t id, std::int32_t x, std::int32_t y
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (id != self->m_activeTouchId) {
    return;
  }
  self->m_lastPointerX = wl_fixed_to_double(x);
  self->m_lastPointerY = wl_fixed_to_double(y);
  self->m_pendingTouchEvents.push_back(
      PointerEvent{
          .type = PointerEvent::Type::Motion,
          .surface = self->m_touchSurface,
          .sx = self->m_lastPointerX,
          .sy = self->m_lastPointerY,
          .time = time,
          .touch = true,
      }
  );
}

void WaylandSeatPlatform::handleTouchFrame(void* data, wl_touch* /*touch*/) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  std::vector<PointerEvent> events = std::move(self->m_pendingTouchEvents);
  self->m_pendingTouchEvents.clear();

  if (!self->m_pointerEventCallback) {
    return;
  }

  for (const auto& event : events) {
    switch (event.type) {
    case PointerEvent::Type::Enter:
    case PointerEvent::Type::Motion:
    case PointerEvent::Type::Button:
    case PointerEvent::Type::Axis:
      self->bumpUserActivity();
      break;
    case PointerEvent::Type::Leave:
      break;
    }
    if (event.type == PointerEvent::Type::Button && event.pressed) {
      InputDispatcher::notePointerPress();
    }
    self->m_pointerEventCallback(event);
  }
}

void WaylandSeatPlatform::handleTouchCancel(void* data, wl_touch* /*touch*/) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  if (self->m_activeTouchId == -1) {
    return;
  }
  auto* surface = self->m_touchSurface;
  self->m_activeTouchId = -1;
  self->m_touchSurface = nullptr;
  self->m_lastPointerSurface = nullptr;
  self->m_hasPointerPosition = false;
  self->m_pendingTouchEvents.clear();

  if (self->m_pointerEventCallback) {
    self->bumpUserActivity();
    self->m_pointerEventCallback(
        PointerEvent{
            .type = PointerEvent::Type::Leave,
            .surface = surface,
            .touch = true,
        }
    );
  }
}

void WaylandSeatPlatform::handleKeyboardKeymap(
    void* data, wl_keyboard* /*keyboard*/, std::uint32_t format, int fd, std::uint32_t size
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);

  if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
    close(fd);
    return;
  }

  void* buf = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (buf == MAP_FAILED) {
    kLog.warn("keyboard: failed to mmap keymap");
    return;
  }

  self->m_xkb.loadKeymapFromString(static_cast<const char*>(buf), size);
  munmap(buf, size);
}

void WaylandSeatPlatform::handleKeyboardEnter(
    void* data, wl_keyboard* /*keyboard*/, std::uint32_t serial, wl_surface* surface, wl_array* /*keys*/
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_xkb.stopKeyRepeat();
  self->m_lastSerial = serial;
  self->m_lastKeyboardSurface = wayland::toSurfaceHandle(surface);
  const auto callback = self->m_keyboardFocusCallback;
  if (callback) {
    callback(wayland::toSurfaceHandle(surface), true);
  }
}

void WaylandSeatPlatform::handleKeyboardLeave(
    void* data, wl_keyboard* /*keyboard*/, std::uint32_t /*serial*/, wl_surface* surface
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_xkb.stopKeyRepeat();
  self->m_xkb.resetCompose();
  if (self->m_lastKeyboardSurface == wayland::toSurfaceHandle(surface)) {
    self->m_lastKeyboardSurface = nullptr;
  }
  const auto callback = self->m_keyboardFocusCallback;
  if (callback) {
    callback(wayland::toSurfaceHandle(surface), false);
  }
}

void WaylandSeatPlatform::handleKeyboardKey(
    void* data, wl_keyboard* /*keyboard*/, std::uint32_t serial, std::uint32_t /*time*/, std::uint32_t key,
    std::uint32_t state
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_lastSerial = serial;
  self->m_lastInputSource = InputSource::Keyboard;
  self->m_xkb.handleKey(key, state == WL_KEYBOARD_KEY_STATE_PRESSED);
}

void WaylandSeatPlatform::handleKeyboardModifiers(
    void* data, wl_keyboard* /*keyboard*/, std::uint32_t /*serial*/, std::uint32_t modsDepressed,
    std::uint32_t modsLatched, std::uint32_t modsLocked, std::uint32_t group
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_xkb.updateModifiers(modsDepressed, modsLatched, modsLocked, group);
}

void WaylandSeatPlatform::handleKeyboardRepeatInfo(
    void* data, wl_keyboard* /*keyboard*/, std::int32_t rate, std::int32_t delay
) {
  auto* self = static_cast<WaylandSeatPlatform*>(data);
  self->m_xkb.setRepeatInfo(rate, delay);
}

int WaylandSeatPlatform::repeatPollTimeoutMs() const { return m_xkb.repeatPollTimeoutMs(); }

void WaylandSeatPlatform::stopKeyRepeat() { m_xkb.stopKeyRepeat(); }

void WaylandSeatPlatform::repeatTick() { m_xkb.repeatTick(); }

std::string WaylandSeatPlatform::currentLayoutName() const { return m_xkb.currentLayoutName(); }

std::vector<std::string> WaylandSeatPlatform::layoutNames() const { return m_xkb.layoutNames(); }

std::uint32_t WaylandSeatPlatform::keyboardModifiers() const noexcept { return m_xkb.keyboardModifiers(); }

LockKeysState WaylandSeatPlatform::lockKeysState() const { return m_xkb.lockKeysState(); }
