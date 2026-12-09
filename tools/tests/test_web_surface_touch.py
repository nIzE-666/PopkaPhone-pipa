import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SURFACE_SRC = (ROOT / "shell/app/web_surface.cpp").read_text(encoding="utf-8")
ROUTER_SRC = (ROOT / "shell/touch/client_touch_router.cpp").read_text(encoding="utf-8")
TOUCH = SURFACE_SRC.split("void WebSurface::touchEvent(", 1)[1].split("void WebSurface::resetTouch()", 1)[0]


class WebSurfaceTouchTest(unittest.TestCase):
    def test_web_surface_delegates_to_client_touch_router_with_native_fallback(self):
        self.assertIn("m_touchRouter->handleTouchEvent(event)", TOUCH)
        self.assertIn("QWaylandQuickShellSurfaceItem::touchEvent(event);", TOUCH)

    def test_router_supports_native_wl_touch_and_kinetic_pointer_shim(self):
        self.assertIn("Mode::NativeWaylandTouch", ROUTER_SRC)
        self.assertIn("Mode::KineticPointerShim", ROUTER_SRC)
        self.assertIn("m_scroller.advance(nowNs)", ROUTER_SRC)
        self.assertIn("onLongPressTimeout", ROUTER_SRC)

    def test_wheel_sends_directly_to_wayland_seat_without_qwheelevent(self):
        self.assertNotIn("QWheelEvent wheel(", TOUCH)
        self.assertNotIn("wheelEvent(", TOUCH)
        self.assertIn("wl_pointer_send_axis(resource->handle, tsMs, WL_POINTER_AXIS_HORIZONTAL_SCROLL, fixedX);", ROUTER_SRC)
        self.assertIn("wl_pointer_send_axis(resource->handle, tsMs, WL_POINTER_AXIS_VERTICAL_SCROLL, fixedY);", ROUTER_SRC)
        self.assertIn("wl_fixed_from_double(", ROUTER_SRC)
        self.assertIn("flushWaylandDisplay();", ROUTER_SRC)

    def test_scroll_speed_scales_both_axes_in_subpixel_steps_with_vsync_fling_ticker(self):
        self.assertIn("const qreal speed = qreal(m_scrollSpeedPercent) / 100.0;", ROUTER_SRC)
        self.assertIn("const QPointF deltaSteps = delta * speed * qreal(kSubpixelStepsPerUnit);", ROUTER_SRC)
        self.assertIn("const QPointF scaled = deltaSteps + m_scrollRemainder;", ROUTER_SRC)
        self.assertIn("m_scrollRemainder = scaled - QPointF(steps);", ROUTER_SRC)
        self.assertIn("m_scrollRemainder = {};", ROUTER_SRC)
        self.assertIn("class ClientTouchRouter::FlingTicker final : public QAbstractAnimation", ROUTER_SRC)
        self.assertIn("Mode::PointerShimNoFling", ROUTER_SRC)

    def test_hover_and_synthesized_mouse_suppressed_during_touch(self):
        self.assertIn("void WebSurface::hoverMoveEvent(QHoverEvent *event)", SURFACE_SRC)
        self.assertIn("isTouchActive()", SURFACE_SRC)
        self.assertIn("Qt::MouseEventNotSynthesized", SURFACE_SRC)

    def test_tablet_scroll_speed_is_saved_and_bound_to_app_windows(self):
        desktop_dir = ROOT / "shell/app/qml/desktop"
        desktop = (desktop_dir / "Desktop.qml").read_text(encoding="utf-8")
        settings = desktop.split("id: screenSettings", 1)[1].split("\n    }", 1)[0]
        self.assertIn("property int touchScrollSpeed: 35", settings)
        self.assertIn("touchScrollSpeed: DeskStyle.tablet ? screenSettings.touchScrollSpeed : 100", desktop)
        window = (desktop_dir / "game/GameWindow.qml").read_text(encoding="utf-8")
        self.assertIn("property alias touchScrollSpeed: view.touchScrollSpeed", window)
        page = (desktop_dir / "settings/TabletScreenPage.qml").read_text(encoding="utf-8")
        self.assertIn("value: sw.screen.touchScrollSpeed", page)
        self.assertIn("sw.screen.touchScrollSpeed = value", page)

    def test_cancel_and_ungrab_clear_the_gesture(self):
        self.assertIn("if (type == QEvent::TouchCancel)", ROUTER_SRC)
        ungrab = SURFACE_SRC.split("void WebSurface::touchUngrabEvent()", 1)[1].split("}", 1)[0]
        self.assertIn("cancelActiveTouch();", ungrab)
        self.assertNotIn("sendMousePressEvent", ungrab)
        self.assertNotIn("sendMouseReleaseEvent", ungrab)


if __name__ == "__main__":
    unittest.main()
