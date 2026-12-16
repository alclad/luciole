#ifdef LUCIOLE_HAVE_X11

#include "clipboard/x11_text_clipboard.h"

#include "clipboard/file_payload.h"
#include "core/log.h"

#include <xcb/xcb.h>
#include <xcb/xfixes.h>

#include <glib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <utility>

namespace {
  constexpr Logger kLog("clipboard");
  constexpr std::size_t kTextLimit = 1024 * 1024;
  constexpr std::chrono::seconds kReadTimeout{5};
  constexpr std::chrono::seconds kIncrTimeout{30};
  // Upper bound on a single INCR chunk; also the size above which serving switches to INCR.
  constexpr std::size_t kMaxIncrChunk = 64 * 1024;
  constexpr std::uint32_t kPropertyWords = static_cast<std::uint32_t>((kTextLimit + 4096) / 4 + 1);

  using Callback = std::function<void(std::optional<std::string>)>;

  bool validUtf8(std::string_view text) {
    if (text.empty()) {
      return true;
    }
    return g_utf8_validate(text.data(), static_cast<gssize>(text.size()), nullptr) != FALSE;
  }

  std::string latin1ToUtf8(std::string_view bytes) {
    std::string out;
    out.reserve(bytes.size());
    for (const char raw : bytes) {
      const auto byte = static_cast<unsigned char>(raw);
      if (byte < 0x80) {
        out.push_back(static_cast<char>(byte));
      } else {
        out.push_back(static_cast<char>(0xC0 | (byte >> 6)));
        out.push_back(static_cast<char>(0x80 | (byte & 0x3F)));
      }
    }
    return out;
  }

  std::optional<std::string> utf8ToLatin1(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    const gchar* cursor = text.data();
    const gchar* end = cursor + text.size();
    while (cursor < end) {
      const gunichar ch = g_utf8_get_char_validated(cursor, static_cast<gssize>(end - cursor));
      if (ch == static_cast<gunichar>(-1) || ch == static_cast<gunichar>(-2) || ch > 0xFFu) {
        return std::nullopt;
      }
      out.push_back(static_cast<char>(ch));
      cursor = g_utf8_next_char(cursor);
    }
    return out;
  }

  std::optional<std::string> decodeClipboardText(std::string_view bytes, xcb_atom_t type, xcb_atom_t textAtom) {
    if (bytes.size() > kTextLimit) {
      return std::nullopt;
    }
    if (type == XCB_ATOM_STRING || (textAtom != XCB_ATOM_NONE && type == textAtom)) {
      if (!bytes.empty() && bytes.back() == '\0') {
        bytes.remove_suffix(1);
      }
    }
    if (bytes.contains('\0')) {
      return std::nullopt;
    }
    if (type == XCB_ATOM_STRING) {
      return latin1ToUtf8(bytes);
    }
    if (!validUtf8(bytes)) {
      return std::nullopt;
    }
    return std::string(bytes);
  }
} // namespace

struct luciole::X11TextClipboard::State {
  struct Atoms {
    xcb_atom_t clipboard = XCB_ATOM_NONE;
    xcb_atom_t targets = XCB_ATOM_NONE;
    xcb_atom_t timestamp = XCB_ATOM_NONE;
    xcb_atom_t incr = XCB_ATOM_NONE;
    xcb_atom_t utf8String = XCB_ATOM_NONE;
    xcb_atom_t text = XCB_ATOM_NONE;
    xcb_atom_t textPlainUtf8 = XCB_ATOM_NONE;
    xcb_atom_t textPlain = XCB_ATOM_NONE;
    xcb_atom_t uriList = XCB_ATOM_NONE;
    xcb_atom_t gnomeFiles = XCB_ATOM_NONE;
    xcb_atom_t kdeCut = XCB_ATOM_NONE;
    xcb_atom_t selectionProperty = XCB_ATOM_NONE;
  };
  struct Read {
    bool active = false;
    bool incr = false;
    bool autoCache = false;
    std::size_t targetIndex = 0;
    std::vector<xcb_atom_t> targets;
    xcb_atom_t property = XCB_ATOM_NONE;
    xcb_atom_t dataType = XCB_ATOM_NONE;
    std::string data;
    std::chrono::steady_clock::time_point deadline{};
    std::vector<Callback> callbacks;
  };
  struct Outgoing {
    xcb_window_t requestor = 0;
    xcb_atom_t property = XCB_ATOM_NONE;
    xcb_atom_t type = XCB_ATOM_NONE;
    std::string data;
    std::size_t offset = 0;
    std::chrono::steady_clock::time_point deadline{};
  };

  xcb_connection_t* m_connection = nullptr;
  xcb_window_t m_window = 0;
  std::uint8_t m_xfixesBase = 0;
  Atoms m_atoms;
  std::size_t m_incrThreshold = kMaxIncrChunk;

  bool m_ownsSelection = false;
  xcb_window_t m_externalOwner = 0;
  xcb_timestamp_t m_selectionTimestamp = 0;

  std::optional<std::string> m_ownedText;
  std::optional<FilePayload> m_files;
  std::optional<std::string> m_uriList;
  std::optional<std::string> m_gnomeFiles;
  std::string m_kdeCut;
  std::optional<std::string> m_text;

