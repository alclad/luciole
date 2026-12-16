#pragma once

#include <cstdint>

namespace display {

  struct WindowGeometry {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    bool operator==(const WindowGeometry&) const = default;
  };

  struct WindowResizeEdges {
    bool left = false;
    bool right = false;
    bool top = false;
    bool bottom = false;
  };

  // Client-side interactive move/resize geometry for backends that fall back
  // when no window manager handles _NET_WM_MOVERESIZE. Offsets are pointer
  // deltas in root/screen coordinates from the drag start.
  WindowGeometry movedWindowGeometry(const WindowGeometry& start, std::int32_t dx, std::int32_t dy);
  WindowGeometry resizedWindowGeometry(
      const WindowGeometry& start, const WindowResizeEdges& edges, std::int32_t dx, std::int32_t dy,
      std::uint32_t minWidth, std::uint32_t minHeight
  );

} // namespace display
