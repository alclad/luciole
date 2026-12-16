#include "display/popup_positioner.h"

#include "display/protocol_constants.h"

#include <algorithm>

namespace display {

  namespace {

    // Anchor/gravity decomposed per axis. "Center" covers none/edge-center values:
    // the anchor point sits at the rectangle's center on that axis, and the popup
    // is centered on the anchor point.
    enum class SideX : std::uint8_t { Left, Center, Right };
    enum class SideY : std::uint8_t { Top, Center, Bottom };

    SideX anchorSideX(std::uint32_t anchor) {
      switch (anchor) {
      case XDG_POSITIONER_ANCHOR_LEFT:
      case XDG_POSITIONER_ANCHOR_TOP_LEFT:
      case XDG_POSITIONER_ANCHOR_BOTTOM_LEFT:
        return SideX::Left;
      case XDG_POSITIONER_ANCHOR_RIGHT:
      case XDG_POSITIONER_ANCHOR_TOP_RIGHT:
      case XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT:
        return SideX::Right;
      default:
        return SideX::Center;
      }
    }

    SideY anchorSideY(std::uint32_t anchor) {
      switch (anchor) {
      case XDG_POSITIONER_ANCHOR_TOP:
      case XDG_POSITIONER_ANCHOR_TOP_LEFT:
      case XDG_POSITIONER_ANCHOR_TOP_RIGHT:
        return SideY::Top;
      case XDG_POSITIONER_ANCHOR_BOTTOM:
      case XDG_POSITIONER_ANCHOR_BOTTOM_LEFT:
      case XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT:
        return SideY::Bottom;
      default:
        return SideY::Center;
      }
    }

    SideX gravitySideX(std::uint32_t gravity) {
      switch (gravity) {
      case XDG_POSITIONER_GRAVITY_LEFT:
      case XDG_POSITIONER_GRAVITY_TOP_LEFT:
      case XDG_POSITIONER_GRAVITY_BOTTOM_LEFT:
        return SideX::Left;
      case XDG_POSITIONER_GRAVITY_RIGHT:
      case XDG_POSITIONER_GRAVITY_TOP_RIGHT:
      case XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT:
        return SideX::Right;
      default:
        return SideX::Center;
      }
    }

    SideY gravitySideY(std::uint32_t gravity) {
      switch (gravity) {
      case XDG_POSITIONER_GRAVITY_TOP:
      case XDG_POSITIONER_GRAVITY_TOP_LEFT:
      case XDG_POSITIONER_GRAVITY_TOP_RIGHT:
        return SideY::Top;
      case XDG_POSITIONER_GRAVITY_BOTTOM:
      case XDG_POSITIONER_GRAVITY_BOTTOM_LEFT:
      case XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT:
        return SideY::Bottom;
      default:
        return SideY::Center;
      }
    }

    SideX invert(SideX side) {
      switch (side) {
      case SideX::Left:
        return SideX::Right;
      case SideX::Right:
        return SideX::Left;
      default:
        return SideX::Center;
      }
    }

    SideY invert(SideY side) {
      switch (side) {
      case SideY::Top:
        return SideY::Bottom;
      case SideY::Bottom:
        return SideY::Top;
      default:
        return SideY::Center;
      }
    }

    std::int32_t anchorPointX(const PositionerInput& in, SideX side) {
      switch (side) {
      case SideX::Left:
        return in.anchorX;
      case SideX::Right:
        return in.anchorX + in.anchorWidth;
      default:
        return in.anchorX + in.anchorWidth / 2;
      }
    }

    std::int32_t anchorPointY(const PositionerInput& in, SideY side) {
      switch (side) {
      case SideY::Top:
        return in.anchorY;
      case SideY::Bottom:
        return in.anchorY + in.anchorHeight;
      default:
        return in.anchorY + in.anchorHeight / 2;
      }
    }

    // Gravity names the direction the popup extends from the anchor point: with
    // gravity Right the popup's left edge sits on the anchor point, with Left its
    // right edge, and centered gravity centers the popup on it.
    std::int32_t placeX(std::int32_t anchorPoint, SideX gravity, std::uint32_t width, std::int32_t offset) {
      const auto w = static_cast<std::int32_t>(width);
      switch (gravity) {
      case SideX::Left:
        return anchorPoint - w + offset;
      case SideX::Right:
        return anchorPoint + offset;
      default:
        return anchorPoint - w / 2 + offset;
      }
    }

    std::int32_t placeY(std::int32_t anchorPoint, SideY gravity, std::uint32_t height, std::int32_t offset) {
      const auto h = static_cast<std::int32_t>(height);
      switch (gravity) {
      case SideY::Top:
        return anchorPoint - h + offset;
      case SideY::Bottom:
        return anchorPoint + offset;
      default:
        return anchorPoint - h / 2 + offset;
      }
    }

    bool constrainedX(std::int32_t x, std::uint32_t width, std::int32_t parentWidth) {
      return x < 0 || x + static_cast<std::int32_t>(width) > parentWidth;
    }

    bool constrainedY(std::int32_t y, std::uint32_t height, std::int32_t parentHeight) {
      return y < 0 || y + static_cast<std::int32_t>(height) > parentHeight;
    }

    std::int32_t slideX(std::int32_t x, std::uint32_t width, std::int32_t parentWidth) {
      const auto w = static_cast<std::int32_t>(width);
      if (w >= parentWidth) {
        return 0;
      }
      return std::clamp(x, 0, parentWidth - w);
    }

    std::int32_t slideY(std::int32_t y, std::uint32_t height, std::int32_t parentHeight) {
      const auto h = static_cast<std::int32_t>(height);
      if (h >= parentHeight) {
        return 0;
      }
      return std::clamp(y, 0, parentHeight - h);
    }

  } // namespace

  PositionerResult computePopupPosition(const PositionerInput& in) {
    const SideX anchorX = anchorSideX(in.anchor);
    const SideY anchorY = anchorSideY(in.anchor);
    const SideX gravityX = gravitySideX(in.gravity);
    const SideY gravityY = gravitySideY(in.gravity);

    std::int32_t x = placeX(anchorPointX(in, anchorX), gravityX, in.width, in.offsetX);
    std::int32_t y = placeY(anchorPointY(in, anchorY), gravityY, in.height, in.offsetY);

    // Constraint adjustments apply per axis only when that parent extent is known,
    // in xdg-shell precedence order: flip_x, flip_y, slide_x, slide_y.
    if (in.parentWidth > 0) {
      if ((in.constraintAdjustment & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X) != 0
          && constrainedX(x, in.width, in.parentWidth)) {
        const std::int32_t flipped =
            placeX(anchorPointX(in, invert(anchorX)), invert(gravityX), in.width, in.offsetX);
        // A flip that lands constrained again keeps the pre-flip position.
        if (!constrainedX(flipped, in.width, in.parentWidth)) {
          x = flipped;
        }
      }
      if ((in.constraintAdjustment & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X) != 0) {
        x = slideX(x, in.width, in.parentWidth);
      }
    }
    if (in.parentHeight > 0) {
      if ((in.constraintAdjustment & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y) != 0
          && constrainedY(y, in.height, in.parentHeight)) {
        const std::int32_t flipped =
            placeY(anchorPointY(in, invert(anchorY)), invert(gravityY), in.height, in.offsetY);
        if (!constrainedY(flipped, in.height, in.parentHeight)) {
          y = flipped;
        }
      }
      if ((in.constraintAdjustment & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y) != 0) {
        y = slideY(y, in.height, in.parentHeight);
      }
    }

    return PositionerResult{.x = x, .y = y};
  }

} // namespace display