  std::uint64_t m_epoch = 0;
  std::optional<std::uint64_t> m_moving;
  std::function<void()> m_changed;

  Read m_read;
  std::vector<Outgoing> m_outgoing;

  bool initialize();
  void destroy();
  bool available() const;
  void dispatch();
  int pollTimeoutMs() const;

  void handleEvent(xcb_generic_event_t* event);
  void handleSelectionRequest(const xcb_selection_request_event_t* event);
  void handleSelectionNotify(const xcb_selection_notify_event_t* event);
  void handleSelectionClear(const xcb_selection_clear_event_t* event);
  void handlePropertyNotify(const xcb_property_notify_event_t* event);
  void handleXfixesSelection(const xcb_xfixes_selection_notify_event_t* event);

  void claimOwnership();
  void releaseOwnership();
  void applyOwner(xcb_window_t owner, bool force);
  xcb_window_t queryOwner();

  std::vector<Callback> abortRead();
  void startRead(bool autoCache);
  void sendConvertRequest();
  void tryNextTarget();
  void readProperty();
  void handleIncrChunk();
  void completeRead(std::optional<std::string> value);
  void handleTimeout();

  void sendNotify(const xcb_selection_request_event_t* request, xcb_atom_t property);
  void buildTargets(std::vector<std::uint32_t>& out) const;
  bool dataForTarget(xcb_atom_t target, std::string& data) const;
  void advanceOutgoing(std::size_t index);

  void notifyChanged();
  void publishText(std::string text);
  void publishFiles(FilePayload payload, std::string uriList, std::string gnome, std::string kdeCut);
  void clearOwnedContent();
};

bool luciole::X11TextClipboard::State::initialize() {
  m_connection = xcb_connect(nullptr, nullptr);
  if (m_connection == nullptr || xcb_connection_has_error(m_connection) != 0) {
    if (m_connection != nullptr) {
      xcb_disconnect(m_connection);
      m_connection = nullptr;
    }
    return false;
  }

  const xcb_setup_t* setup = xcb_get_setup(m_connection);
  xcb_screen_iterator_t iterator = xcb_setup_roots_iterator(setup);
  if (iterator.rem == 0) {
    destroy();
    return false;
  }
  const xcb_screen_t* screen = iterator.data;

  constexpr std::array<std::string_view, 12> names = {
      "CLIPBOARD",
      "TARGETS",
      "TIMESTAMP",
      "INCR",
      "UTF8_STRING",
      "TEXT",
      "text/plain;charset=utf-8",
      "text/plain",
      "text/uri-list",
      "x-special/gnome-copied-files",
      "application/x-kde-cutselection",
      "LUCIOLE_CLIPBOARD",
  };
  std::array<xcb_intern_atom_cookie_t, names.size()> cookies{};
  for (std::size_t i = 0; i < names.size(); ++i) {
    cookies[i] = xcb_intern_atom(m_connection, 0, static_cast<std::uint16_t>(names[i].size()), names[i].data());
  }
  std::array<xcb_atom_t, names.size()> atoms{};
  for (std::size_t i = 0; i < names.size(); ++i) {
    xcb_intern_atom_reply_t* reply = xcb_intern_atom_reply(m_connection, cookies[i], nullptr);
    if (reply != nullptr) {
      atoms[i] = reply->atom;
      free(reply);
    }
  }
  m_atoms.clipboard = atoms[0];
  m_atoms.targets = atoms[1];
  m_atoms.timestamp = atoms[2];
  m_atoms.incr = atoms[3];
  m_atoms.utf8String = atoms[4];
  m_atoms.text = atoms[5];
  m_atoms.textPlainUtf8 = atoms[6];
  m_atoms.textPlain = atoms[7];
  m_atoms.uriList = atoms[8];
  m_atoms.gnomeFiles = atoms[9];
  m_atoms.kdeCut = atoms[10];
  m_atoms.selectionProperty = atoms[11];
  if (m_atoms.clipboard == XCB_ATOM_NONE || m_atoms.targets == XCB_ATOM_NONE
      || m_atoms.incr == XCB_ATOM_NONE || m_atoms.selectionProperty == XCB_ATOM_NONE) {
    destroy();
    return false;
  }

  m_window = xcb_generate_id(m_connection);
  const std::uint32_t mask = XCB_CW_EVENT_MASK;
  const std::uint32_t values[] = {XCB_EVENT_MASK_PROPERTY_CHANGE};
  const xcb_void_cookie_t createCookie = xcb_create_window_checked(
      m_connection, 0, m_window, screen->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, mask,
      values
  );
  if (xcb_generic_error_t* error = xcb_request_check(m_connection, createCookie)) {
    kLog.warn("create clipboard window failed: X11 error {}", error->error_code);
    free(error);
    m_window = 0;
    destroy();
    return false;
  }

  const std::size_t maxRequestBytes = static_cast<std::size_t>(xcb_get_maximum_request_length(m_connection)) * 4;
  const std::size_t requestBudget = maxRequestBytes > 1024 ? maxRequestBytes - 1024 : 4096;
  m_incrThreshold = std::max<std::size_t>(1024, std::min(kMaxIncrChunk, requestBudget));

  const xcb_query_extension_reply_t* xfixes = xcb_get_extension_data(m_connection, &xcb_xfixes_id);
  if (xfixes != nullptr && xfixes->present != 0) {
    m_xfixesBase = xfixes->first_event;
    const xcb_xfixes_query_version_cookie_t versionCookie = xcb_xfixes_query_version(m_connection, 5, 0);
    if (xcb_xfixes_query_version_reply_t* version = xcb_xfixes_query_version_reply(m_connection, versionCookie, nullptr)) {
      free(version);
    }
    xcb_xfixes_select_selection_input(
        m_connection, m_window, m_atoms.clipboard,
        static_cast<std::uint32_t>(XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER)
            | static_cast<std::uint32_t>(XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_WINDOW_DESTROY)
            | static_cast<std::uint32_t>(XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_CLIENT_CLOSE)
    );
  }

  // Capture the current owner; events raised after select_selection_input are queued
  // for the main loop and reconciled idempotently there.
  const xcb_window_t owner = queryOwner();
  if (owner != 0 && owner != m_window) {
    applyOwner(owner, false);
  }
  xcb_flush(m_connection);
  return true;
}

