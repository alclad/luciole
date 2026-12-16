#pragma once

#include "display/input_event.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct xkb_compose_state;
struct xkb_compose_table;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;

// Backend-neutral xkbcommon keyboard engine shared by the Wayland and X11 seat
// platforms: keymap/state/compose management, key→event production (dead keys,
// Latin shortcut fallback), modifier/lock/layout queries, and client-side key
// repeat timing. Wayland feeds it the compositor's keymap buffer; X11 will feed
// an xkb_x11 keymap compiled from the server device.
class XkbKeyboard {
public:
  using EventCallback = std::function<void(const KeyboardEvent&)>;
  using ModifiersCallback = std::function<void(std::uint32_t modifiers)>;
  using LockKeysChangeCallback = std::function<void()>;
  using LayoutChangeCallback = std::function<void()>;
  // Invoked whenever a key event (including preedit previews and repeats) is
  // dispatched, so the owning seat can refresh its user-idle clock.
  using ActivityCallback = std::function<void()>;

  XkbKeyboard() = default;
  ~XkbKeyboard();

  XkbKeyboard(const XkbKeyboard&) = delete;
  XkbKeyboard& operator=(const XkbKeyboard&) = delete;

  void setEventCallback(EventCallback callback);
  void setModifiersCallback(ModifiersCallback callback);
  void setLockKeysChangeCallback(LockKeysChangeCallback callback);
  void setLayoutChangeCallback(LayoutChangeCallback callback);
  void setActivityCallback(ActivityCallback callback);

  // Creates the xkb context on first keyboard availability (Wayland seat capability).
  void ensureContext();
  // Loads an xkb text keymap (the wl_keyboard keymap mmap). Identical data is deduplicated.
  void loadKeymapFromString(const char* data, std::size_t size);
  // Installs an already-compiled keymap, taking ownership (X11: xkb_x11_keymap_new_from_device).
  void installKeymap(xkb_keymap* keymap, std::string keymapData);
  void setRepeatInfo(std::int32_t rate, std::int32_t delay);

  // Produces and dispatches one key event: compose feed, Latin shortcut fallback,
  // repeat arming, InputDispatcher note, activity bump. key is the raw Linux keycode.
  void handleKey(std::uint32_t key, bool pressed);
  // Applies the X11 core event state mask (modifier bits at the time of the event)
  // without a round trip, so queued key pairs keep the modifiers of their own event.
  void applyCoreModifiers(std::uint32_t coreMask);
  void updateModifiers(
      std::uint32_t modsDepressed, std::uint32_t modsLatched, std::uint32_t modsLocked, std::uint32_t group
  );
  void resetCompose();
  // Fired when the effective xkb layout name changes (group switch or new keymap).
  void notifyLayoutIfChanged();

  // Key repeat — driven by the platform's repeat poll source.
  int repeatPollTimeoutMs() const;
  void repeatTick();
  void stopKeyRepeat();

  std::string currentLayoutName() const;
  std::vector<std::string> layoutNames() const;
  // Live modifier mask from the xkb state, readable when no key event is in flight.
  std::uint32_t keyboardModifiers() const noexcept;
  LockKeysState lockKeysState() const;

  // Releases every xkb object. Idempotent; does not touch repeat state.
  void cleanup();

private:
  void bumpActivity();

  using SteadyClock = std::chrono::steady_clock;

  xkb_context* m_xkbContext = nullptr;
  xkb_keymap* m_xkbKeymap = nullptr;
  xkb_state* m_xkbState = nullptr;
  std::string m_xkbKeymapData;
  xkb_compose_table* m_composeTable = nullptr;
  xkb_compose_state* m_composeState = nullptr;
  EventCallback m_eventCallback;
  ModifiersCallback m_modifiersCallback;
  LockKeysChangeCallback m_lockKeysChangeCallback;
  LockKeysState m_lastLockKeysState;
  LayoutChangeCallback m_layoutChangeCallback;
  ActivityCallback m_activityCallback;
  std::string m_lastLayoutName;

  // Key repeat
  std::int32_t m_repeatRate = 0;    // chars/sec; 0 = no repeat
  std::int32_t m_repeatDelayMs = 0; // initial delay in ms
  KeyboardEvent m_repeatKey;
  bool m_repeatActive = false;
  bool m_repeatInDelay = false;
  SteadyClock::time_point m_repeatNextFire;
};
