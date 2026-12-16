#pragma once

// Compatibility header: WaylandConnection is now the backend-neutral display
// connection facade (lib/display/display_connection.h, also available as
// DisplayConnection) backed by a per-backend DisplayBackend. WaylandOutput /
// WaylandOutputMetadata live in display/display_output.h; the Wayland dispatch
// helper declarations stay below so existing callers compile unchanged.

#include "display/display_connection.h"
#include "display/display_output.h"
#include "display/handles.h"
#include "wayland/handle_cast.h"
#include "wayland/output_scale.h"
#include "wayland/wayland_extension.h"
#include "wayland/wayland_seat.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <poll.h>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

struct zxdg_output_manager_v1;
struct wp_cursor_shape_manager_v1;
struct xdg_activation_v1;
struct zwp_text_input_manager_v3;

namespace wayland {

  struct DispatchTarget {
    WaylandConnection* connection = nullptr;
    std::string_view role;
  };

  enum class DispatchStatus : std::uint8_t {
    Completed,
    TimedOut,
    PollFailed,
    ConnectionFailed,
  };

  struct [[nodiscard]] DispatchResult {
    DispatchStatus status = DispatchStatus::Completed;
    WaylandConnection* failedConnection = nullptr;
    std::string error;
  };

  DispatchResult dispatchUntil(
      std::span<const DispatchTarget> targets, std::chrono::steady_clock::time_point deadline,
      const std::function<bool()>& completed
  );

} // namespace wayland