void luciole::X11TextClipboard::State::destroy() {
  m_read = Read{};
  m_outgoing.clear();
  if (m_connection == nullptr) {
    return;
  }
  if (m_window != 0) {
    xcb_destroy_window(m_connection, m_window);
    m_window = 0;
  }
  xcb_flush(m_connection);
  xcb_disconnect(m_connection);
  m_connection = nullptr;
}

bool luciole::X11TextClipboard::State::available() const {
  return m_connection != nullptr && m_window != 0 && xcb_connection_has_error(m_connection) == 0;
}

void luciole::X11TextClipboard::State::notifyChanged() {
  if (!m_changed) {
    return;
  }
  auto callback = m_changed;
  callback();
}

xcb_window_t luciole::X11TextClipboard::State::queryOwner() {
  if (m_connection == nullptr || m_atoms.clipboard == XCB_ATOM_NONE) {
    return 0;
  }
  const xcb_get_selection_owner_cookie_t cookie = xcb_get_selection_owner(m_connection, m_atoms.clipboard);
  xcb_get_selection_owner_reply_t* reply = xcb_get_selection_owner_reply(m_connection, cookie, nullptr);
  if (reply == nullptr) {
    return 0;
  }
  const xcb_window_t owner = reply->owner;
  free(reply);
  return owner;
}

void luciole::X11TextClipboard::State::claimOwnership() {
  m_ownsSelection = true;
  m_externalOwner = 0;
  m_selectionTimestamp = 0;
  xcb_set_selection_owner(m_connection, m_window, m_atoms.clipboard, XCB_CURRENT_TIME);
  xcb_flush(m_connection);
}

void luciole::X11TextClipboard::State::releaseOwnership() {
  m_ownsSelection = false;
  m_externalOwner = 0;
  m_selectionTimestamp = 0;
  xcb_set_selection_owner(m_connection, XCB_NONE, m_atoms.clipboard, XCB_CURRENT_TIME);
  xcb_flush(m_connection);
}

void luciole::X11TextClipboard::State::clearOwnedContent() {
  m_ownedText.reset();
  m_files.reset();
  m_uriList.reset();
  m_gnomeFiles.reset();
  m_kdeCut.clear();
  m_text.reset();
}

void luciole::X11TextClipboard::State::applyOwner(xcb_window_t owner, bool force) {
  if (m_connection == nullptr) {
    return;
  }
  if (owner == m_window) {
    return;
  }
  if (!force && owner == m_externalOwner && !m_ownsSelection) {
    if (owner != 0 && !m_text && !m_read.active) {
      startRead(true);
    }
    return;
  }

  auto waiting = abortRead();
  m_ownsSelection = false;
  clearOwnedContent();
  m_externalOwner = owner;
  ++m_epoch;
  m_moving.reset();

  for (auto& callback : waiting) {
    callback(std::nullopt);
  }
  notifyChanged();

  if (m_connection != nullptr && !m_ownsSelection && m_externalOwner == owner && owner != 0 && !m_read.active) {
    startRead(true);
  }
}

std::vector<Callback> luciole::X11TextClipboard::State::abortRead() {
  auto callbacks = std::move(m_read.callbacks);
  m_read = Read{};
  return callbacks;
}

void luciole::X11TextClipboard::State::startRead(bool autoCache) {
  if (m_read.active || m_connection == nullptr || m_ownsSelection || m_externalOwner == 0
      || m_externalOwner == m_window) {
    return;
  }
  m_read = Read{};
  m_read.active = true;
  m_read.autoCache = autoCache;
  m_read.deadline = std::chrono::steady_clock::now() + kReadTimeout;
  const std::array<xcb_atom_t, 4> chain = {
      m_atoms.utf8String, m_atoms.textPlainUtf8, XCB_ATOM_STRING, m_atoms.textPlain,
  };
  for (const xcb_atom_t atom : chain) {
    if (atom != XCB_ATOM_NONE && std::find(m_read.targets.begin(), m_read.targets.end(), atom) == m_read.targets.end()) {
      m_read.targets.push_back(atom);
    }
  }
  if (m_read.targets.empty()) {
    completeRead(std::nullopt);
    return;
  }
  sendConvertRequest();
}

