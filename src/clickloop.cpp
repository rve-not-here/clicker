#include "clickloop.h"

#include <QElapsedTimer>
#include <QRandomGenerator>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>

#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>

QString buttonName(MouseButton button) {
    switch (button) {
    case MouseButton::Right: return QStringLiteral("right");
    case MouseButton::Middle: return QStringLiteral("middle");
    case MouseButton::Left: break;
    }
    return QStringLiteral("left");
}

MouseButton buttonFromName(const QString &name) {
    if (name == QStringLiteral("right"))
        return MouseButton::Right;
    if (name == QStringLiteral("middle"))
        return MouseButton::Middle;
    return MouseButton::Left;
}

UinputSink::~UinputSink() {
    if (m_fd >= 0) {
        ioctl(m_fd, UI_DEV_DESTROY);
        ::close(m_fd);
    }
}

bool UinputSink::open(QString *error) {
    if (m_fd >= 0)
        return true;

    m_fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0) {
        if (error)
            *error = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }

    auto fail = [this, error](const QString &what) {
        if (error)
            *error = what;
        ioctl(m_fd, UI_DEV_DESTROY);
        ::close(m_fd);
        m_fd = -1;
        return false;
    };

    if (ioctl(m_fd, UI_SET_EVBIT, EV_KEY) < 0 || ioctl(m_fd, UI_SET_EVBIT, EV_SYN) < 0)
        return fail(QStringLiteral("UI_SET_EVBIT failed"));
    if (ioctl(m_fd, UI_SET_KEYBIT, BTN_LEFT) < 0 || ioctl(m_fd, UI_SET_KEYBIT, BTN_RIGHT) < 0 ||
        ioctl(m_fd, UI_SET_KEYBIT, BTN_MIDDLE) < 0)
        return fail(QStringLiteral("UI_SET_KEYBIT failed"));

    // libinput only treats a device as a pointer when it has motion axes, and
    // ignores buttons on a device without them. The axes are never used; they
    // just make the virtual mouse a mouse.
    if (ioctl(m_fd, UI_SET_EVBIT, EV_REL) < 0 || ioctl(m_fd, UI_SET_RELBIT, REL_X) < 0 ||
        ioctl(m_fd, UI_SET_RELBIT, REL_Y) < 0)
        return fail(QStringLiteral("UI_SET_RELBIT failed"));

    struct uinput_setup setup {};
    setup.id.bustype = BUS_USB;
    setup.id.vendor = 0x1209;
    setup.id.product = 0x1c1c;
    setup.id.version = 1;
    std::strncpy(setup.name, "clicker virtual mouse", UINPUT_MAX_NAME_SIZE - 1);

    if (ioctl(m_fd, UI_DEV_SETUP, &setup) < 0)
        return fail(QStringLiteral("UI_DEV_SETUP failed"));
    if (ioctl(m_fd, UI_DEV_CREATE) < 0)
        return fail(QStringLiteral("UI_DEV_CREATE failed"));

    return true;
}

bool UinputSink::emitClick(int key) {
    struct input_event events[4] {};
    events[0].type = EV_KEY;
    events[0].code = key;
    events[0].value = 1;
    events[1].type = EV_SYN;
    events[1].code = SYN_REPORT;
    events[2].type = EV_KEY;
    events[2].code = key;
    events[2].value = 0;
    events[3].type = EV_SYN;
    events[3].code = SYN_REPORT;

    // One write keeps press and release together, so stopping mid-run can
    // never leave a button held down.
    return ::write(m_fd, events, sizeof(events)) == static_cast<ssize_t>(sizeof(events));
}

bool UinputSink::click(MouseButton button) {
    if (m_fd < 0)
        return false;
    switch (button) {
    case MouseButton::Right: return emitClick(BTN_RIGHT);
    case MouseButton::Middle: return emitClick(BTN_MIDDLE);
    case MouseButton::Left: break;
    }
    return emitClick(BTN_LEFT);
}

ClickLoop::ClickLoop(ClickSink *sink, const std::atomic<bool> *focused, QObject *parent)
    : QThread(parent), m_sink(sink), m_focused(focused) {}

// The gate and the focus flag are both atomics, so the loop can pause itself
// the moment focus leaves Sober and resume on the same timer afterwards.
bool ClickLoop::permitted() const {
    return !m_focusRequired.load(std::memory_order_relaxed) || !m_focused ||
           m_focused->load(std::memory_order_relaxed);
}

void ClickLoop::begin(int intervalMs, int jitterMs, MouseButton button, bool doubleClick, int limit) {
    m_intervalMs = std::clamp(intervalMs, 1, 60000);
    m_jitterMs = std::clamp(jitterMs, 0, 60000);
    m_button = static_cast<int>(button);
    m_doubleClick = doubleClick;
    m_limit = std::max(0, limit);
    if (isRunning())
        return;
    m_running = true;
    start();
}

void ClickLoop::end() {
    m_running = false;
    if (isRunning())
        wait();
}

void ClickLoop::run() {
    qint64 clicks = 0;
    QElapsedTimer report;
    report.start();
    auto next = std::chrono::steady_clock::now();

    while (m_running.load(std::memory_order_relaxed)) {
        // Wait quietly while Sober does not have focus. The loop stays alive,
        // so enabling focus again needs no new timer or thread.
        if (!permitted()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
            continue;
        }

        const auto button = static_cast<MouseButton>(m_button.load(std::memory_order_relaxed));
        const int limit = m_limit.load(std::memory_order_relaxed);

        if (!permitted())
            continue;
        if (!m_sink->click(button)) {
            emit failed();
            break;
        }
        ++clicks;

        bool finished = limit > 0 && clicks >= limit;
        if (!finished && m_doubleClick.load(std::memory_order_relaxed) && permitted()) {
            if (!m_sink->click(button)) {
                emit failed();
                break;
            }
            ++clicks;
            finished = limit > 0 && clicks >= limit;
        }

        // Report the first click at once, so the window never looks stuck at
        // zero during a long interval, then throttle to 25 frames a second.
        if (clicks == 1 || report.elapsed() >= 40) {
            emit progressed(clicks);
            report.restart();
        }

        if (finished)
            break;

        int interval = m_intervalMs.load(std::memory_order_relaxed);
        const int jitter = m_jitterMs.load(std::memory_order_relaxed);
        if (jitter > 0)
            interval += QRandomGenerator::global()->bounded(2 * jitter + 1) - jitter;
        interval = std::max(1, interval);

        // Sleep in short slices so Stop is immediate even at long intervals.
        next += std::chrono::milliseconds(interval);
        const auto now = std::chrono::steady_clock::now();
        if (next < now)
            next = now;
        while (m_running.load(std::memory_order_relaxed)) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                next - std::chrono::steady_clock::now());
            if (remaining.count() <= 0)
                break;
            std::this_thread::sleep_for(std::min(remaining, std::chrono::milliseconds(10)));
        }
    }

    m_running = false;
    emit progressed(clicks);
    emit stopped();
}
