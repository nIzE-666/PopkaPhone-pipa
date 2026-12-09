#include "evdev_touch_reader.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>

#if defined(__linux__)
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

Q_LOGGING_CATEGORY(lcTouchEvdev, "naomi.touch.evdev")

namespace naomi::touch {

#if defined(__linux__)
namespace {

constexpr size_t kBitsPerLong = sizeof(unsigned long) * 8;

inline bool testBit(const unsigned long *bits, int bit) noexcept
{
    return (bits[size_t(bit) / kBitsPerLong] & (1UL << (size_t(bit) % kBitsPerLong))) != 0;
}

bool containsCaseInsensitive(const std::string &haystack, const char *needle)
{
    if (!needle || !*needle)
        return true;
    const size_t nlen = std::strlen(needle);
    if (nlen > haystack.size())
        return false;
    for (size_t i = 0; i + nlen <= haystack.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < nlen; ++j) {
            const char a = haystack[i + j];
            const char b = needle[j];
            const char la = (a >= 'A' && a <= 'Z') ? char(a - 'A' + 'a') : a;
            const char lb = (b >= 'A' && b <= 'Z') ? char(b - 'A' + 'a') : b;
            if (la != lb) {
                match = false;
                break;
            }
        }
        if (match)
            return true;
    }
    return false;
}

int64_t timevalToNs(const struct timeval &tv) noexcept
{
    return int64_t(tv.tv_sec) * 1'000'000'000LL + int64_t(tv.tv_usec) * 1'000LL;
}

} // namespace
#endif

EvdevTouchReader::EvdevTouchReader() = default;

EvdevTouchReader::~EvdevTouchReader()
{
    stop();
}

void EvdevTouchReader::setPanelGeometry(float panelW, float panelH, float dpr) noexcept
{
    if (panelW > 0.0f)
        m_panelW.store(panelW, std::memory_order_relaxed);
    if (panelH > 0.0f)
        m_panelH.store(panelH, std::memory_order_relaxed);
    if (dpr > 0.01f)
        m_dpr.store(dpr, std::memory_order_relaxed);
}

bool EvdevTouchReader::discoverDevices(bool enableStylus)
{
#if !defined(__linux__)
    Q_UNUSED(enableStylus);
    return false;
#else
    DIR *dir = ::opendir("/dev/input");
    if (!dir) {
        qCWarning(lcTouchEvdev, "cannot open /dev/input: %s", std::strerror(errno));
        return false;
    }

    std::string bestTouchPath;
    std::string bestTouchName;
    int bestTouchScore = -1;

    std::string bestStylusPath;
    std::string bestStylusName;
    int bestStylusScore = -1;

    while (struct dirent *ent = ::readdir(dir)) {
        if (std::strncmp(ent->d_name, "event", 5) != 0)
            continue;
        std::string path = std::string("/dev/input/") + ent->d_name;
        const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;

        char nameBuf[256] = {};
        if (::ioctl(fd, EVIOCGNAME(sizeof(nameBuf) - 1), nameBuf) < 0)
            nameBuf[0] = '\0';
        const std::string devName(nameBuf);

        unsigned long propBits[(INPUT_PROP_MAX + kBitsPerLong) / kBitsPerLong] = {};
        unsigned long evBits[(EV_MAX + kBitsPerLong) / kBitsPerLong] = {};
        unsigned long absBits[(ABS_MAX + kBitsPerLong) / kBitsPerLong] = {};
        unsigned long keyBits[(KEY_MAX + kBitsPerLong) / kBitsPerLong] = {};

        const bool hasProp = ::ioctl(fd, EVIOCGPROP(sizeof(propBits)), propBits) >= 0;
        const bool hasEv = ::ioctl(fd, EVIOCGBIT(0, sizeof(evBits)), evBits) >= 0;
        const bool hasAbs = hasEv && testBit(evBits, EV_ABS)
                            && ::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits) >= 0;
        const bool hasKey = hasEv && testBit(evBits, EV_KEY)
                            && ::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) >= 0;

        const bool isDirect = hasProp && testBit(propBits, INPUT_PROP_DIRECT);
        const bool hasMtXY = hasAbs && testBit(absBits, ABS_MT_POSITION_X) && testBit(absBits, ABS_MT_POSITION_Y);

        if (isDirect && hasMtXY) {
            int score = 10;
            if (containsCaseInsensitive(devName, "NVTCapacitiveTouchScreen"))
                score = 100;
            else if (containsCaseInsensitive(devName, "NVT") && containsCaseInsensitive(devName, "touch"))
                score = 80;
            else if (containsCaseInsensitive(devName, "touch"))
                score = 40;
            if (containsCaseInsensitive(devName, "pen") || containsCaseInsensitive(devName, "stylus"))
                score -= 30;
            if (score > bestTouchScore) {
                bestTouchScore = score;
                bestTouchPath = path;
                bestTouchName = devName;
            }
        }

        if (enableStylus && hasAbs && hasKey && testBit(keyBits, BTN_TOOL_PEN)
            && testBit(absBits, ABS_X) && testBit(absBits, ABS_Y)) {
            int score = 10;
            if (containsCaseInsensitive(devName, "NVTCapacitivePen"))
                score = 100;
            else if (containsCaseInsensitive(devName, "pen") || containsCaseInsensitive(devName, "stylus"))
                score = 60;
            if (score > bestStylusScore) {
                bestStylusScore = score;
                bestStylusPath = path;
                bestStylusName = devName;
            }
        }

        ::close(fd);
    }
    ::closedir(dir);

    if (bestTouchPath.empty())
        return false;

    m_touchPath = bestTouchPath;
    m_touchName = bestTouchName;
    m_stylusPath = bestStylusPath;
    m_stylusName = bestStylusName;
    return true;
