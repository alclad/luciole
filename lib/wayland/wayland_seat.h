#pragma once

// Compatibility header: WaylandSeat is now the backend-neutral Seat facade
// (lib/display/seat.h) backed by a per-backend SeatPlatform. PointerEvent /
// KeyboardEvent / InputSource / LockKeysState live in display/input_event.h.
// Callers keep using the WaylandSeat name and the same public API.

#include "core/input/key_modifiers.h"
#include "display/handles.h"
#include "display/input_event.h"
#include "display/seat.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

using WaylandSeat = Seat;
