#include "terminalbuffer.h"
#include "fieldprocessor.h"

#include <QtTest>
#include <QElapsedTimer>

// Speed test: how fast records are cut and processed,
// compared with the maximum record rate of a 115200 baud serial line.
class TestPerformance : public QObject
{
    Q_OBJECT

private:
    static constexpr int RecordCount = 100000;
    static constexpr int BaudRate = 115200;
    static constexpr int BitsPerByte = 10;

    SerialSessionSettings m_settings;
    int m_processed = 0;
    double m_checksum = 0.0;

    // Does the same work as the program does with every record: splits it and converts all fields.
    void processFrame(const QString &frame)
    {
        QStringList parts;
        if (!FieldProcessor::splitFrame(frame, m_settings, parts))
            return;

        for (int i = 0; i < parts.size() && i < m_settings.fieldParsers.size(); ++i) {
            double value = 0.0;
            QString cleaned;
            if (FieldProcessor::processField(parts[i], m_settings.fieldParsers[i], value, cleaned))
                m_checksum += value;
        }
        ++m_processed;
    }

    // Gives the buffer RecordCount records, one after another.
    void runRecords(TerminalBuffer &buffer, const QByteArray &record)
    {
        m_processed = 0;
        for (int i = 0; i < RecordCount; ++i)
            buffer.processIncomingBytes(record);
    }

    // A test record of 20 bytes.
    static QByteArray record()
    {
        return QByteArrayLiteral("ss12;TTT215;DD1;@23#");
    }

private slots:
    // Runs once before all tests: sets up four fields like a real device.
    void initTestCase()
    {
        m_settings.logMode = LogMode::DelimiterFrames;
        m_settings.packetDelimiter = "#";
        m_settings.fieldDelimiter = ';';

        FieldConfig speed;
        speed.label = "Speed";
        speed.remFirst = 2;
        FieldConfig temperature;
        temperature.label = "Temperature";
        temperature.remFirst = 3;
        temperature.divisor = 10.0;
        FieldConfig state;
        state.label = "State";
        state.remFirst = 2;
        FieldConfig id;
        id.label = "ID";
        id.remFirst = 1;
        m_settings.fieldParsers = {speed, temperature, state, id};

        QCOMPARE(record().size(), 20);
    }

    // Measures the time to process 100,000 records (Qt benchmark).
    void benchmarkTerminalBufferAndFieldProcessor()
    {
        TerminalBuffer buffer(m_settings);
        connect(&buffer, &TerminalBuffer::frameReady, this, &TestPerformance::processFrame);
        const QByteArray data = record();

        QBENCHMARK {
            runRecords(buffer, data);
        }

        QCOMPARE(m_processed, RecordCount);
    }

    // Measures records per second and checks that the program is faster than the serial line.
    // Steps: process 100,000 records and measure the time; calculate how many records
    // per second a 115200 baud line can carry (10 bits per byte); compare the two numbers.
    void throughputComparedToSerialLine()
    {
        TerminalBuffer buffer(m_settings);
        connect(&buffer, &TerminalBuffer::frameReady, this, &TestPerformance::processFrame);
        const QByteArray data = record();

        QElapsedTimer timer;
        timer.start();
        runRecords(buffer, data);
        const qint64 elapsedNs = timer.nsecsElapsed();
        QCOMPARE(m_processed, RecordCount);

        const double elapsedMs = elapsedNs / 1e6;
        const double processedPerSecond = RecordCount / (elapsedNs / 1e9);
        const double linePerSecond = double(BaudRate) / BitsPerByte / data.size();

        qInfo().noquote() << QString("%1 records (%2 bytes each) processed in %3 ms")
                                 .arg(RecordCount).arg(data.size()).arg(elapsedMs, 0, 'f', 1);
        qInfo().noquote() << QString("Processing speed: %1 records/s")
                                 .arg(processedPerSecond, 0, 'f', 0);
        qInfo().noquote() << QString("Maximum on %1 baud (8N1, %2 bits per byte): %3 records/s")
                                 .arg(BaudRate).arg(BitsPerByte).arg(linePerSecond, 0, 'f', 0);
        qInfo().noquote() << QString("Reserve: %1 times faster than the serial line")
                                 .arg(processedPerSecond / linePerSecond, 0, 'f', 1);

        QVERIFY2(processedPerSecond > linePerSecond,
                 "Record processing is slower than the maximum record rate of the serial line");
    }
};

QTEST_GUILESS_MAIN(TestPerformance)
#include "tst_performance.moc"