void luciole::X11TextClipboard::State::sendConvertRequest() {
  if (!m_read.active) {
    return;
  }
  if (m_read.targetIndex >= m_read.targets.size()) {
    completeRead(std::nullopt);
    return;
  }
  m_read.incr = false;
  m_read.data.clear();
  m_read.dataType = XCB_ATOM_NONE;
  m_read.property = m_atoms.selectionProperty;
  m_read.deadline = std::chrono::steady_clock::now() + kReadTimeout;
  xcb_delete_property(m_connection, m_window, m_atoms.selectionProperty);
  xcb_convert_selection(
      m_connection, m_window, m_atoms.clipboard, m_read.targets[m_read.targetIndex], m_atoms.selectionProperty,
      XCB_CURRENT_TIME
  );
  xcb_flush(m_connection);
}

void luciole::X11TextClipboard::State::tryNextTarget() {
  if (!m_read.active) {
    return;
  }
  ++m_read.targetIndex;
  if (m_read.targetIndex >= m_read.targets.size()) {
    completeRead(std::nullopt);
    return;
  }
  sendConvertRequest();
}

void luciole::X11TextClipboard::State::readProperty() {
  if (!m_read.active) {
    return;
  }
  const xcb_get_property_cookie_t cookie =
      xcb_get_property(m_connection, 1, m_window, m_read.property, XCB_GET_PROPERTY_TYPE_ANY, 0, kPropertyWords);
  xcb_get_property_reply_t* reply = xcb_get_property_reply(m_connection, cookie, nullptr);
  if (reply == nullptr) {
    tryNextTarget();
    return;
  }
  const xcb_atom_t type = reply->type;
  const std::uint8_t format = reply->format;
  const int length = xcb_get_property_value_length(reply);
  const bool bytesAfter = reply->bytes_after != 0;
  if (type == m_atoms.incr) {
    m_read.incr = true;
    m_read.data.clear();
    m_read.dataType = XCB_ATOM_NONE;
    m_read.deadline = std::chrono::steady_clock::now() + kReadTimeout;
    free(reply);
    return;
  }
  if (type == XCB_ATOM_NONE || format != 8) {
    free(reply);
    tryNextTarget();
    return;
  }
  if (bytesAfter || length < 0 || static_cast<std::size_t>(length) > kTextLimit) {
    free(reply);
    completeRead(std::nullopt);
    return;
  }
  std::string bytes(
      reinterpret_cast<const char*>(xcb_get_property_value(reply)), static_cast<std::size_t>(length)
  );
  free(reply);
  auto decoded = decodeClipboardText(bytes, type, m_atoms.text);
  if (!decoded) {
    tryNextTarget();
    return;
  }
  completeRead(std::move(*decoded));
}

void luciole::X11TextClipboard::State::handleIncrChunk() {
  if (!m_read.active || !m_read.incr) {
    return;
  }
  const xcb_get_property_cookie_t cookie =
      xcb_get_property(m_connection, 1, m_window, m_read.property, XCB_GET_PROPERTY_TYPE_ANY, 0, kPropertyWords);
  xcb_get_property_reply_t* reply = xcb_get_property_reply(m_connection, cookie, nullptr);
  if (reply == nullptr) {
    completeRead(std::nullopt);
    return;
  }
  const xcb_atom_t type = reply->type;
  const std::uint8_t format = reply->format;
  const int length = xcb_get_property_value_length(reply);
  const bool bytesAfter = reply->bytes_after != 0;
  if (format != 8 || bytesAfter || length < 0) {
    free(reply);
    completeRead(std::nullopt);
    return;
  }
  if (length == 0) {
    free(reply);
    const xcb_atom_t dataType = m_read.dataType != XCB_ATOM_NONE ? m_read.dataType : static_cast<xcb_atom_t>(XCB_ATOM_STRING);
    auto decoded = decodeClipboardText(m_read.data, dataType, m_atoms.text);
    completeRead(std::move(decoded));
    return;
  }
  if (m_read.data.size() + static_cast<std::size_t>(length) > kTextLimit) {
    free(reply);
    completeRead(std::nullopt);
    return;
  }
  if (m_read.dataType == XCB_ATOM_NONE) {
    m_read.dataType = type;
  }
  const auto* value = reinterpret_cast<const char*>(xcb_get_property_value(reply));
  m_read.data.append(value, static_cast<std::size_t>(length));
  m_read.deadline = std::chrono::steady_clock::now() + kReadTimeout;
  free(reply);
}

void luciole::X11TextClipboard::State::completeRead(std::optional<std::string> value) {
  if (!m_read.active) {
    return;
  }
  auto callbacks = std::move(m_read.callbacks);
  const bool autoCache = m_read.autoCache;
  m_read = Read{};
  if (value) {
    m_text = *value;
  } else if (autoCache) {
    m_text.reset();
  }
  for (auto& callback : callbacks) {
    callback(value);
  }
}

