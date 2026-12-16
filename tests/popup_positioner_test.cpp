#include "display/popup_positioner.h"
#include "display/protocol_constants.h"
#include "test_check.h"

#include <cstdint>
#include <print>

namespace {

  using display::computePopupPosition;
  using display::PositionerInput;
  using display::PositionerResult;

  // Anchor rectangle (10, 20, 100, 50), popup 30x40, no parent bounds.
  PositionerInput baseInput() {
    return PositionerInput{
        .anchorX = 10,
        .anchorY = 20,
        .anchorWidth = 100,
        .anchorHeight = 50,
        .width = 30,
        .height = 40,
        .anchor = XDG_POSITIONER_ANCHOR_NONE,
        .gravity = XDG_POSITIONER_GRAVITY_NONE,
        .constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_NONE,
        .offsetX = 0,
        .offsetY = 0,
        .parentWidth = 0,
        .parentHeight = 0,
    };
  }

  void expectPosition(const PositionerInput& in, std::int32_t x, std::int32_t y) {
    const PositionerResult result = computePopupPosition(in);
    TEST_CHECK(result.x == x);
    TEST_CHECK(result.y == y);
  }

  void testAnchorGravityCombos() {
    auto in = baseInput();
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    expectPosition(in, 10, 20);

    in.anchor = XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_TOP_LEFT;
    expectPosition(in, 80, 30);

    in.anchor = XDG_POSITIONER_ANCHOR_TOP_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_LEFT;
    expectPosition(in, 80, 20);

    in.anchor = XDG_POSITIONER_ANCHOR_BOTTOM_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_TOP_RIGHT;
    expectPosition(in, 10, 30);

    // Edge anchors center the anchor point on the edge; edge gravities center the popup.
    in.anchor = XDG_POSITIONER_ANCHOR_TOP;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM;
    expectPosition(in, 45, 20);

    in.anchor = XDG_POSITIONER_ANCHOR_BOTTOM;
    in.gravity = XDG_POSITIONER_GRAVITY_TOP;
    expectPosition(in, 45, 30);

    in.anchor = XDG_POSITIONER_ANCHOR_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_RIGHT;
    expectPosition(in, 10, 25);

    in.anchor = XDG_POSITIONER_ANCHOR_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_LEFT;
    expectPosition(in, 80, 25);

    // none/none centers the popup on the anchor rectangle's center.
    in.anchor = XDG_POSITIONER_ANCHOR_NONE;
    in.gravity = XDG_POSITIONER_GRAVITY_NONE;
    expectPosition(in, 45, 25);
  }

  void testOffset() {
    auto in = baseInput();
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.offsetX = 7;
    in.offsetY = -3;
    expectPosition(in, 17, 17);
  }

  void testOddSizeCentering() {
    auto in = baseInput();
    in.anchorX = 0;
    in.anchorY = 0;
    in.anchorWidth = 11;
    in.anchorHeight = 11;
    in.width = 5;
    in.height = 5;
    // Integer division truncates: anchor point (5, 5), half-size 2.
    expectPosition(in, 3, 3);
  }

  void testFlipX() {
    auto in = baseInput();
    in.anchorX = 150;
    in.anchorY = 10;
    in.anchorWidth = 40;
    in.anchorHeight = 20;
    in.width = 60;
    in.height = 30;
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X;
    in.parentWidth = 200;
    in.parentHeight = 200;
    // Unflipped x=190 overflows the 200-wide parent; flipped anchor/gravity place it left of the rect.
    expectPosition(in, 90, 10);

    // Flip that lands constrained again keeps the pre-flip position.
    in.anchorX = 40;
    in.anchorWidth = 20;
    in.width = 80;
    in.parentWidth = 100;
    in.parentHeight = 100;
    expectPosition(in, 60, 10);

    // No overflow: no flip.
    in.anchorX = 10;
    in.width = 30;
    expectPosition(in, 30, 10);
  }

  void testFlipY() {
    auto in = baseInput();
    in.anchorX = 10;
    in.anchorY = 80;
    in.anchorWidth = 20;
    in.anchorHeight = 15;
    in.width = 40;
    in.height = 30;
    in.anchor = XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y;
    in.parentWidth = 200;
    in.parentHeight = 100;
    // Unflipped y=95 overflows the 100-tall parent; flipped places it above the rect.
    expectPosition(in, 30, 50);

    // Flip that lands constrained again keeps the pre-flip position.
    in.anchorY = 20;
    in.height = 40;
    in.parentHeight = 50;
    expectPosition(in, 30, 35);
  }

  void testSlide() {
    auto in = baseInput();
    in.anchorX = 180;
    in.anchorY = 0;
    in.anchorWidth = 10;
    in.anchorHeight = 10;
    in.width = 50;
    in.height = 20;
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X;
    in.parentWidth = 200;
    in.parentHeight = 200;
    // x=190 overflows; slide clamps to parentWidth - width.
    expectPosition(in, 150, 0);

    // Negative x slides back to 0.
    in.anchorX = 0;
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_LEFT;
    expectPosition(in, 0, 0);

    // slide_y only: x stays unconstrained, y clamps.
    in.anchorX = 0;
    in.anchorY = 90;
    in.anchorWidth = 10;
    in.anchorHeight = 10;
    in.width = 20;
    in.height = 30;
    in.anchor = XDG_POSITIONER_ANCHOR_BOTTOM_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_LEFT;
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y;
    in.parentWidth = 200;
    in.parentHeight = 100;
    expectPosition(in, -20, 70);

    // A popup larger than the parent aligns to 0.
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X;
    in.anchorX = 10;
    in.anchorY = 10;
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_LEFT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.width = 150;
    in.parentWidth = 100;
    in.parentHeight = 100;
    expectPosition(in, 0, 10);
  }

  void testFlipThenSlide() {
    auto in = baseInput();
    in.anchorX = 50;
    in.anchorY = 0;
    in.anchorWidth = 20;
    in.anchorHeight = 10;
    in.width = 60;
    in.height = 20;
    in.anchor = XDG_POSITIONER_ANCHOR_TOP_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.constraintAdjustment =
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X;
    in.parentWidth = 120;
    in.parentHeight = 200;
    // x=70 overflows; flip to x=-10 is constrained too, so revert to 70, then slide to 60.
    expectPosition(in, 60, 0);

    // Centered gravity has no x component to invert: flip is a no-op, slide still clamps.
    in.anchorX = 180;
    in.anchorWidth = 30;
    in.width = 50;
    in.anchor = XDG_POSITIONER_ANCHOR_TOP;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM;
    in.parentWidth = 200;
    expectPosition(in, 150, 0);
  }

  void testUnconstrained() {
    auto in = baseInput();
    in.anchorX = 180;
    in.anchorY = 90;
    in.anchorWidth = 10;
    in.anchorHeight = 10;
    in.width = 50;
    in.height = 30;
    in.anchor = XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT;
    in.gravity = XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X
        | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X
        | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y;
    // parentWidth/Height 0: no bounds, no adjustments, even far outside any plausible parent.
    expectPosition(in, 190, 100);

    // With bounds but no adjustment bits the position is likewise untouched.
    in.parentWidth = 200;
    in.parentHeight = 100;
    in.constraintAdjustment = XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_NONE;
    expectPosition(in, 190, 100);
  }

} // namespace

int main() {
  testAnchorGravityCombos();
  testOffset();
  testOddSizeCentering();
  testFlipX();
  testFlipY();
  testSlide();
  testFlipThenSlide();
  testUnconstrained();
  std::println("popup positioner checks passed");
  return 0;
}
