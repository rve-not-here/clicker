#pragma once

#include <QList>
#include <QString>
#include <QThread>

#include <atomic>

// Where an Auto Key press goes. The app uses a virtual keyboard on
// /dev/uinput; tests use a fake sink.
class KeySink {
public:
    virtual ~KeySink() = default;
    virtual bool open(QString *error) = 0;
    virtual bool isOpen() const = 0;
    virtual bool press(int keyCode) = 0;
};

class UinputKeyboardSink : public KeySink {
public:
    UinputKeyboardSink() = default;
    ~UinputKeyboardSink() override;

    bool open(QString *error) override;
    bool isOpen() const override { return m_fd >= 0; }
    bool press(int keyCode) override;

private:
    int m_fd = -1;
};

// Presses one configured key per interval, cycling through the key list. It
// only sends a key while the focus predicate is true, so Auto Key never types
// into another application.
class AutoKeyLoop : public QThread {
    Q_OBJECT

public:
    AutoKeyLoop(KeySink *sink, const std::atomic<bool> *focused, QObject *parent = nullptr);
    ~AutoKeyLoop() override;

    void begin(const QList<int> &keys, int intervalMs, qint64 startCount = 0);
    void end();
    void setInterval(int intervalMs);

    bool keying() const { return m_running.load(std::memory_order_relaxed); }

signals:
    void progressed(qint64 presses);
    void stopped();
    void failed();

protected:
    void run() override;

private:
    KeySink *m_sink;
    const std::atomic<bool> *m_focused;
    std::atomic<bool> m_running{false};
    std::atomic<int> m_intervalMs{200};
    qint64 m_startCount = 0;
    QList<int> m_keys;
};
