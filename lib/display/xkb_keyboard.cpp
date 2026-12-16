#include "display/xkb_keyboard.h"

#include "core/input/key_modifiers.h"
#include "core/input/shortcut_keysym.h"
#include "core/log.h"
#include "render/scene/input_dispatcher.h"

#include <algorithm>
#include <clocale>
#include <cstring>
#include <limits>
#include <utility>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon-names.h>
#include <xkbcommon/xkbcommon.h>

namespace {

  constexpr Logger kLog("seat");

} // namespace

XkbKeyboard::~XkbKeyboard() {
  cleanup();
  stopKeyRepeat();
}

void XkbKeyboard::setEventCallback(EventCallback callback) { m_eventCallback = std::move(callback); }

void XkbKeyboard::setModifiersCallback(ModifiersCallback callback) { m_modifiersCallback = std::move(callback); }

void XkbKeyboard::setLockKeysChangeCallback(LockKeysChangeCallback callback) {
  m_lockKeysChangeCallback = std::move(callback);
}

void XkbKeyboard::setLayoutChangeCallback(LayoutChangeCallback callback) {
  m_layoutChangeCallback = std::move(callback);
}

void XkbKeyboard::setActivityCallback(ActivityCallback callback) { m_activityCallback = std::move(callback); }

void XkbKeyboard::bumpActivity() {
  if (m_activityCallback) {
    m_activityCallback();
  }
}

void XkbKeyboard::ensureContext() {
  if (m_xkbContext == nullptr) {
    m_xkbContext = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  }
}

