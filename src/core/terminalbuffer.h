#ifndef TERMINALBUFFER_H
#define TERMINALBUFFER_H

#include "appsettings.h"

#include <QObject>
#include <QTimer>
#include <QByteArray>

// Collects the bytes coming from the port and cuts them into records
// according to the selected mode (Delimiter, Timed or Immediate).
class TerminalBuffer : public QObject
{
    Q_OBJECT

public:
    static constexpr int MaxPendingBytes = 1024;

    explicit TerminalBuffer(SerialSessionSettings &session, QObject *parent = nullptr);

    void applyLogSettings();
    void clear();

public slots:
    void processIncomingBytes(const QByteArray &data);

signals:
    // Sent every time a complete record is ready.
    void frameReady(const QString &frame);
    // Sent once when MaxPendingBytes have arrived without the end-of-record symbol.
    // "received" is the text that was collected.
    void delimiterNotFound(const QString &received);

private slots:
    void onRxFlushTimer();

private:
    SerialSessionSettings &m_session;
    QTimer m_rxFlushTimer;
    QByteArray m_rxBuffer;
    bool m_skipTail = false;
    bool m_delimiterReported = false;
};

#endif // TERMINALBUFFER_H