#endif
}

bool EvdevTouchReader::start(const Config &cfg)
{
    if (m_running.load(std::memory_order_acquire))
        return true;

    // Clean up any prior exited reader thread / FDs (e.g. after POLLERR disconnect)
    // before reusing m_thread or re-opening devices.
    if (m_thread.joinable() || m_touchFd >= 0 || m_stylusFd >= 0 || m_wakeFd >= 0)
        stop();

    const char *envDisable = std::getenv("NAOMI_EVDEV_TOUCH");
    if (envDisable && std::strcmp(envDisable, "0") == 0) {
        qCInfo(lcTouchEvdev, "evdev touch reader disabled via NAOMI_EVDEV_TOUCH=0 (using Qt libinput fallback)");
        return false;
    }

#if !defined(__linux__)
    Q_UNUSED(cfg);
    return false;
#else
    setPanelGeometry(cfg.panelWidth, cfg.panelHeight, cfg.dpr);
    setSceneRotation(cfg.sceneRotation);

    if (!discoverDevices(cfg.enableStylus)) {
        qCWarning(lcTouchEvdev, "no INPUT_PROP_DIRECT multitouch device found; falling back to Qt libinput");
        return false;
    }

    m_touchFd = ::open(m_touchPath.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_touchFd < 0) {
        qCWarning(lcTouchEvdev, "failed to open %s (%s): %s", m_touchPath.c_str(), m_touchName.c_str(),
                  std::strerror(errno));
        return false;
    }

    int clockId = CLOCK_MONOTONIC;
    if (::ioctl(m_touchFd, EVIOCSCLOCKID, &clockId) < 0) {
        qCWarning(lcTouchEvdev, "EVIOCSCLOCKID(CLOCK_MONOTONIC) failed on %s: %s", m_touchPath.c_str(),
                  std::strerror(errno));
    }

    auto readAbs = [](int fd, int axis, AxisRange &out) {
        struct input_absinfo info {};
        if (::ioctl(fd, EVIOCGABS(axis), &info) == 0 && info.maximum > info.minimum) {
            out.min = info.minimum;
            out.max = info.maximum;
            out.valid = true;
        }
    };
    readAbs(m_touchFd, ABS_MT_POSITION_X, m_touchX);
    readAbs(m_touchFd, ABS_MT_POSITION_Y, m_touchY);
    readAbs(m_touchFd, ABS_MT_TOUCH_MAJOR, m_touchMajor);
    readAbs(m_touchFd, ABS_MT_PRESSURE, m_touchPressure);
    if (!m_touchX.valid || !m_touchY.valid) {
        qCWarning(lcTouchEvdev, "invalid ABS_MT_POSITION ranges on %s; falling back to Qt libinput",
                  m_touchPath.c_str());
        ::close(m_touchFd);
        m_touchFd = -1;
        return false;
    }

    if (!m_stylusPath.empty()) {
        m_stylusFd = ::open(m_stylusPath.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (m_stylusFd >= 0) {
            ::ioctl(m_stylusFd, EVIOCSCLOCKID, &clockId);
            readAbs(m_stylusFd, ABS_X, m_stylusX);
            readAbs(m_stylusFd, ABS_Y, m_stylusY);
            readAbs(m_stylusFd, ABS_PRESSURE, m_stylusPressure);
        }
    }

    m_wakeFd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (m_wakeFd < 0) {
        qCWarning(lcTouchEvdev, "eventfd failed: %s", std::strerror(errno));
        stop();
        return false;
    }

    // Grab ONLY after device opened, ranges validated, and consumer wake callback is bound.
    if (cfg.grabDevice && m_wakeCallback) {
        if (::ioctl(m_touchFd, EVIOCGRAB, 1) == 0) {
            m_grabbed.store(true, std::memory_order_release);
            if (m_stylusFd >= 0)
                ::ioctl(m_stylusFd, EVIOCGRAB, 1);
        } else {
            qCWarning(lcTouchEvdev, "EVIOCGRAB failed on %s: %s (disabling evdev reader to prevent duplicate events)",
                      m_touchPath.c_str(), std::strerror(errno));
            stop();
            return false;
        }
    }

    m_rawSlots = {};
    m_currentSlot = 0;
    m_ignoreCurrentSlot = false;
    m_prevActiveCount = 0;
    m_seq = 0;
    m_hasPendingDrop = false;
    m_wakeTouchPending.store(false, std::memory_order_relaxed);
    m_ring.clear();
    resyncTouchSlots();

    m_stopRequested.store(false, std::memory_order_release);
    m_running.store(true, std::memory_order_release);
    m_thread = std::thread([this] { readerLoop(); });

    qCInfo(lcTouchEvdev, "started on %s (%s) range=%d..%d x %d..%d grabbed=%d stylus=%s",
           m_touchPath.c_str(), m_touchName.c_str(),
           m_touchX.min, m_touchX.max, m_touchY.min, m_touchY.max,
           int(m_grabbed.load()), m_stylusFd >= 0 ? m_stylusPath.c_str() : "none");
    return true;
#endif
}

void EvdevTouchReader::stop()
{
#if defined(__linux__)
    m_stopRequested.store(true, std::memory_order_release);
    wakeReaderThread();
    if (m_thread.joinable())
        m_thread.join();
    m_running.store(false, std::memory_order_release);

    if (m_touchFd >= 0) {
        if (m_grabbed.load(std::memory_order_acquire))
            ::ioctl(m_touchFd, EVIOCGRAB, 0);
        ::close(m_touchFd);
        m_touchFd = -1;
    }
    if (m_stylusFd >= 0) {
        if (m_grabbed.load(std::memory_order_acquire))
            ::ioctl(m_stylusFd, EVIOCGRAB, 0);
        ::close(m_stylusFd);
        m_stylusFd = -1;
    }
    m_grabbed.store(false, std::memory_order_release);
    if (m_wakeFd >= 0) {
        ::close(m_wakeFd);
        m_wakeFd = -1;
    }
#endif
}

void EvdevTouchReader::wakeReaderThread()
{
#if defined(__linux__)
    if (m_wakeFd >= 0) {
        const uint64_t one = 1;
        (void)!::write(m_wakeFd, &one, sizeof(one));
    }
#endif
}

void EvdevTouchReader::configureThreadPriority()
{
#if defined(__linux__)
    ::pthread_setname_np(::pthread_self(), "EvdevTouch");
    // Совмещаем RT-поток тача с Gold CPU 4 (куда shell-prepare привязывает IRQ NVT-ts,
    // вдали от шторма Wi-Fi прерываний на Silver CPU 0–3): горячий L1/L2 кэш без межкластерного IPI.
    const long ncpu = ::sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpu >= 8) {
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(4, &cpuset);
        if (::sched_setaffinity(0, sizeof(cpuset), &cpuset) == 0)
            qCInfo(lcTouchEvdev, "RT thread pinned to Gold CPU 4 (co-located with NVT-ts IRQ)");
    }
    struct sched_param sp {};
    sp.sched_priority = 15;
    const int rc = ::pthread_setschedparam(::pthread_self(), SCHED_FIFO, &sp);
    if (rc == 0) {
        qCInfo(lcTouchEvdev, "RT thread scheduled with SCHED_FIFO prio 15");
        return;
    }
    // Safe fallback when CAP_SYS_NICE / RLIMIT_RTPRIO is absent (e.g. non-root / sandbox).
    if (::setpriority(PRIO_PROCESS, 0, -10) == 0) {
        qCInfo(lcTouchEvdev, "SCHED_FIFO unavailable (%s); using nice -10", std::strerror(rc));
    } else {
        qCInfo(lcTouchEvdev, "SCHED_FIFO and nice -10 unavailable (%s); continuing with default priority",
               std::strerror(rc));
    }
#endif
}

