#pragma once

#include "touch_types.h"

#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace naomi::touch {

// Dedicated RT thread reading Linux evdev multitouch (NVTCapacitiveTouchScreen)
// and optional active stylus (NVTCapacitivePen).
//
// Thread scheduling: attempts SCHED_FIFO priority 15; if EPERM or unsupported,
// gracefully falls back to nice -10 without failing.
//
// EVIOCGRAB safety: grabbing is enabled ONLY when `grab` is requested AND the
// touchscreen device was successfully opened AND bound to a consumer callback,
// and never when NAOMI_EVDEV_TOUCH=0.
class EvdevTouchReader {
public:
    struct Config {
        float panelWidth = 1800.0f;
        float panelHeight = 2880.0f;
        float dpr = 2.0f;
        int sceneRotation = 90;
        bool grabDevice = true;
        bool enableStylus = true;
    };

    using FrameRing = SpscRingBuffer<TouchFrame, kTouchRingCapacity>;
    using WakeCallback = std::function<void()>;

    EvdevTouchReader();
    ~EvdevTouchReader();

    EvdevTouchReader(const EvdevTouchReader &) = delete;
    EvdevTouchReader &operator=(const EvdevTouchReader &) = delete;

    // Must be called before start() (from GUI thread where platformFunction is safe).
    void setBoostCallback(BoostFromTouchFn fn) noexcept { m_boostFn.store(fn, std::memory_order_release); }
    void setWakeCallback(WakeCallback cb) { m_wakeCallback = std::move(cb); }

    // Dynamic updates safe to call from GUI thread while reader is running.
    void setSceneRotation(int degrees) noexcept { m_sceneRotation.store(degrees, std::memory_order_relaxed); }
    void setPanelGeometry(float panelW, float panelH, float dpr) noexcept;
    void setEnabled(bool enabled) noexcept { m_enabled.store(enabled, std::memory_order_relaxed); }

    bool start(const Config &cfg);
    void stop();

    bool isRunning() const noexcept { return m_running.load(std::memory_order_acquire); }
    bool isGrabbed() const noexcept { return m_grabbed.load(std::memory_order_acquire); }
    std::string touchDevicePath() const { return m_touchPath; }
    std::string touchDeviceName() const { return m_touchName; }
    std::string stylusDevicePath() const { return m_stylusPath; }

    // Lock-free consumer pop from GUI/compositor thread.
    bool popFrame(TouchFrame &out) noexcept { return m_ring.pop(out); }
    void clearRing() noexcept { m_ring.clear(); }
    bool consumeWakeTouch() noexcept { return m_wakeTouchPending.exchange(false, std::memory_order_acq_rel); }
    bool hasActiveContacts() const noexcept { return m_activeCount.load(std::memory_order_acquire) > 0; }

private:
    struct AxisRange {
        int32_t min = 0;
        int32_t max = 1;
        bool valid = false;

        float normalize(int32_t raw) const noexcept
        {
            const float span = float(max - min);
            if (!valid || span <= 0.0f)
                return 0.0f;
            float v = float(raw - min) / span;
            if (v < 0.0f) v = 0.0f;
            if (v > 1.0f) v = 1.0f;
            return v;
        }

        // Subpixel panel scaling: preserves full hardware resolution (e.g. 0..17999 -> 1800.0).
        float mapToSpan(int32_t raw, float targetSpan) const noexcept
        {
            const float denom = float(max - min + 1);
            if (!valid || denom <= 0.0f)
                return 0.0f;
            float v = (float(raw - min) / denom) * targetSpan;
            if (v < 0.0f) v = 0.0f;
            if (v > targetSpan) v = targetSpan;
            return v;
        }
    };

    struct RawSlotState {
        int32_t trackingId = -1;
        int32_t rawX = 0;
        int32_t rawY = 0;
        int32_t touchMajor = 0;
        int32_t touchMinor = 0;
        int32_t pressure = 0;
        bool wasActive = false;
        bool dirty = false;
    };

    bool discoverDevices(bool enableStylus);
    void readerLoop();
    void handleTouchEvents();
    void handleStylusEvents();
    void resyncTouchSlots();
    void commitTouchFrame(int64_t timestampNs);
    void configureThreadPriority();
    void wakeReaderThread();

    int m_touchFd = -1;
    int m_stylusFd = -1;
    int m_wakeFd = -1;
    std::string m_touchPath;
    std::string m_touchName;
    std::string m_stylusPath;
    std::string m_stylusName;

    AxisRange m_touchX {};
    AxisRange m_touchY {};
    AxisRange m_touchMajor {};
    AxisRange m_touchPressure {};
    AxisRange m_stylusX {};
    AxisRange m_stylusY {};
    AxisRange m_stylusPressure {};

    std::atomic<float> m_panelW {1800.0f};
    std::atomic<float> m_panelH {2880.0f};
    std::atomic<float> m_dpr {2.0f};
    std::atomic<int> m_sceneRotation {90};
    std::atomic<bool> m_enabled {true};
    std::atomic<bool> m_running {false};
    std::atomic<bool> m_grabbed {false};
    std::atomic<bool> m_stopRequested {false};
    std::atomic<bool> m_wakeTouchPending {false};
    std::atomic<int> m_activeCount {0};
    std::atomic<BoostFromTouchFn> m_boostFn {nullptr};

    int m_currentSlot = 0;
    bool m_ignoreCurrentSlot = false;
    int m_prevActiveCount = 0;
    uint32_t m_seq = 0;
    std::array<RawSlotState, kMaxTouchSlots> m_rawSlots {};

    bool m_stylusHover = false;
    bool m_stylusDown = false;
    bool m_prevStylusDown = false;
    int32_t m_stylusRawX = 0;
    int32_t m_stylusRawY = 0;
    int32_t m_stylusRawPressure = 0;
    bool m_hasPendingDrop = false;
    TouchFrame m_pendingDropFrame {};

    FrameRing m_ring {};
    WakeCallback m_wakeCallback;
    std::thread m_thread;
};

} // namespace naomi::touch
