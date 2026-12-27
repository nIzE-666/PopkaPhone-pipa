import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CPP = shutil.which("g++") or shutil.which("clang++") or shutil.which("c++")

TOUCH_CPP_HARNESS = r"""
#include "touch_resampler.cpp"
#include "velocity_tracker.cpp"
#include "palm_rejector.cpp"
#include "spline_scroller.cpp"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>

using namespace naomi::touch;

namespace {

bool approx(float a, float b, float eps = 1e-3f)
{
    return std::fabs(a - b) <= eps;
}

int64_t g_mockVsyncNs = 0;
int64_t g_mockPeriodNs = 8'333'333;

void mockVsync(int64_t *lastVsyncNs, int64_t *periodNs)
{
    *lastVsyncNs = g_mockVsyncNs;
    *periodNs = g_mockPeriodNs;
}

void test_panel_rotation_and_spsc_ring()
{
    // Xiaomi Pad 6 (pipa): 1800x2880 physical panel, DPR 2.0 -> 900x1440 portrait / 1440x900 landscape
    float w = 0, h = 0;
    logicalSizeForRotation(1800.0f, 2880.0f, 0, 2.0f, w, h);
    assert(approx(w, 900.0f) && approx(h, 1440.0f));
    logicalSizeForRotation(1800.0f, 2880.0f, 90, 2.0f, w, h);
    assert(approx(w, 1440.0f) && approx(h, 900.0f));
    logicalSizeForRotation(1800.0f, 2880.0f, 180, 2.0f, w, h);
    assert(approx(w, 900.0f) && approx(h, 1440.0f));
    logicalSizeForRotation(1800.0f, 2880.0f, 270, 2.0f, w, h);
    assert(approx(w, 1440.0f) && approx(h, 900.0f));

    float x = 0, y = 0;
    panelToLogicalDp(200.0f, 400.0f, 1800.0f, 2880.0f, 0, 2.0f, x, y);
    assert(approx(x, 100.0f) && approx(y, 200.0f));
    panelToLogicalDp(200.0f, 400.0f, 1800.0f, 2880.0f, 90, 2.0f, x, y);
    assert(approx(x, 200.0f) && approx(y, 800.0f));
    panelToLogicalDp(200.0f, 400.0f, 1800.0f, 2880.0f, 180, 2.0f, x, y);
    assert(approx(x, 800.0f) && approx(y, 1240.0f));
    panelToLogicalDp(200.0f, 400.0f, 1800.0f, 2880.0f, 270, 2.0f, x, y);
    assert(approx(x, 1240.0f) && approx(y, 100.0f));

    // Lock-free SPSC ring buffer FIFO, wrap-around, full-rejection, and clear
    SpscRingBuffer<int, 4> ring;
    assert(ring.empty() && ring.size() == 0);
    assert(ring.push(10));
    assert(ring.push(20));
    assert(ring.push(30));
    assert(!ring.push(40)); // capacity - 1 usable slots
    assert(ring.size() == 3);

    int out = 0;
    assert(ring.pop(out) && out == 10);
    assert(ring.pop(out) && out == 20);
    assert(ring.push(40));
    assert(ring.push(50));
    assert(ring.pop(out) && out == 30);
    assert(ring.pop(out) && out == 40);
    ring.clear();
    assert(ring.empty() && !ring.pop(out));
}

void test_resampler_interpolation_extrapolation_edges_and_vsync_phase()
{
    TouchResampler resampler;
    TouchFrame f0 {};
    f0.timestampNs = 100'000'000;
    f0.activeCount = 1;
    f0.points[0].trackingId = 7;
    f0.points[0].active = true;
    f0.points[0].down = true;
    f0.points[0].x = 100.0f;
    f0.points[0].y = 200.0f;
    f0.points[0].panelX = 200.0f;
    f0.points[0].panelY = 400.0f;
    f0.points[0].pressure = 0.4f;
    resampler.addFrame(f0);

    TouchFrame f1 = f0;
    f1.timestampNs = 104'000'000;
    f1.points[0].down = false;
    f1.points[0].x = 140.0f;
    f1.points[0].y = 220.0f;
    f1.points[0].panelX = 280.0f;
    f1.points[0].panelY = 440.0f;
    f1.points[0].pressure = 0.8f;
    resampler.addFrame(f1);

    // 1. Exact linear interpolation at midpoint (102 ms) + no synthesized down/up edges
    TouchFrame out {};
    assert(resampler.sampleAt(102'000'000, out));
    assert(out.timestampNs == 102'000'000);
    assert(approx(out.points[0].x, 120.0f));
    assert(approx(out.points[0].y, 210.0f));
    assert(approx(out.points[0].pressure, 0.6f));
    assert(!out.points[0].down && !out.points[0].up);

    // 2. Bounded extrapolation: +4 ms capped at alpha=0.5 (0.5 * 40 = +20 dp)
    assert(resampler.sampleAt(108'000'000, out));
    assert(out.timestampNs == 108'000'000);
    assert(approx(out.points[0].x, 160.0f));
    assert(approx(out.points[0].y, 230.0f));

    // 3. Extrapolation > kMaxExtrapolationNs (6 ms ahead) clamps timestamp to newest + 4 ms
    assert(resampler.sampleAt(110'000'000, out));
    assert(out.timestampNs == 104'000'000 + kMaxExtrapolationNs);
    assert(approx(out.points[0].x, 160.0f));

    // 4. Stale (> 3 * kMaxExtrapolationNs = 12 ms) falls back to latest timestamp without extrapolating
    assert(resampler.sampleAt(125'000'000, out));
    assert(out.timestampNs == 104'000'000);
    assert(approx(out.points[0].x, 140.0f));

    // 5. Edge-flag safety even when newest stored frame has down=true
    TouchResampler single;
    single.addFrame(f0);
    assert(single.sampleAt(100'000'000, out));
    assert(!out.points[0].down && !out.points[0].up);

    // 6. Regression F0487: VSync target phase must stay aligned to (VSync - offset) in BOTH branches
    resampler.setVsyncCallback(&mockVsync);
    const int64_t periodNs = 8'333'333; // 120 Hz
    const int64_t offsetNs = kDefaultResampleOffsetNs; // 2.5 ms
    g_mockPeriodNs = periodNs;

    // Branch A: before (VSync + period - offset) -> currTargetNs = frameVsync - offset
    const int64_t nowA = monotonicNowNs();
    g_mockVsyncNs = nowA - 1'500'000;
    const int64_t targetA = resampler.computeSampleTimeNs();
    const int64_t afterA = monotonicNowNs();
    assert((targetA + offsetNs - g_mockVsyncNs) % periodNs == 0);
    assert(targetA <= afterA);

    // Branch B: past (VSync + period - offset) -> nextTargetNs = frameVsync + period - offset
    const int64_t nowB = monotonicNowNs();
    g_mockVsyncNs = nowB - 7'000'000;
    const int64_t targetB = resampler.computeSampleTimeNs();
    const int64_t afterB = monotonicNowNs();
    assert((targetB + offsetNs - g_mockVsyncNs) % periodNs == 0);
    assert(targetB <= afterB);
}

void test_velocity_tracker_lsq2_pause_cutoff_and_clamping()
{
    Lsq2VelocityTracker vt;
    const int64_t t0 = 1'000'000'000LL;
    for (int i = 0; i < 8; ++i) {
        const int64_t ts = t0 + int64_t(i) * 4'000'000LL; // 250 Hz
        vt.addMovement(1, ts, 100.0f + float(i) * 4.0f, 300.0f - float(i) * 2.0f);
    }
    const int64_t tLast = t0 + 7 * 4'000'000LL;

    // Exact linear motion: vx = +1000 dp/s, vy = -500 dp/s
    auto v = vt.computeVelocity(1, tLast);
    assert(approx(v.vx, 1000.0f, 5.0f));
    assert(approx(v.vy, -500.0f, 5.0f));

    // Within 40 ms pause window still preserves velocity
    auto vWarm = vt.computeVelocity(1, tLast + 20'000'000LL);
    assert(approx(vWarm.vx, 1000.0f, 5.0f));

    // Regression F0485: stationary pause > kAssumeStoppedNs (40 ms) before lift must return 0
    auto vPaused = vt.computeVelocity(1, tLast + 45'000'000LL);
    assert(vPaused.vx == 0.0f && vPaused.vy == 0.0f);

    // Duplicate timestamp overwrites newest sample cleanly without dividing by zero
    vt.addMovement(1, tLast, 128.0f, 286.0f);
    auto vDup = vt.computeVelocity(1, tLast);
    assert(std::isfinite(vDup.vx) && approx(vDup.vx, 1000.0f, 5.0f));

    // Safety clamp at +/- kMaxVelocity
    vt.clearPointer(1);
    vt.addMovement(1, t0, 0.0f, 0.0f);
    vt.addMovement(1, t0 + 2'000'000LL, 200.0f, -200.0f); // 100,000 dp/s raw
    auto vClamp = vt.computeVelocity(1, t0 + 2'000'000LL);
    assert(approx(vClamp.vx, Lsq2VelocityTracker::kMaxVelocity, 1.0f));
    assert(approx(vClamp.vy, -Lsq2VelocityTracker::kMaxVelocity, 1.0f));
}

void test_palm_rejector_nvt_thresholds_stylus_priority_and_grip_zone()
{
    PalmRejector::Config cfg {};
    cfg.readSysfsPalmSensor = false; // deterministic unit test (no Linux sysfs)
    PalmRejector pr(cfg);
    pr.setLogicalSize(1440.0f, 900.0f);

    // 1. Normal finger accepted; oversized NVT palm (> 120) rejected
    TouchFrame f {};
    f.timestampNs = 100'000'000LL;
    f.points[0].trackingId = 1;
    f.points[0].active = true;
    f.points[0].down = true;
    f.points[0].x = 500.0f;
    f.points[0].y = 450.0f;
    f.points[0].touchMajor = 45.0f;
    assert(!pr.filter(f));
    assert(!f.points[0].rejected && f.activeCount == 1);

    TouchFrame palm {};
    palm.timestampNs = 110'000'000LL;
    palm.points[0].trackingId = 2;
    palm.points[0].active = true;
    palm.points[0].down = true;
    palm.points[0].x = 600.0f;
    palm.points[0].y = 450.0f;
    palm.points[0].touchMajor = 125.0f;
    pr.filter(palm);
    assert(palm.points[0].rejected && palm.activeCount == 0);

    // 2. Rapid area-growth spike (>= 3.0x and >= 80 within 25 ms) triggers newlyRejected
    pr.reset();
    TouchFrame grow {};
    grow.timestampNs = 200'000'000LL;
    grow.points[0].trackingId = 3;
    grow.points[0].active = true;
    grow.points[0].down = true;
    grow.points[0].x = 400.0f;
    grow.points[0].y = 400.0f;
    grow.points[0].touchMajor = 25.0f;
    assert(!pr.filter(grow));
    assert(!grow.points[0].rejected);

    grow.timestampNs = 215'000'000LL;
    grow.points[0].down = false;
    grow.points[0].touchMajor = 85.0f;
    assert(pr.filter(grow));
    assert(grow.points[0].rejected && grow.activeCount == 0);

    // 3. Stylus priority rejects resting wrist finger while NEVER rejecting the stylus
    pr.reset();
    TouchFrame pen {};
    pen.timestampNs = 300'000'000LL;
    pen.stylusHover = true;
    pen.points[0].trackingId = 10;
    pen.points[0].active = true;
    pen.points[0].down = true;
    pen.points[0].x = 700.0f;
    pen.points[0].y = 450.0f;
    pen.points[0].touchMajor = 40.0f;
    pen.points[1].trackingId = 11;
    pen.points[1].active = true;
    pen.points[1].down = true;
    pen.points[1].isStylus = true;
    pen.points[1].x = 720.0f;
    pen.points[1].y = 440.0f;
    pen.points[1].touchMajor = 150.0f;
    pr.filter(pen);
    assert(pen.points[0].rejected);
    assert(!pen.points[1].rejected);
    assert(pen.activeCount == 1);

    // 4. Thumb Grip Zone: lone edge finger is preserved; bezel thumb with 2nd active finger is suppressed
    pr.reset();
    TouchFrame grip {};
    grip.timestampNs = 400'000'000LL;
    grip.points[0].trackingId = 20;
    grip.points[0].active = true;
    grip.points[0].down = true;
    grip.points[0].x = 5.0f;   // inside 10 dp left bezel grip zone
    grip.points[0].y = 450.0f; // outside 48 dp top/bottom gesture strips
    grip.points[0].touchMajor = 35.0f;
    assert(!pr.filter(grip));

    grip.timestampNs = 700'000'000LL; // 300 ms >= 260 ms, still lone finger
    grip.points[0].down = false;
    assert(!pr.filter(grip));
    assert(!grip.points[0].rejected && grip.activeCount == 1);

    // Introduce 2nd finger elsewhere -> bezel grip thumb now rejected, 2nd finger passes
    grip.timestampNs = 704'000'000LL;
    grip.points[1].trackingId = 21;
    grip.points[1].active = true;
    grip.points[1].down = true;
    grip.points[1].x = 650.0f;
    grip.points[1].y = 450.0f;
    grip.points[1].touchMajor = 30.0f;
    assert(pr.filter(grip));
    assert(grip.points[0].rejected);
    assert(!grip.points[1].rejected);
    assert(grip.activeCount == 1);
}

void test_spline_scroller_deceleration_and_instant_stop()
{
    SplineScroller1D s;
    const int64_t t0 = 5'000'000'000LL;

    // Below min fling velocity finishes immediately without moving
    s.fling(50.0f, 20.0f, t0);
    assert(s.isFinished() && approx(s.position(), 50.0f) && approx(s.finalPosition(), 50.0f));

    // Positive fling moves monotonically to finalPosition()
    s.fling(100.0f, 1500.0f, t0);
    assert(!s.isFinished());
    assert(s.finalPosition() > 100.0f);
    assert(s.durationNs() >= 50'000'000LL);
    float prev = s.position();
    int64_t t = t0;
    for (int step = 0; step < 600 && !s.isFinished(); ++step) {
        t += 8'000'000LL;
        const float d = s.advance(t);
        assert(d >= -1e-4f);
        assert(s.position() >= prev - 1e-4f);
        prev = s.position();
    }
    assert(s.isFinished());
    assert(approx(s.position(), s.finalPosition(), 0.5f));
    assert(s.velocity() == 0.0f);

    // Instant catch-to-stop halts mid-fling without snapping to finalPosition
    SplineScroller2D s2;
    s2.fling(-1800.0f, 1200.0f, t0);
    assert(!s2.isFinished());
    auto d1 = s2.advance(t0 + 40'000'000LL);
    assert(d1.dx < 0.0f && d1.dy > 0.0f);
    s2.stop();
    assert(s2.isFinished() && s2.velocityX() == 0.0f && s2.velocityY() == 0.0f);
    auto dAfter = s2.advance(t0 + 80'000'000LL);
    assert(dAfter.dx == 0.0f && dAfter.dy == 0.0f);
}

} // namespace

int main(int argc, char **argv)
{
    const std::string target = (argc >= 2) ? argv[1] : "all";
    if (target == "all" || target == "types")
        test_panel_rotation_and_spsc_ring();
    if (target == "all" || target == "resampler")
        test_resampler_interpolation_extrapolation_edges_and_vsync_phase();
    if (target == "all" || target == "velocity")
        test_velocity_tracker_lsq2_pause_cutoff_and_clamping();
    if (target == "all" || target == "palm")
        test_palm_rejector_nvt_thresholds_stylus_priority_and_grip_zone();
    if (target == "all" || target == "spline")
        test_spline_scroller_deceleration_and_instant_stop();
    return 0;
}
"""


