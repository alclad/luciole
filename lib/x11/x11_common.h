#pragma once

#include "core/log.h"

#include <xcb/xcb.h>

#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace x11 {

  constexpr Logger kLog("x11");

  inline xcb_atom_t internAtom(xcb_connection_t* connection, std::string_view name) {
    const xcb_intern_atom_cookie_t cookie =
        xcb_intern_atom(connection, 0, static_cast<std::uint16_t>(name.size()), name.data());
    xcb_intern_atom_reply_t* reply = xcb_intern_atom_reply(connection, cookie, nullptr);
    if (reply == nullptr) {
      return XCB_ATOM_NONE;
    }
    const xcb_atom_t atom = reply->atom;
    free(reply);
    return atom;
  }

  // Logs (does not throw on) a protocol error for a void request. X11 errors are
  // asynchronous; checking the cookie surfaces them at a known call site.
  inline void checkRequest(xcb_connection_t* connection, xcb_void_cookie_t cookie, std::string_view context) {
    xcb_generic_error_t* error = xcb_request_check(connection, cookie);
    if (error != nullptr) {
      kLog.warn("{}: X11 error {} (seq {})", context, error->error_code, error->sequence);
      free(error);
    }
  }

  // Sends a format-32 client message to `destination` with event.window set to
  // `window`. EWMH/ICCCM requests to the root window (move/resize, state changes,
  // activation, WM_CHANGE_STATE) identify the client window in event.window while
  // the message itself is delivered to the root.
  inline void sendClientMessage(
      xcb_connection_t* connection, xcb_window_t destination, xcb_window_t window, xcb_atom_t type,
      std::uint32_t data0, std::uint32_t data1, std::uint32_t data2, std::uint32_t data3, std::uint32_t data4
  ) {
    xcb_client_message_event_t event{};
    event.response_type = XCB_CLIENT_MESSAGE;
    event.format = 32;
    event.window = window;
    event.type = type;
    event.data.data32[0] = data0;
    event.data.data32[1] = data1;
    event.data.data32[2] = data2;
    event.data.data32[3] = data3;
    event.data.data32[4] = data4;
    xcb_send_event(
        connection, 0, destination,
        XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
        reinterpret_cast<const char*>(&event)
    );
  }

} // namespace x11
