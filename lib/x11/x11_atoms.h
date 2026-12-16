#pragma once

#include <xcb/xcb.h>

// Interned atom table for the X11 backend. Interned once at connect() with a
// batch of cookies so the whole table costs a single round trip.
struct X11Atoms {
  xcb_atom_t utf8String = XCB_ATOM_NONE;
  xcb_atom_t wmProtocols = XCB_ATOM_NONE;
  xcb_atom_t wmDeleteWindow = XCB_ATOM_NONE;
  xcb_atom_t wmName = XCB_ATOM_NONE;
  xcb_atom_t wmClass = XCB_ATOM_NONE;
  xcb_atom_t wmNormalHints = XCB_ATOM_NONE;
  xcb_atom_t wmTransientFor = XCB_ATOM_NONE;
  xcb_atom_t wmChangeState = XCB_ATOM_NONE;
  xcb_atom_t wmState = XCB_ATOM_NONE;

  xcb_atom_t netWmName = XCB_ATOM_NONE;
  xcb_atom_t netWmState = XCB_ATOM_NONE;
  xcb_atom_t netWmStateMaximizedVert = XCB_ATOM_NONE;
  xcb_atom_t netWmStateMaximizedHorz = XCB_ATOM_NONE;
  xcb_atom_t netWmStateFullscreen = XCB_ATOM_NONE;
  xcb_atom_t netWmStateModal = XCB_ATOM_NONE;
  xcb_atom_t netWmStateHidden = XCB_ATOM_NONE;
  xcb_atom_t netActiveWindow = XCB_ATOM_NONE;
  xcb_atom_t netWmMoveresize = XCB_ATOM_NONE;
  xcb_atom_t netWmWindowType = XCB_ATOM_NONE;
  xcb_atom_t netWmWindowTypeNormal = XCB_ATOM_NONE;
  xcb_atom_t netWmWindowTypeDialog = XCB_ATOM_NONE;
  xcb_atom_t netSupportingWmCheck = XCB_ATOM_NONE;
  xcb_atom_t netWmPid = XCB_ATOM_NONE;

  xcb_atom_t motifWmHints = XCB_ATOM_NONE;

  xcb_atom_t clipboard = XCB_ATOM_NONE;
  xcb_atom_t primary = XCB_ATOM_NONE;
  xcb_atom_t targets = XCB_ATOM_NONE;
  xcb_atom_t multiple = XCB_ATOM_NONE;
  xcb_atom_t incr = XCB_ATOM_NONE;

  void intern(xcb_connection_t* connection);
};