void EvdevTouchReader::resyncTouchSlots()
{
#if defined(__linux__)
    if (m_touchFd < 0)
        return;
    struct input_absinfo slotInfo {};
    if (::ioctl(m_touchFd, EVIOCGABS(ABS_MT_SLOT), &slotInfo) == 0)
        m_currentSlot = std::clamp(int(slotInfo.value), 0, kMaxTouchSlots - 1);

    // Clear stale tracking IDs so after SYN_DROPPED we never leave stuck fingers.
    for (int i = 0; i < kMaxTouchSlots; ++i) {
        m_rawSlots[size_t(i)].trackingId = -1;
        m_rawSlots[size_t(i)].dirty = false;
    }
    commitTouchFrame(monotonicNowNs());
#endif
}

void EvdevTouchReader::readerLoop()
{
#if defined(__linux__)
    configureThreadPriority();

    while (!m_stopRequested.load(std::memory_order_acquire)) {
        struct pollfd fds[3] {};
        nfds_t nfds = 0;
        fds[nfds].fd = m_wakeFd;
        fds[nfds].events = POLLIN;
        const nfds_t wakeIdx = nfds++;

        fds[nfds].fd = m_touchFd;
        fds[nfds].events = POLLIN;
        const nfds_t touchIdx = nfds++;

        nfds_t stylusIdx = 3;
        if (m_stylusFd >= 0) {
            fds[nfds].fd = m_stylusFd;
            fds[nfds].events = POLLIN;
            stylusIdx = nfds++;
        }

        const int ret = ::poll(fds, nfds, m_hasPendingDrop ? 4 : -1);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            qCWarning(lcTouchEvdev, "poll error: %s", std::strerror(errno));
            break;
        }
        if (m_hasPendingDrop) {
            if (m_ring.push(m_pendingDropFrame)) {
                m_hasPendingDrop = false;
                if (m_wakeCallback)
                    m_wakeCallback();
            }
        }
        if (ret == 0)
            continue;
        if (fds[wakeIdx].revents & POLLIN) {
            uint64_t val = 0;
            (void)!::read(m_wakeFd, &val, sizeof(val));
            if (m_stopRequested.load(std::memory_order_acquire))
                break;
        }
        if (stylusIdx < nfds) {
            if (fds[stylusIdx].revents & POLLIN)
                handleStylusEvents();
            if (fds[stylusIdx].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                qCWarning(lcTouchEvdev, "stylus device disconnected; continuing with touch only");
                if (m_stylusFd >= 0) {
                    ::close(m_stylusFd);
                    m_stylusFd = -1;
                }
                m_stylusHover = false;
                m_stylusDown = false;
                commitTouchFrame(monotonicNowNs());
            }
        }
        if (fds[touchIdx].revents & POLLIN)
            handleTouchEvents();
        if (fds[touchIdx].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            qCWarning(lcTouchEvdev, "touch device disconnected");
            break;
        }
    }
    m_running.store(false, std::memory_order_release);
