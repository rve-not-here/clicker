#include "sequenceloop.h"

#include "hotkey.h"
#include "hyprctl.h"

#include <QElapsedTimer>

#include <algorithm>
#include <chrono>
#include <thread>

SequenceLoop::SequenceLoop(ClickSink *clickSink, KeySink *keySink,
                           const std::atomic<bool> *focused, QObject *parent)
    : QThread(parent), m_clickSink(clickSink), m_keySink(keySink), m_focused(focused) {}

SequenceLoop::~SequenceLoop() {
    end();
}

void SequenceLoop::begin(const QList<SequenceStep> &steps, int repeat, int limit,
                         const QString &hyprctl) {
    m_steps = steps;
    m_repeat = std::max(0, repeat);
    m_limit = std::max(0, limit);
    m_hyprctl = hyprctl;
    if (isRunning())
        return;
    m_running = true;
    start();
}

void SequenceLoop::end() {
    m_running = false;
    if (isRunning())
        wait();
}

bool SequenceLoop::permitted() const {
    return !m_focusRequired.load(std::memory_order_relaxed) || !m_focused ||
           m_focused->load(std::memory_order_relaxed);
}

// Sleeps in short slices so Stop takes effect during a long wait step.
bool SequenceLoop::sleepInterruptible(int milliseconds) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    while (m_running.load(std::memory_order_relaxed)) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (remaining.count() <= 0)
            return true;
        std::this_thread::sleep_for(std::min(remaining, std::chrono::milliseconds(10)));
    }
    return false;
}

bool SequenceLoop::moveCursor(int x, int y) {
    // Moving the cursor is a Hyprland dispatch; on other sessions (and in
    // tests) the click simply lands wherever the cursor already is.
    if (m_hyprctl.isEmpty())
        return true;
    const QString code = QStringLiteral("hl.dsp.cursor.move({ x = %1, y = %2 })").arg(x).arg(y);
    return Hyprctl::run(m_hyprctl, {QStringLiteral("dispatch"), code});
}

void SequenceLoop::run() {
    qint64 actions = 0;
    qint64 clicks = 0;
    bool didFail = false;
    bool finished = false;
    QElapsedTimer report;
    report.start();

    for (int repeatIndex = 0; !didFail && !finished && m_running.load(std::memory_order_relaxed) &&
         m_steps.size() > 0 && (m_repeat == 0 || repeatIndex < m_repeat); ++repeatIndex) {
        for (const SequenceStep &step : m_steps) {
            while (m_running.load(std::memory_order_relaxed) && !permitted())
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            if (!m_running.load(std::memory_order_relaxed))
                break;

            if (step.type == QStringLiteral("wait")) {
                if (!sleepInterruptible(step.waitMs))
                    break;
            } else if (step.type == QStringLiteral("key")) {
                const int code = Hotkey::linuxKeyCode(step.key);
                if (code == 0 || !m_keySink->press(code)) {
                    didFail = true;
                    break;
                }
                ++actions;
            } else {
                if (step.hasPosition && !moveCursor(step.x, step.y)) {
                    didFail = true;
                    break;
                }
                if (!m_clickSink->click(buttonFromName(step.button))) {
                    didFail = true;
                    break;
                }
                ++actions;
                ++clicks;
                if (m_limit > 0 && clicks >= m_limit) {
                    finished = true;
                    break;
                }
            }

            if (actions == 1 || report.elapsed() >= 40) {
                emit progressed(actions);
                report.restart();
            }
        }
    }

    m_running = false;
    emit progressed(actions);
    if (didFail)
        emit failed();
    emit stopped();
}