void luciole::X11TextClipboard::State::sendNotify(const xcb_selection_request_event_t* request, xcb_atom_t property) {
  xcb_selection_notify_event_t notify{};
  notify.response_type = XCB_SELECTION_NOTIFY;
  notify.time = request->time;
  notify.requestor = request->requestor;
  notify.selection = request->selection;
  notify.target = request->target;
  notify.property = property;
  xcb_send_event(
      m_connection, 0, request->requestor, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char*>(&notify)
  );
}

void luciole::X11TextClipboard::State::buildTargets(std::vector<std::uint32_t>& out) const {
  const auto add = [&out](xcb_atom_t atom) {
    if (atom == XCB_ATOM_NONE) {
      return;
    }
    if (std::find(out.begin(), out.end(), static_cast<std::uint32_t>(atom)) == out.end()) {
      out.push_back(static_cast<std::uint32_t>(atom));
    }
  };
  add(m_atoms.targets);
  if (m_selectionTimestamp != 0 && m_atoms.timestamp != XCB_ATOM_NONE) {
    add(m_atoms.timestamp);
  }
  if (m_files) {
    add(m_atoms.uriList);
    add(m_atoms.gnomeFiles);
    add(m_atoms.kdeCut);
    add(m_atoms.textPlainUtf8);
    add(m_atoms.textPlain);
  } else if (m_ownedText) {
    add(m_atoms.utf8String);
    add(m_atoms.textPlainUtf8);
    add(m_atoms.textPlain);
    add(m_atoms.text);
    add(XCB_ATOM_STRING);
  }
}

bool luciole::X11TextClipboard::State::dataForTarget(xcb_atom_t target, std::string& data) const {
  if (m_files) {
    if (target == m_atoms.uriList && m_uriList) {
      data = *m_uriList;
      return true;
    }
    if (target == m_atoms.gnomeFiles && m_gnomeFiles) {
      data = *m_gnomeFiles;
      return true;
    }
    if (target == m_atoms.kdeCut && m_atoms.kdeCut != XCB_ATOM_NONE) {
      data = m_kdeCut;
      return true;
    }
    if ((target == m_atoms.textPlainUtf8 || target == m_atoms.textPlain) && m_uriList) {
      data = *m_uriList;
      return true;
    }
    return false;
  }
  if (m_ownedText) {
    if (target == m_atoms.utf8String || target == m_atoms.textPlainUtf8 || target == m_atoms.textPlain
        || target == m_atoms.text) {
      data = *m_ownedText;
      return true;
    }
    if (target == XCB_ATOM_STRING) {
      auto latin = utf8ToLatin1(*m_ownedText);
      if (!latin) {
        return false;
      }
      data = std::move(*latin);
      return true;
    }
  }
  return false;
}

void luciole::X11TextClipboard::State::advanceOutgoing(std::size_t index) {
  Outgoing& out = m_outgoing[index];
  if (out.offset < out.data.size()) {
    const std::size_t chunk = std::min(out.data.size() - out.offset, m_incrThreshold);
    xcb_change_property(
        m_connection, XCB_PROP_MODE_REPLACE, out.requestor, out.property, out.type, 8,
        static_cast<std::uint32_t>(chunk), out.data.data() + out.offset
    );
    out.offset += chunk;
    out.deadline = std::chrono::steady_clock::now() + kIncrTimeout;
    xcb_flush(m_connection);
    return;
  }
  // A zero-length property marks the end of the INCR stream.
  xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, out.requestor, out.property, out.type, 8, 0, "");
  xcb_flush(m_connection);
  m_outgoing.erase(m_outgoing.begin() + static_cast<std::ptrdiff_t>(index));
}

