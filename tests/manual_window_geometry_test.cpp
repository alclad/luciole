#include "display/manual_window_geometry.h"
#include "test_check.h"

#include <print>

namespace {

  using display::movedWindowGeometry;
  using display::resizedWindowGeometry;
  using display::WindowGeometry;
  using display::WindowResizeEdges;

  constexpr WindowGeometry kStart{.x = 100, .y = 200, .width = 300, .height = 400};

  void expectGeometry(const WindowGeometry& actual, const WindowGeometry& expected) {
    TEST_CHECK(actual.x == expected.x);
    TEST_CHECK(actual.y == expected.y);
    TEST_CHECK(actual.width == expected.width);
    TEST_CHECK(actual.height == expected.height);
  }

  void testMove() {
    expectGeometry(movedWindowGeometry(kStart, 10, -20), WindowGeometry{.x = 110, .y = 180, .width = 300, .height = 400});
    expectGeometry(movedWindowGeometry(kStart, -100, 50), WindowGeometry{.x = 0, .y = 250, .width = 300, .height = 400});
  }

  void testResizeEdges() {
    expectGeometry(
        resizedWindowGeometry(kStart, {.right = true, .bottom = true}, 50, 30, 100, 100),
        WindowGeometry{.x = 100, .y = 200, .width = 350, .height = 430}
    );
    expectGeometry(
        resizedWindowGeometry(kStart, {.left = true, .top = true}, -40, -25, 100, 100),
        WindowGeometry{.x = 60, .y = 175, .width = 340, .height = 425}
    );
    expectGeometry(
        resizedWindowGeometry(kStart, {.left = true, .bottom = true}, 50, -20, 100, 100),
        WindowGeometry{.x = 150, .y = 200, .width = 250, .height = 380}
    );
    // Edges not selected ignore the matching delta component.
    expectGeometry(
        resizedWindowGeometry(kStart, {.right = true}, 25, 999, 100, 100),
        WindowGeometry{.x = 100, .y = 200, .width = 325, .height = 400}
    );
    expectGeometry(
        resizedWindowGeometry(kStart, {}, 25, 25, 100, 100),
        kStart
    );
  }

  void testResizeClampsToMinimum() {
    // Dragging the left edge right past the minimum keeps the right edge fixed.
    expectGeometry(
        resizedWindowGeometry(kStart, {.left = true}, 150, 0, 200, 100),
        WindowGeometry{.x = 200, .y = 200, .width = 200, .height = 400}
    );
    // Dragging the top edge down past the minimum keeps the bottom edge fixed.
    expectGeometry(
        resizedWindowGeometry(kStart, {.top = true}, 0, 300, 100, 250),
        WindowGeometry{.x = 100, .y = 350, .width = 300, .height = 250}
    );
    // A zero minimum still clamps to at least one pixel.
    expectGeometry(
        resizedWindowGeometry(kStart, {.right = true, .bottom = true}, -1000, -1000, 0, 0),
        WindowGeometry{.x = 100, .y = 200, .width = 1, .height = 1}
    );
  }

} // namespace

int main() {
  testMove();
  testResizeEdges();
  testResizeClampsToMinimum();
  std::println("manual window geometry checks passed");
  return 0;
}