#endif
}

void EvdevTouchReader::handleTouchEvents()
{
#if defined(__linux__)
    struct input_event evs[64];
    for (;;) {
        const ssize_t bytes = ::read(m_touchFd, evs, sizeof(evs));
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            if (errno == EINTR)
                continue;
            break;
        }
        if (bytes == 0)
            break;

        const size_t count = size_t(bytes) / sizeof(struct input_event);
        for (size_t i = 0; i < count; ++i) {
            const struct input_event &ev = evs[i];
            if (ev.type == EV_ABS) {
                switch (ev.code) {
                case ABS_MT_SLOT:
                    if (ev.value >= 0 && ev.value < kMaxTouchSlots) {
                        m_currentSlot = int(ev.value);
                        m_ignoreCurrentSlot = false;
                    } else {
                        m_ignoreCurrentSlot = true;
                    }
                    break;
                case ABS_MT_TRACKING_ID: {
                    if (m_ignoreCurrentSlot)
                        break;
                    auto &s = m_rawSlots[size_t(m_currentSlot)];
                    const bool wasUp = (s.trackingId < 0);
                    s.trackingId = ev.value;
                    s.dirty = true;
                    if (ev.value < 0) {
                        s.touchMajor = 0;
                        s.touchMinor = 0;
                        s.pressure = 0;
                    }
                    // Zero-delay idle wakeup: on the very first finger down, immediately
                    // boost HWC2 out of 30 Hz idle before the next frame even starts!
                    if (wasUp && ev.value >= 0 && m_prevActiveCount == 0
                        && m_enabled.load(std::memory_order_relaxed)) {
                        if (BoostFromTouchFn boost = m_boostFn.load(std::memory_order_acquire))
                            boost();
                    }
                    break;
                }
                case ABS_MT_POSITION_X:
                    if (!m_ignoreCurrentSlot) {
                        m_rawSlots[size_t(m_currentSlot)].rawX = ev.value;
                        m_rawSlots[size_t(m_currentSlot)].dirty = true;
                    }
                    break;
                case ABS_MT_POSITION_Y:
                    if (!m_ignoreCurrentSlot) {
                        m_rawSlots[size_t(m_currentSlot)].rawY = ev.value;
                        m_rawSlots[size_t(m_currentSlot)].dirty = true;
                    }
                    break;
                case ABS_MT_TOUCH_MAJOR:
                    if (!m_ignoreCurrentSlot) {
                        m_rawSlots[size_t(m_currentSlot)].touchMajor = ev.value;
                        m_rawSlots[size_t(m_currentSlot)].dirty = true;
                    }
                    break;
                case ABS_MT_TOUCH_MINOR:
                    if (!m_ignoreCurrentSlot) {
                        m_rawSlots[size_t(m_currentSlot)].touchMinor = ev.value;
                        m_rawSlots[size_t(m_currentSlot)].dirty = true;
                    }
                    break;
                case ABS_MT_PRESSURE:
                    if (!m_ignoreCurrentSlot) {
                        m_rawSlots[size_t(m_currentSlot)].pressure = ev.value;
                        m_rawSlots[size_t(m_currentSlot)].dirty = true;
                    }
                    break;
                default:
                    break;
                }
            } else if (ev.type == EV_SYN) {
                if (ev.code == SYN_REPORT) {
                    const int64_t ts = timevalToNs(ev.time);
                    commitTouchFrame(ts > 0 ? ts : monotonicNowNs());
                } else if (ev.code == SYN_DROPPED) {
                    resyncTouchSlots();
                }
            }
        }
    }