void luciole::X11TextClipboard::State::handleSelectionRequest(const xcb_selection_request_event_t* event) {
  if (event->owner != m_window || event->selection != m_atoms.clipboard || !m_ownsSelection) {
    sendNotify(event, XCB_ATOM_NONE);
    xcb_flush(m_connection);
    return;
  }
  const xcb_atom_t property = event->property != XCB_ATOM_NONE ? event->property : event->target;
  if (property == XCB_ATOM_NONE) {
    sendNotify(event, XCB_ATOM_NONE);
    xcb_flush(m_connection);
    return;
  }
  if (event->target == m_atoms.targets) {
    std::vector<std::uint32_t> targets;
    buildTargets(targets);
    xcb_change_property(
        m_connection, XCB_PROP_MODE_REPLACE, event->requestor, property, XCB_ATOM_ATOM, 32,
        static_cast<std::uint32_t>(targets.size()), targets.data()
    );
    sendNotify(event, property);
    xcb_flush(m_connection);
    return;
  }
  if (event->target == m_atoms.timestamp && m_atoms.timestamp != XCB_ATOM_NONE && m_selectionTimestamp != 0) {
    const std::uint32_t stamp = static_cast<std::uint32_t>(m_selectionTimestamp);
    xcb_change_property(
        m_connection, XCB_PROP_MODE_REPLACE, event->requestor, property, XCB_ATOM_INTEGER, 32, 1, &stamp
    );
    sendNotify(event, property);
    xcb_flush(m_connection);
    return;
  }
  std::string data;
  if (!dataForTarget(event->target, data)) {
    sendNotify(event, XCB_ATOM_NONE);
    xcb_flush(m_connection);
    return;
  }
  if (!data.empty() && data.size() > m_incrThreshold) {
    const auto size = static_cast<std::uint32_t>(data.size() & 0xFFFFFFFFu);
    xcb_change_property(
        m_connection, XCB_PROP_MODE_REPLACE, event->requestor, property, m_atoms.incr, 32, 1, &size
    );
    const std::uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(m_connection, event->requestor, XCB_CW_EVENT_MASK, &mask);
    m_outgoing.push_back(
        Outgoing{
            .requestor = event->requestor,
            .property = property,
            .type = event->target,
            .data = std::move(data),
            .offset = 0,
            .deadline = std::chrono::steady_clock::now() + kIncrTimeout,
        }
    );
    sendNotify(event, property);
    xcb_flush(m_connection);
    return;
  }
  xcb_change_property(
      m_connection, XCB_PROP_MODE_REPLACE, event->requestor, property, event->target, 8,
      static_cast<std::uint32_t>(data.size()), data.data()
  );
  sendNotify(event, property);
  xcb_flush(m_connection);
}

void luciole::X11TextClipboard::State::handleSelectionNotify(const xcb_selection_notify_event_t* event) {
  if (!m_read.active || event->requestor != m_window || event->selection != m_atoms.clipboard) {
    return;
  }
  if (event->property == XCB_ATOM_NONE) {
    tryNextTarget();
    return;
  }
  m_read.property = event->property;
  readProperty();
}

void luciole::X11TextClipboard::State::handleSelectionClear(const xcb_selection_clear_event_t* event) {
  if (event->owner != m_window || (event->selection != XCB_ATOM_NONE && event->selection != m_atoms.clipboard)
      || !m_ownsSelection) {
    return;
  }
  // A stale clear can arrive after we already re-claimed the selection; trust the server.
  const xcb_window_t owner = queryOwner();
  if (owner == m_window) {
    return;
  }
  applyOwner(owner, true);
}

void luciole::X11TextClipboard::State::handlePropertyNotify(const xcb_property_notify_event_t* event) {
  if (event->window == m_window) {
    if (m_read.active && m_read.incr && event->state == XCB_PROPERTY_NEW_VALUE && event->atom == m_read.property
        && m_read.property != XCB_ATOM_NONE) {
      handleIncrChunk();
    }
    return;
  }
  if (event->state != XCB_PROPERTY_DELETE) {
    return;
  }
  for (std::size_t i = 0; i < m_outgoing.size(); ++i) {
    if (m_outgoing[i].requestor == event->window && m_outgoing[i].property == event->atom) {
      advanceOutgoing(i);
      return;
    }
  }
}

void luciole::X11TextClipboard::State::handleXfixesSelection(const xcb_xfixes_selection_notify_event_t* event) {
  if (event->selection != m_atoms.clipboard || event->window != m_window) {
    return;
  }
  if (event->owner == m_window) {
    const xcb_timestamp_t stamp = event->selection_timestamp != 0 ? event->selection_timestamp : event->timestamp;
    if (stamp != 0) {
      m_selectionTimestamp = stamp;
    }
    return;
  }
  if (m_ownsSelection) {
    const xcb_window_t owner = queryOwner();
    if (owner == m_window) {
      return;
    }
    applyOwner(owner, false);
    return;
  }
  applyOwner(event->owner, false);
}

void luciole::X11TextClipboard::State::handleEvent(xcb_generic_event_t* event) {
  const std::uint8_t type = event->response_type & 0x7f;
  if (m_xfixesBase != 0 && type == m_xfixesBase + XCB_XFIXES_SELECTION_NOTIFY) {
    handleXfixesSelection(reinterpret_cast<const xcb_xfixes_selection_notify_event_t*>(event));
    return;
  }
  switch (type) {
  case XCB_SELECTION_REQUEST:
    handleSelectionRequest(reinterpret_cast<const xcb_selection_request_event_t*>(event));
    break;
  case XCB_SELECTION_NOTIFY:
    handleSelectionNotify(reinterpret_cast<const xcb_selection_notify_event_t*>(event));
    break;
  case XCB_SELECTION_CLEAR:
    handleSelectionClear(reinterpret_cast<const xcb_selection_clear_event_t*>(event));
    break;
  case XCB_PROPERTY_NOTIFY:
    handlePropertyNotify(reinterpret_cast<const xcb_property_notify_event_t*>(event));
    break;
  default:
    break;
  }
}

void luciole::X11TextClipboard::State::handleTimeout() {
  const auto now = std::chrono::steady_clock::now();
  if (m_read.active && now >= m_read.deadline) {
    completeRead(std::nullopt);
  }
  for (std::size_t i = 0; i < m_outgoing.size();) {
    if (now >= m_outgoing[i].deadline) {
      m_outgoing.erase(m_outgoing.begin() + static_cast<std::ptrdiff_t>(i));
    } else {
      ++i;
    }
  }
}

