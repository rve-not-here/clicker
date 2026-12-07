#pragma once

#include <QString>
#include <QThread>

#include <atomic>

enum class MouseButton { Left, Right, Middle };

QString buttonName(MouseButton button);
MouseButton buttonFromName(const QString &name);

// Where a click goes. The app uses a virtual mouse on /dev/uinput, which the
// compositor sees as real hardware; tests use a fake sink.
class ClickSink {
public:
    virtual ~ClickSink() = default;
    virtual bool open(QString *error) = 0;
    virtual bool isOpen() const = 0;
    virtual bool click(MouseButton button) = 0;
};

class UinputSink : public ClickSink {
public:
    UinputSink() = default;
    ~UinputSink() override;

    bool open(QString *error) override;
    bool isOpen() const override { return m_fd >= 0; }
    bool click(MouseButton button) override;

private:
    bool emitClick(int key);

    int m_fd = -1;
};

// Emits clicks on its own thread at the configured interval. Interval,
// jitter, button, and double-click can change while it runs; the limit is
// counted in individual clicks.
class ClickLoop : public QThread {
    Q_OBJECT

public:
    // `focused` may point at the shared Sober focus flag. Clicks are held back
    // while the gate is enabled and that flag is false, without stopping the
    // loop or resetting its interval.
    explicit ClickLoop(ClickSink *sink, const std::atomic<bool> *focused = nullptr,
                       QObject *parent = nullptr);

    void begin(int intervalMs, int jitterMs, MouseButton button, bool doubleClick, int limit);
    void end();
    void setFocusRequired(bool required) { m_focusRequired = required; }

    bool clicking() const { return m_running.load(std::memory_order_relaxed); }

signals:
    void progressed(qint64 clicks);
    void stopped();
    void failed();

protected:
    void run() override;

private:
    bool permitted() const;

    ClickSink *m_sink;
    const std::atomic<bool> *m_focused;
    std::atomic<bool> m_focusRequired{false};
    std::atomic<bool> m_running{false};
    std::atomic<int> m_intervalMs{100};
    std::atomic<int> m_jitterMs{0};
    std::atomic<int> m_button{static_cast<int>(MouseButton::Left)};
    std::atomic<bool> m_doubleClick{false};
    std::atomic<int> m_limit{0};
};