#endif
}

void EvdevTouchReader::handleStylusEvents()
{
#if defined(__linux__)
    struct input_event evs[32];
    for (;;) {
        const ssize_t bytes = ::read(m_stylusFd, evs, sizeof(evs));
        if (bytes <= 0)
            break;
        const size_t count = size_t(bytes) / sizeof(struct input_event);
        for (size_t i = 0; i < count; ++i) {
            const struct input_event &ev = evs[i];
            if (ev.type == EV_KEY) {
                if (ev.code == BTN_TOOL_PEN || ev.code == BTN_TOOL_RUBBER)
                    m_stylusHover = (ev.value != 0);
                else if (ev.code == BTN_TOUCH) {
                    const bool down = (ev.value != 0);
                    if (down && !m_stylusDown && m_enabled.load(std::memory_order_relaxed)) {
                        if (BoostFromTouchFn boost = m_boostFn.load(std::memory_order_acquire))
                            boost();
                    }
                    m_stylusDown = down;
                }
            } else if (ev.type == EV_ABS) {
                if (ev.code == ABS_X)
                    m_stylusRawX = ev.value;
                else if (ev.code == ABS_Y)
                    m_stylusRawY = ev.value;
                else if (ev.code == ABS_PRESSURE)
                    m_stylusRawPressure = ev.value;
            } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
                const int64_t ts = timevalToNs(ev.time);
                commitTouchFrame(ts > 0 ? ts : monotonicNowNs());
            }
        }
    }
#endif
}