void luciole::X11TextClipboard::State::dispatch() {
  if (m_connection == nullptr) {
    return;
  }
  while (xcb_generic_event_t* event = xcb_poll_for_event(m_connection)) {
    handleEvent(event);
    free(event);
  }
  handleTimeout();
  if (m_connection != nullptr) {
    xcb_flush(m_connection);
  }
}

int luciole::X11TextClipboard::State::pollTimeoutMs() const {
  if (m_connection == nullptr) {
    return -1;
  }
  std::optional<std::chrono::steady_clock::time_point> earliest;
  if (m_read.active) {
    earliest = m_read.deadline;
  }
  for (const auto& outgoing : m_outgoing) {
    if (!earliest || outgoing.deadline < *earliest) {
      earliest = outgoing.deadline;
    }
  }
  if (!earliest) {
    return -1;
  }
  const auto now = std::chrono::steady_clock::now();
  if (*earliest <= now) {
    return 0;
  }
  const auto ms = std::chrono::ceil<std::chrono::milliseconds>(*earliest - now).count();
  if (ms >= std::numeric_limits<int>::max()) {
    return std::numeric_limits<int>::max();
  }
  return static_cast<int>(ms);
}

void luciole::X11TextClipboard::State::publishText(std::string text) {
  auto waiting = abortRead();
  m_ownedText = std::move(text);
  m_files.reset();
  m_uriList.reset();
  m_gnomeFiles.reset();
  m_kdeCut.clear();
  m_text = m_ownedText;
  ++m_epoch;
  m_moving.reset();
  claimOwnership();
  for (auto& callback : waiting) {
    callback(std::nullopt);
  }
  notifyChanged();
}

void luciole::X11TextClipboard::State::publishFiles(
    FilePayload payload, std::string uriList, std::string gnome, std::string kdeCut
) {
  auto waiting = abortRead();
  m_ownedText.reset();
  m_files = std::move(payload);
  m_uriList = std::move(uriList);
  m_gnomeFiles = std::move(gnome);
  m_kdeCut = std::move(kdeCut);
  m_text = m_uriList;
  ++m_epoch;
  m_moving.reset();
  claimOwnership();
  for (auto& callback : waiting) {
    callback(std::nullopt);
  }
  notifyChanged();
}

// ── X11TextClipboard facade ──────────────────────────────────────────────────

luciole::X11TextClipboard::X11TextClipboard() : m_state(std::make_unique<State>()) {
  if (!m_state->initialize()) {
    kLog.warn("X11 clipboard unavailable");
  }
}

luciole::X11TextClipboard::~X11TextClipboard() {
  if (m_state) {
    m_state->destroy();
  }
}

bool luciole::X11TextClipboard::available() const { return m_state && m_state->available(); }

std::optional<std::string> luciole::X11TextClipboard::clipboardText() {
  return m_state ? m_state->m_text : std::nullopt;
}

void luciole::X11TextClipboard::setClipboardText(std::string text) {
  if (!available() || text.size() > kTextLimit || text.contains('\0') || !validUtf8(text)) {
    return;
  }
  m_state->publishText(std::move(text));
}

void luciole::X11TextClipboard::requestClipboardText(std::function<void(std::optional<std::string>)> callback) {
  if (!callback) {
    return;
  }
  if (!available()) {
    callback(std::nullopt);
    return;
  }
  auto& state = *m_state;
  // Reconcile with the server before answering: a selection change may have arrived
  // after this paste was triggered but before the clipboard connection was drained.
  if (!state.m_ownsSelection) {
    const xcb_window_t owner = state.queryOwner();
    if (owner != state.m_window) {
      state.applyOwner(owner, false);
    }
  }
  if (state.m_ownsSelection) {
    callback(state.m_text);
    return;
  }
  if (state.m_externalOwner == 0) {
    callback(std::nullopt);
    return;
  }
  if (!state.m_read.active && state.m_text) {
    callback(state.m_text);
    return;
  }
  state.m_read.callbacks.push_back(std::move(callback));
  if (!state.m_read.active) {
    state.startRead(false);
  }
}

bool luciole::X11TextClipboard::setFiles(FilePayload payload) {
  if (!available()) {
    return false;
  }
  auto uriList = encodeFilePayload(payload, kUriListMime);
  if (!uriList) {
    return false;
  }
  auto gnome = encodeFilePayload(payload, kGnomeFilesMime);
  if (!gnome) {
    return false;
  }
  auto kdeCut = encodeFilePayload(payload, kKdeCutMime);
  if (!kdeCut) {
    return false;
  }
  m_state->publishFiles(
      std::move(payload), std::move(*uriList), std::move(*gnome), std::move(*kdeCut)
  );
  return true;
}

bool luciole::X11TextClipboard::hasFiles() const {
  if (!m_state || !m_state->m_files || m_state->m_files->locations.empty()) {
    return false;
  }
  return !(m_state->m_moving && *m_state->m_moving == m_state->m_epoch);
}

