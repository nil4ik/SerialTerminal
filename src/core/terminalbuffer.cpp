#include "terminalbuffer.h"

// Creates the buffer. It reads the mode and the end-of-record symbol
// directly from the shared settings, so changes apply immediately.
TerminalBuffer::TerminalBuffer(SerialSessionSettings &session, QObject *parent)
    : QObject(parent)
    , m_session(session)
{
    connect(&m_rxFlushTimer, &QTimer::timeout, this, &TerminalBuffer::onRxFlushTimer);
    m_rxFlushTimer.stop();
}

// Receives a piece of data from the port and decides when a record is ready.
// Immediate: the piece is sent on at once.
// Timed: the piece is only stored; the timer sends everything later.
// Delimiter: pieces are joined, and every part ending with the
// end-of-record symbol becomes one record. The rest waits for more data.
// If more than MaxPendingBytes are waiting and the symbol still has not come,
// the data is thrown away and the user is told about it once.
void TerminalBuffer::processIncomingBytes(const QByteArray &data) {
    switch (m_session.logMode) {
    case LogMode::ImmediateChunks:
    {
        emit frameReady(QString::fromUtf8(data));
        break;
    }
    case LogMode::TimedFlush:
    {
        m_rxBuffer.append(data);
        break;
    }

    case LogMode::DelimiterFrames:
    {
        m_rxBuffer.append(data);

        // The end of a record can be one symbol (#) or two bytes (CR LF).
        QByteArray delim = m_session.packetDelimiter.toUtf8();
        if (delim.isEmpty())
            delim = "#";

        // Take out every complete record that is already in the buffer.
        while (true) {
            int end = m_rxBuffer.indexOf(delim);
            if (end == -1) break;

            QByteArray frameBytes = m_rxBuffer.left(end + delim.size());
            m_rxBuffer.remove(0, end + delim.size());

            // The beginning of this record was thrown away, so its end is skipped too.
            if (m_skipTail) {
                m_skipTail = false;
                continue;
            }

            // Spaces and line breaks around the record are removed; empty records are skipped.
            QString frame = QString::fromUtf8(frameBytes).trimmed();
            if (!frame.isEmpty()) {
                m_delimiterReported = false;
                emit frameReady(frame);
            }
        }

        // Too much data without the end-of-record symbol: most likely a wrong setting.
        if (m_rxBuffer.size() > MaxPendingBytes) {
            const QString received = QString::fromUtf8(m_rxBuffer);
            m_rxBuffer.clear();
            m_skipTail = true;
            if (!m_delimiterReported) {
                m_delimiterReported = true;
                emit delimiterNotFound(received);
            }
        }
        break;
    }
    }
}

// Throws away an unfinished record. Used when a new port is connected,
// so that a piece of the old device's data does not stick to the new data.
void TerminalBuffer::clear() {
    m_rxBuffer.clear();
    m_skipTail = false;
    m_delimiterReported = false;
}

// Applies new settings: empties the buffer and starts the timer
// if the Timed mode is selected.
void TerminalBuffer::applyLogSettings() {
    m_rxFlushTimer.stop();
    clear();

    switch (m_session.logMode) {
    case LogMode::TimedFlush:
        if (m_session.flushIntervalMs < 1)
            m_session.flushIntervalMs = 1;

        m_rxFlushTimer.start(m_session.flushIntervalMs);
        break;

    case LogMode::DelimiterFrames:
        break;

    case LogMode::ImmediateChunks:
        break;
    }
}

// Timed mode: called every N milliseconds. Everything collected
// since the last call is sent on as one record.
void TerminalBuffer::onRxFlushTimer() {
    if (m_session.logMode != LogMode::TimedFlush)
        return;

    if (m_rxBuffer.isEmpty())
        return;

    emit frameReady(QString::fromUtf8(m_rxBuffer));
    m_rxBuffer.clear();
}