void EvdevTouchReader::commitTouchFrame(int64_t timestampNs)
{
    const bool enabled = m_enabled.load(std::memory_order_relaxed);
    const float panelW = m_panelW.load(std::memory_order_relaxed);
    const float panelH = m_panelH.load(std::memory_order_relaxed);
    const float dpr = m_dpr.load(std::memory_order_relaxed);
    const int rot = m_sceneRotation.load(std::memory_order_relaxed);

    TouchFrame frame {};
    frame.timestampNs = timestampNs;
    frame.seq = ++m_seq;
    frame.stylusHover = m_stylusHover;
    frame.stylusDown = m_stylusDown;

    int activeCount = 0;
    bool anyTransition = false;
    bool anyDown = false;

    for (int i = 0; i < kMaxTouchSlots; ++i) {
        auto &raw = m_rawSlots[size_t(i)];
        auto &dst = frame.points[size_t(i)];
        const bool isActive = (raw.trackingId >= 0);
        dst.slot = i;
        dst.trackingId = raw.trackingId;
        dst.active = isActive;
        dst.down = isActive && !raw.wasActive;
        dst.up = !isActive && raw.wasActive;
        dst.isStylus = false;

        if (enabled && (isActive || dst.up)) {
            dst.panelX = m_touchX.mapToSpan(raw.rawX, panelW);
            dst.panelY = m_touchY.mapToSpan(raw.rawY, panelH);
            panelToLogicalDp(dst.panelX, dst.panelY, panelW, panelH, rot, dpr, dst.x, dst.y);
            dst.touchMajor = float(raw.touchMajor);
            dst.touchMinor = float(raw.touchMinor);
            dst.pressure = m_touchPressure.valid ? m_touchPressure.normalize(raw.pressure) : (isActive ? 1.0f : 0.0f);
        }

        if (dst.down)
            anyDown = true;
        if (dst.down || dst.up)
            anyTransition = true;
        if (isActive)
            ++activeCount;

        raw.wasActive = isActive;
        raw.dirty = false;
    }

    // Map active/released stylus to slot 9 only when finger slot 9 isn't actively occupied or lifting.
    const bool stylusTransition = (m_stylusDown != m_prevStylusDown);
    if ((m_stylusDown || m_prevStylusDown) && m_stylusX.valid && m_stylusY.valid) {
        auto &st = frame.points[kMaxTouchSlots - 1];
        const bool fingerInSlot9 = st.active || st.up;
        if (!fingerInSlot9) {
            st.slot = kMaxTouchSlots - 1;
            st.trackingId = m_stylusDown ? 0x7FFF0001 : -1;
            st.active = m_stylusDown;
            st.down = m_stylusDown && !m_prevStylusDown;
            st.up = !m_stylusDown && m_prevStylusDown;
            st.isStylus = true;
            if (enabled) {
                st.panelX = m_stylusX.mapToSpan(m_stylusRawX, panelW);
                st.panelY = m_stylusY.mapToSpan(m_stylusRawY, panelH);
                panelToLogicalDp(st.panelX, st.panelY, panelW, panelH, rot, dpr, st.x, st.y);
                st.pressure = m_stylusDown && m_stylusPressure.valid ? m_stylusPressure.normalize(m_stylusRawPressure)
                                                                     : (m_stylusDown ? 1.0f : 0.0f);
            }
            if (m_stylusDown)
                ++activeCount;
            if (st.down)
                anyDown = true;
            if (stylusTransition)
                anyTransition = true;
        }
    }
    m_prevStylusDown = m_stylusDown;

    frame.activeCount = activeCount;
    const int prevActive = m_prevActiveCount;
    m_prevActiveCount = activeCount;
    m_activeCount.store(activeCount, std::memory_order_release);

    if (!enabled) {
        // Support tablet tap-to-wake while keeping EVIOCGRAB intact and slot states synchronized.
        if (anyDown && prevActive == 0) {
            m_wakeTouchPending.store(true, std::memory_order_release);
            if (m_wakeCallback)
                m_wakeCallback();
        }
        return;
    }

    if (activeCount > 0 || anyTransition || m_stylusHover) {
        if (m_hasPendingDrop && m_ring.push(m_pendingDropFrame))
            m_hasPendingDrop = false;
        if (!m_ring.push(frame)) {
            // Ring overflowed (e.g. compositor stalled > 1s): preserve transition/UP snapshot to retry.
            if (anyTransition || activeCount == 0 || m_hasPendingDrop) {
                m_pendingDropFrame = frame;
                m_hasPendingDrop = true;
            }
        } else if (m_hasPendingDrop) {
            // Current frame includes latest authoritative contact states; clear stale drop.
            m_hasPendingDrop = false;
        }
        if (m_wakeCallback)
            m_wakeCallback();
    }
}

} // namespace naomi::touch
