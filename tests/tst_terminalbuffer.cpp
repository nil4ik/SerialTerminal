#include "terminalbuffer.h"

#include <QtTest>
#include <QSignalSpy>

// Tests of TerminalBuffer: how received bytes are cut into records in every mode.
class TestTerminalBuffer : public QObject
{
    Q_OBJECT

private:
    // Makes settings for a test: record mode, end-of-record symbol and Timed interval.
    static SerialSessionSettings settings(LogMode mode, const QString &delimiter = "#", int flushIntervalMs = 1000)
    {
        SerialSessionSettings s;
        s.logMode = mode;
        s.packetDelimiter = delimiter;
        s.fieldDelimiter = ';';
        s.flushIntervalMs = flushIntervalMs;
        return s;
    }

    // Returns all records that the buffer has sent, as a list of texts.
    static QStringList frames(const QSignalSpy &spy)
    {
        QStringList result;
        for (const QList<QVariant> &arguments : spy)
            result << arguments.at(0).toString();
        return result;
    }

private slots:
    // Delimiter: a whole record in one piece gives exactly one record.
    void delimiterWholeRecord()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("sssss12;TTT215;DD1;@23#");

        QCOMPARE(frames(spy), QStringList{"sssss12;TTT215;DD1;@23#"});
    }

    // Delimiter: a record that comes in three pieces is joined into one record,
    // and nothing is sent before the end-of-record symbol arrives.
    void delimiterRecordSplitIntoChunks()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("sssss12;T");
        buffer.processIncomingBytes("TT215;DD");
        QCOMPARE(spy.count(), 0);
        buffer.processIncomingBytes("1;@23#");

        QCOMPARE(frames(spy), QStringList{"sssss12;TTT215;DD1;@23#"});
    }

    // Delimiter: one piece with three records gives three separate records.
    void delimiterSeveralRecordsInOneChunk()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("a;1#b;2#c;3#");

        QCOMPARE(frames(spy), (QStringList{"a;1#", "b;2#", "c;3#"}));
    }

    // Delimiter CRLF: the end of a record is found even when CR and LF come in different pieces.
    void delimiterCrLfSplitBetweenChunks()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames, "\r\n");
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("a;1\r");
        QCOMPARE(spy.count(), 0);
        buffer.processIncomingBytes("\nb;2\r\n");

        QCOMPARE(frames(spy), (QStringList{"a;1", "b;2"}));
    }

    // Delimiter LF: a device that ends lines with CR+LF is read correctly (CR is removed).
    void delimiterLfReadsCrLfDevice()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames, "\n");
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("a;1\r\nb;2\r\n");

        QCOMPARE(frames(spy), (QStringList{"a;1", "b;2"}));
    }

    // Delimiter: empty lines and lines with only spaces are not shown as records.
    void delimiterEmptyRecordsSkipped()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames, "\r\n");
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("\r\na;1\r\n\r\n   \r\nb;2\r\n");

        QCOMPARE(frames(spy), (QStringList{"a;1", "b;2"}));
    }

    // Delimiter: an unfinished record waits in the buffer and is completed by the next piece.
    void delimiterIncompleteRecordStaysInBuffer()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("a;1#b;");
        QCOMPARE(frames(spy), QStringList{"a;1#"});

        buffer.processIncomingBytes("2#");
        QCOMPARE(frames(spy), (QStringList{"a;1#", "b;2#"}));
    }

    // Delimiter: if the end-of-record symbol never comes, the buffer is emptied at the limit
    // and the problem is reported once; after normal records it can be reported again.
    void delimiterMissingIsReportedOnce()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);
        QSignalSpy missing(&buffer, &TerminalBuffer::delimiterNotFound);

        for (int i = 0; i < 500; ++i)
            buffer.processIncomingBytes("sssss12;TTT215;DD1;@23$");
        QCOMPARE(spy.count(), 0);
        QCOMPARE(missing.count(), 1);
        QVERIFY(frames(missing).first().startsWith("sssss12;TTT215;DD1;@23$sssss12"));
        QVERIFY(frames(missing).first().size() <= TerminalBuffer::MaxPendingBytes + 23);

        buffer.processIncomingBytes("end of lost record#a;1#");
        QCOMPARE(frames(spy), QStringList{"a;1#"});

        buffer.processIncomingBytes(QByteArray(TerminalBuffer::MaxPendingBytes + 1, 'x'));
        QCOMPARE(missing.count(), 2);
    }

    // Delimiter: a record exactly as long as the limit is still received as a whole.
    void delimiterLongestRecordIsReceived()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);
        QSignalSpy missing(&buffer, &TerminalBuffer::delimiterNotFound);

        const QByteArray record(TerminalBuffer::MaxPendingBytes, 'x');
        buffer.processIncomingBytes(record);
        buffer.processIncomingBytes("#");

        QCOMPARE(frames(spy), QStringList{QString::fromUtf8(record) + "#"});
        QCOMPARE(missing.count(), 0);
    }

    // Delimiter: many records in one big piece are all received, the limit is only for an unfinished record.
    void delimiterLimitIgnoresFinishedRecords()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);
        QSignalSpy missing(&buffer, &TerminalBuffer::delimiterNotFound);

        buffer.processIncomingBytes(QByteArray("a;1#").repeated(1000));

        QCOMPARE(spy.count(), 1000);
        QCOMPARE(missing.count(), 0);
    }

    // Timed: everything received during the interval is sent as one record,
    // the buffer is emptied after that, and an empty buffer sends nothing.
    void timedFlushesOnTimerAndClearsBuffer()
    {
        SerialSessionSettings s = settings(LogMode::TimedFlush, "#", 50);
        TerminalBuffer buffer(s);
        buffer.applyLogSettings();
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("a;1#");
        buffer.processIncomingBytes("b;2#");
        QCOMPARE(spy.count(), 0);

        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 2000);
        QCOMPARE(frames(spy), QStringList{"a;1#b;2#"});

        QTest::qWait(200);
        QCOMPARE(spy.count(), 1);

        buffer.processIncomingBytes("c;3#");
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 2000);
        QCOMPARE(frames(spy).last(), QString("c;3#"));
    }

    // Immediate: every piece is sent at once as it is, without joining.
    void immediateEmitsEachChunk()
    {
        SerialSessionSettings s = settings(LogMode::ImmediateChunks);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("sssss12;T");
        buffer.processIncomingBytes("TT215#");

        QCOMPARE(frames(spy), (QStringList{"sssss12;T", "TT215#"}));
    }

    // Applying new settings throws away an unfinished record.
    void settingsChangeClearsBuffer()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("old;1");
        buffer.applyLogSettings();
        buffer.processIncomingBytes("new;2#");

        QCOMPARE(frames(spy), QStringList{"new;2#"});
    }

    // clear() (used when a new port is connected) throws away an unfinished record.
    void clearDropsIncompleteRecord()
    {
        SerialSessionSettings s = settings(LogMode::DelimiterFrames);
        TerminalBuffer buffer(s);
        QSignalSpy spy(&buffer, &TerminalBuffer::frameReady);

        buffer.processIncomingBytes("sssss12;TT");
        buffer.clear();
        buffer.processIncomingBytes("sssss40;TTT300#");

        QCOMPARE(frames(spy), QStringList{"sssss40;TTT300#"});
    }
};

QTEST_GUILESS_MAIN(TestTerminalBuffer)
#include "tst_terminalbuffer.moc"