bool luciole::X11TextClipboard::hasImage() const { return false; }

bool luciole::X11TextClipboard::isCut(const Location& location) const {
  return m_state && m_state->m_files && m_state->m_files->cut
      && std::ranges::contains(m_state->m_files->locations, location);
}

void luciole::X11TextClipboard::requestFiles(std::function<void(std::optional<ClipboardFiles>)> callback) {
  if (!callback) {
    return;
  }
  if (!available()) {
    callback(std::nullopt);
    return;
  }
  auto& state = *m_state;
  if (!state.m_ownsSelection) {
    const xcb_window_t owner = state.queryOwner();
    if (owner != state.m_window) {
      state.applyOwner(owner, false);
    }
  }
  if (!hasFiles()) {
    callback(std::nullopt);
    return;
  }
  callback(ClipboardFiles{*state.m_files, state.m_epoch});
}

void luciole::X11TextClipboard::requestImage(std::function<void(std::optional<ClipboardImage>)> callback) {
  if (callback) {
    callback(std::nullopt);
  }
}

bool luciole::X11TextClipboard::claimMove(std::uint64_t revision) {
  if (!available() || revision != m_state->m_epoch || (m_state->m_moving && *m_state->m_moving == revision)) {
    return false;
  }
  m_state->m_moving = revision;
  m_state->notifyChanged();
  return true;
}

void luciole::X11TextClipboard::finishMove(
    const ClipboardFiles& selection, const std::vector<TransferResult>& results
) {
  if (!m_state || !m_state->m_moving || *m_state->m_moving != selection.revision) {
    return;
  }
  auto& state = *m_state;
  state.m_moving.reset();
  if (state.m_epoch != selection.revision) {
    state.notifyChanged();
    return;
  }
  auto remaining = remainingCutFiles(selection.payload, results);
  if (remaining.locations.size() == selection.payload.locations.size()) {
    state.notifyChanged();
    return;
  }
  if (remaining.locations.empty()) {
    state.releaseOwnership();
    state.clearOwnedContent();
    ++state.m_epoch;
    state.notifyChanged();
    return;
  }
  auto uriList = encodeFilePayload(remaining, kUriListMime);
  auto gnome = encodeFilePayload(remaining, kGnomeFilesMime);
  auto kdeCut = encodeFilePayload(remaining, kKdeCutMime);
  if (!uriList || !gnome || !kdeCut) {
    state.releaseOwnership();
    state.clearOwnedContent();
    ++state.m_epoch;
    state.notifyChanged();
    return;
  }
  state.m_files = remaining;
  state.m_uriList = std::move(*uriList);
  state.m_gnomeFiles = std::move(*gnome);
  state.m_kdeCut = std::move(*kdeCut);
  state.m_text = state.m_uriList;
  ++state.m_epoch;
  state.claimOwnership();
  state.notifyChanged();
}

void luciole::X11TextClipboard::keyboardFocusEntered() {
  if (!available()) {
    return;
  }
  auto& state = *m_state;
  if (!state.m_ownsSelection) {
    const xcb_window_t owner = state.queryOwner();
    if (owner != state.m_window) {
      state.applyOwner(owner, false);
    }
  }
  if (!state.m_ownsSelection && state.m_externalOwner != 0 && !state.m_text && !state.m_read.active) {
    state.startRead(true);
  }
}

void luciole::X11TextClipboard::setChangedCallback(std::function<void()> callback) {
  if (m_state) {
    m_state->m_changed = std::move(callback);
  }
}

bool luciole::X11TextClipboard::startDrag(
    FilePayload, display::SurfaceHandle, std::uint32_t, const LoadedImageFile*, std::function<void()>,
    std::optional<DragAction>, std::function<void(std::optional<DragAction>)>
) {
  return false;
}

bool luciole::X11TextClipboard::startDeferredDrag(
    DeferredFileDrag, display::SurfaceHandle, std::uint32_t, const LoadedImageFile*, std::function<void()>,
    std::function<void(std::optional<DragAction>)>, std::function<void(bool)>
) {
  return false;
}

const luciole::FilePayload* luciole::X11TextClipboard::dragFiles() const { return nullptr; }

void luciole::X11TextClipboard::refreshDrag() {}

void luciole::X11TextClipboard::cancelDrag(bool) {}

void luciole::X11TextClipboard::setDropCallbacks(
    std::function<FileDropTarget(display::SurfaceHandle, float, float)>, std::function<void()>
) {}

int luciole::X11TextClipboard::pollTimeoutMs() const { return m_state ? m_state->pollTimeoutMs() : -1; }

void luciole::X11TextClipboard::doAddPollFds(std::vector<pollfd>& fds) {
  if (m_state && m_state->m_connection != nullptr) {
    fds.push_back(pollfd{
        .fd = xcb_get_file_descriptor(m_state->m_connection),
        .events = POLLIN,
        .revents = 0,
    });
  }
}

void luciole::X11TextClipboard::dispatch(const std::vector<pollfd>&, std::size_t) {
  if (m_state) {
    m_state->dispatch();
  }
}

#endif // LUCIOLE_HAVE_X11