void XkbKeyboard::loadKeymapFromString(const char* data, std::size_t size) {
  if (size == m_xkbKeymapData.size() && std::memcmp(data, m_xkbKeymapData.data(), size) == 0) {
    return;
  }
  std::string keymapData(data, size);

  auto* keymap =
      xkb_keymap_new_from_string(m_xkbContext, data, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
  if (keymap == nullptr) {
    kLog.warn("keyboard: failed to compile keymap");
    return;
  }

  installKeymap(keymap, std::move(keymapData));
}

void XkbKeyboard::installKeymap(xkb_keymap* keymap, std::string keymapData) {
  auto* state = xkb_state_new(keymap);
  if (state == nullptr) {
    xkb_keymap_unref(keymap);
    kLog.warn("keyboard: failed to create xkb state");
    return;
  }

  if (m_xkbState != nullptr) {
    xkb_state_unref(m_xkbState);
  }
  if (m_xkbKeymap != nullptr) {
    xkb_keymap_unref(m_xkbKeymap);
  }
  m_xkbKeymap = keymap;
  m_xkbState = state;
  m_xkbKeymapData = std::move(keymapData);

  // (Re)create compose state for dead key / intl layout support
  if (m_composeState != nullptr) {
    xkb_compose_state_unref(m_composeState);
    m_composeState = nullptr;
  }
  if (m_composeTable != nullptr) {
    xkb_compose_table_unref(m_composeTable);
    m_composeTable = nullptr;
  }
  m_composeTable =
      xkb_compose_table_new_from_locale(m_xkbContext, setlocale(LC_CTYPE, nullptr), XKB_COMPOSE_COMPILE_NO_FLAGS);
  if (m_composeTable != nullptr) {
    m_composeState = xkb_compose_state_new(m_composeTable, XKB_COMPOSE_STATE_NO_FLAGS);
  }

  kLog.debug("keyboard: keymap loaded");
  notifyLayoutIfChanged();
}

void XkbKeyboard::setRepeatInfo(std::int32_t rate, std::int32_t delay) {
  m_repeatRate = rate;
  m_repeatDelayMs = delay;
}

void XkbKeyboard::handleKey(std::uint32_t key, bool pressed) {
  if (m_xkbState == nullptr || !m_eventCallback) {
    return;
  }

  const std::uint32_t xkbKeycode = key + 8; // evdev → XKB
  auto sym = static_cast<std::uint32_t>(xkb_state_key_get_one_sym(m_xkbState, xkbKeycode));
  auto utf32 = static_cast<std::uint32_t>(xkb_state_key_get_utf32(m_xkbState, xkbKeycode));

  const std::uint32_t mods = keyboardModifiers();

  // Feed through compose state for dead key / intl layout support
  if (pressed && m_composeState != nullptr) {
    xkb_compose_state_feed(m_composeState, static_cast<xkb_keysym_t>(sym));
    const auto status = xkb_compose_state_get_status(m_composeState);
    if (status == XKB_COMPOSE_COMPOSED) {
      sym = static_cast<std::uint32_t>(xkb_compose_state_get_one_sym(m_composeState));
      utf32 = static_cast<std::uint32_t>(xkb_keysym_to_utf32(static_cast<xkb_keysym_t>(sym)));
      xkb_compose_state_reset(m_composeState);
    } else if (status == XKB_COMPOSE_COMPOSING) {
      // Send dead key visual as preedit preview.
      // xkb_keysym_to_utf32 returns 0 for dead key syms, so get the keysym name,
      // strip the "dead_" prefix, and look up the base (spacing) keysym instead.
      utf32 = static_cast<std::uint32_t>(xkb_keysym_to_utf32(static_cast<xkb_keysym_t>(sym)));
      if (utf32 == 0) {
        char symName[64];
        if (xkb_keysym_get_name(static_cast<xkb_keysym_t>(sym), symName, sizeof(symName)) > 0) {
          constexpr const char kDeadPrefix[] = "dead_";
          if (std::strncmp(symName, kDeadPrefix, 5) == 0) {
            const xkb_keysym_t baseSym = xkb_keysym_from_name(symName + 5, XKB_KEYSYM_NO_FLAGS);
            if (baseSym != XKB_KEY_NoSymbol) {
              utf32 = static_cast<std::uint32_t>(xkb_keysym_to_utf32(baseSym));
            }
          }
        }
      }
      if (utf32 != 0) {
        bumpActivity();
        m_eventCallback(
            KeyboardEvent{
                .sym = sym,
                .utf32 = utf32,
                .key = key,
                .modifiers = mods,
                .pressed = true,
                .preedit = true,
            }
        );
      }
      return;
    } else if (status == XKB_COMPOSE_CANCELLED) {
      xkb_compose_state_reset(m_composeState);
    }
    // XKB_COMPOSE_NOTHING → pass through normally
  }

  // Prefer Latin letter for Ctrl/Alt/Super shortcuts (active layout may be non-Latin).
  if ((mods & (KeyMod::Ctrl | KeyMod::Alt | KeyMod::Super)) != 0) {
    if (const auto latin = input::latinShortcutKeysym(m_xkbKeymap, xkbKeycode); latin.has_value()) {
      sym = *latin;
    }
  }

  // Set up repeat state BEFORE dispatching, so the callback can authoritatively
  // cancel it via stopKeyRepeat() if the key press causes a state transition
  // (e.g. lockscreen unlock) that makes the held key irrelevant.
  const bool keyRepeats = m_xkbKeymap == nullptr || xkb_keymap_key_repeats(m_xkbKeymap, xkbKeycode) != 0;
  if (pressed && m_repeatRate > 0 && keyRepeats) {
    m_repeatKey =
        KeyboardEvent{.sym = sym, .utf32 = utf32, .key = key, .modifiers = mods, .pressed = true, .repeat = true};
    m_repeatActive = true;
    m_repeatInDelay = true;
    m_repeatNextFire = SteadyClock::now() + std::chrono::milliseconds(m_repeatDelayMs);
  } else if (!pressed && m_repeatKey.key == key) {
    m_repeatActive = false;
  }

  if (pressed) {
    InputDispatcher::noteKeyPress(sym);
  }
  bumpActivity();
  m_eventCallback(
      KeyboardEvent{
          .sym = sym,
          .utf32 = utf32,
          .key = key,
          .modifiers = mods,
          .pressed = pressed,
      }
  );
}

void XkbKeyboard::applyCoreModifiers(std::uint32_t coreMask) {
  if (m_xkbState == nullptr) {
    return;
  }
  // Core modifier bits map 1:1 to xkb modifier indices (Shift, Lock, Control,
  // Mod1..Mod5). Keep Lock/Mod2 as locked modifiers so CapsLock/NumLock still
  // affect symbol translation; the current layout group comes from the state.
  const std::uint32_t mask = coreMask & 0xffu;
  const std::uint32_t lockBits = (1u << 1) | (1u << 4);
  const std::uint32_t locked = mask & lockBits;
  const std::uint32_t depressed = mask & ~lockBits;
  const xkb_layout_index_t group = xkb_state_serialize_layout(m_xkbState, XKB_STATE_LAYOUT_EFFECTIVE);
  xkb_state_update_mask(m_xkbState, depressed, 0, locked, 0, 0, group);
}

void XkbKeyboard::updateModifiers(
    std::uint32_t modsDepressed, std::uint32_t modsLatched, std::uint32_t modsLocked, std::uint32_t group
) {
  if (m_xkbState != nullptr) {
    xkb_state_update_mask(m_xkbState, modsDepressed, modsLatched, modsLocked, 0, 0, group);
    if (m_modifiersCallback) {
      m_modifiersCallback(keyboardModifiers());
    }
  }
  if (m_lockKeysChangeCallback) {
    const LockKeysState current = lockKeysState();
    if (current != m_lastLockKeysState) {
      m_lastLockKeysState = current;
      m_lockKeysChangeCallback();
    }
  }
  notifyLayoutIfChanged();
}

void XkbKeyboard::resetCompose() {
  if (m_composeState != nullptr) {
    xkb_compose_state_reset(m_composeState);
  }
}

void XkbKeyboard::notifyLayoutIfChanged() {
  std::string current = currentLayoutName();
  if (current == m_lastLayoutName) {
    return;
  }
  m_lastLayoutName = std::move(current);
  if (m_layoutChangeCallback) {
    m_layoutChangeCallback();
  }
}

int XkbKeyboard::repeatPollTimeoutMs() const {
  if (!m_repeatActive || m_repeatRate <= 0) {
    return -1;
  }
  const auto now = SteadyClock::now();
  if (now >= m_repeatNextFire) {
    return 0;
  }
  const auto ms = std::chrono::ceil<std::chrono::milliseconds>(m_repeatNextFire - now).count();
  return static_cast<int>(std::min<long long>(ms, std::numeric_limits<int>::max()));
}

void XkbKeyboard::stopKeyRepeat() { m_repeatActive = false; }

void XkbKeyboard::repeatTick() {
  if (!m_repeatActive || m_repeatRate <= 0 || !m_eventCallback) {
    return;
  }
  const auto now = SteadyClock::now();
  if (now < m_repeatNextFire) {
    return;
  }
  InputDispatcher::noteKeyPress(m_repeatKey.sym);
  bumpActivity();
  m_eventCallback(m_repeatKey);
  m_repeatInDelay = false;
  const auto intervalMs = std::chrono::milliseconds(1000 / m_repeatRate);
  m_repeatNextFire = now + intervalMs;
}

std::string XkbKeyboard::currentLayoutName() const {
  if (m_xkbState == nullptr || m_xkbKeymap == nullptr) {
    return {};
  }

  const xkb_layout_index_t layout = xkb_state_serialize_layout(m_xkbState, XKB_STATE_LAYOUT_EFFECTIVE);
  if (layout == XKB_LAYOUT_INVALID) {
    return {};
  }

  const xkb_layout_index_t layoutCount = xkb_keymap_num_layouts(m_xkbKeymap);
  if (layout >= layoutCount) {
    return {};
  }

  const char* name = xkb_keymap_layout_get_name(m_xkbKeymap, layout);
  if (name == nullptr) {
    return {};
  }

  return name;
}

std::vector<std::string> XkbKeyboard::layoutNames() const {
  std::vector<std::string> layouts;
  if (m_xkbKeymap == nullptr) {
    return layouts;
  }

  const xkb_layout_index_t layoutCount = xkb_keymap_num_layouts(m_xkbKeymap);
  layouts.reserve(layoutCount);
  for (xkb_layout_index_t i = 0; i < layoutCount; ++i) {
    const char* name = xkb_keymap_layout_get_name(m_xkbKeymap, i);
    if (name != nullptr && name[0] != '\0') {
      layouts.emplace_back(name);
    }
  }

  return layouts;
}

std::uint32_t XkbKeyboard::keyboardModifiers() const noexcept {
  if (m_xkbState == nullptr) {
    return 0;
  }
  std::uint32_t mods = 0;
  if (xkb_state_mod_name_is_active(m_xkbState, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) {
    mods |= KeyMod::Shift;
  }
  if (xkb_state_mod_name_is_active(m_xkbState, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0) {
    mods |= KeyMod::Ctrl;
  }
  if (xkb_state_mod_name_is_active(m_xkbState, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0) {
    mods |= KeyMod::Alt;
  }
  if (xkb_state_mod_name_is_active(m_xkbState, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0) {
    mods |= KeyMod::Super;
  }
  return mods;
}

LockKeysState XkbKeyboard::lockKeysState() const {
  LockKeysState state{};
  if (m_xkbState == nullptr) {
    return state;
  }

  state.capsLock = xkb_state_led_name_is_active(m_xkbState, XKB_LED_NAME_CAPS) != 0;
  state.numLock = xkb_state_led_name_is_active(m_xkbState, XKB_LED_NAME_NUM) != 0;
  state.scrollLock = xkb_state_led_name_is_active(m_xkbState, XKB_LED_NAME_SCROLL) != 0;
  return state;
}

void XkbKeyboard::cleanup() {
  if (m_composeState != nullptr) {
    xkb_compose_state_unref(m_composeState);
    m_composeState = nullptr;
  }
  if (m_composeTable != nullptr) {
    xkb_compose_table_unref(m_composeTable);
    m_composeTable = nullptr;
  }
  if (m_xkbState != nullptr) {
    xkb_state_unref(m_xkbState);
    m_xkbState = nullptr;
  }
  if (m_xkbKeymap != nullptr) {
    xkb_keymap_unref(m_xkbKeymap);
    m_xkbKeymap = nullptr;
  }
  m_xkbKeymapData.clear();
  if (m_xkbContext != nullptr) {
    xkb_context_unref(m_xkbContext);
    m_xkbContext = nullptr;
  }
}
