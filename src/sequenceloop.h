#pragma once

#include <QList>
#include <QString>
#include <QThread>

#include <atomic>

#include "autokeyloop.h"
#include "clickloop.h"
#include "settings.h"

// Runs a click sequence on its own thread: each step in order (click, key
// press, or wait), repeating the whole list `repeat` times (0 means forever)
// or until the click limit is reached. Clicks are held back while the focus
// gate is on and the shared focus flag is false, like the click loop.
class SequenceLoop : public QThread {
    Q_OBJECT

public:
    SequenceLoop(ClickSink *clickSink, KeySink *keySink,
                 const std::atomic<bool> *focused = nullptr, QObject *parent = nullptr);
    ~SequenceLoop() override;

    void begin(const QList<SequenceStep> &steps, int repeat, int limit,
               const QString &hyprctl);
    void end();
    void setFocusRequired(bool required) { m_focusRequired = required; }

    bool sequencing() const { return m_running.load(std::memory_order_relaxed); }

signals:
    void progressed(qint64 actions);
    void stopped();
    void failed();

protected:
    void run() override;

private:
    bool permitted() const;
    bool sleepInterruptible(int milliseconds);
    bool moveCursor(int x, int y);

    ClickSink *m_clickSink;
    KeySink *m_keySink;
    const std::atomic<bool> *m_focused;
    std::atomic<bool> m_focusRequired{false};
    std::atomic<bool> m_running{false};
    QList<SequenceStep> m_steps;
    int m_repeat = 0;
    int m_limit = 0;
    QString m_hyprctl;
};
