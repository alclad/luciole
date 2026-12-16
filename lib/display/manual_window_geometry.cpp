#include "display/manual_window_geometry.h"

#include <algorithm>

namespace display {

  WindowGeometry movedWindowGeometry(const WindowGeometry& start, std::int32_t dx, std::int32_t dy) {
    WindowGeometry result = start;
    result.x += dx;
    result.y += dy;
    return result;
  }

  WindowGeometry resizedWindowGeometry(
      const WindowGeometry& start, const WindowResizeEdges& edges, std::int32_t dx, std::int32_t dy,
      std::uint32_t minWidth, std::uint32_t minHeight
  ) {
    WindowGeometry result = start;
    const std::int32_t minimumWidth = static_cast<std::int32_t>(std::max<std::uint32_t>(1, minWidth));
    const std::int32_t minimumHeight = static_cast<std::int32_t>(std::max<std::uint32_t>(1, minHeight));
    std::int32_t width = static_cast<std::int32_t>(start.width);
    std::int32_t height = static_cast<std::int32_t>(start.height);
    if (edges.right) {
      width += dx;
    }
    if (edges.left) {
      width -= dx;
    }
    if (edges.bottom) {
      height += dy;
    }
    if (edges.top) {
      height -= dy;
    }
    width = std::max(width, minimumWidth);
    height = std::max(height, minimumHeight);
    result.width = static_cast<std::uint32_t>(width);
    result.height = static_cast<std::uint32_t>(height);
    if (edges.left) {
      result.x = start.x + static_cast<std::int32_t>(start.width) - width;
    }
    if (edges.top) {
      result.y = start.y + static_cast<std::int32_t>(start.height) - height;
    }
    return result;
  }

} // namespace display