@unittest.skipUnless(CPP, "requires a C++ compiler")
class TabletTouchPipelineTest(unittest.TestCase):
    _tmpdir = None
    _exe = None

    @classmethod
    def setUpClass(cls):
        cls._tmpdir = tempfile.TemporaryDirectory()
        tmp_path = Path(cls._tmpdir.name)
        src = tmp_path / "test_touch_pipeline.cpp"
        exe = tmp_path / "test_touch_pipeline.exe"
        src.write_text(TOUCH_CPP_HARNESS, encoding="utf-8")
        compile_res = subprocess.run(
            [
                CPP, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                f"-I{ROOT / 'shell/touch'}", str(src), "-o", str(exe),
            ],
            capture_output=True, text=True, check=False,
        )
        if compile_res.returncode != 0:
            cls._tmpdir.cleanup()
            raise RuntimeError(f"Failed to compile touch C++ harness:\n{compile_res.stderr}")
        cls._exe = exe

    @classmethod
    def tearDownClass(cls):
        if cls._tmpdir is not None:
            cls._tmpdir.cleanup()

    def _run_case(self, case: str):
        res = subprocess.run([str(self._exe), case], capture_output=True, text=True, timeout=10, check=False)
        self.assertEqual(res.returncode, 0, res.stderr or res.stdout)

    def test_panel_rotation_and_spsc_ring(self):
        self._run_case("types")

    def test_resampler_interpolation_extrapolation_edges_and_vsync_phase(self):
        self._run_case("resampler")

    def test_velocity_tracker_lsq2_pause_cutoff_and_clamping(self):
        self._run_case("velocity")

    def test_palm_rejector_nvt_thresholds_stylus_priority_and_grip_zone(self):
        self._run_case("palm")

    def test_spline_scroller_deceleration_and_instant_stop(self):
        self._run_case("spline")


if __name__ == "__main__":
    unittest.main()
