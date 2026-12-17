#include "exporter.h"

#include <QtTest>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QTemporaryDir>

#include "xlsxdocument.h"

// Tests of file export: Save log, Excel and PDF (without dialogs).
class TestExporter : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tempDir;
    DataStore m_store;
    SerialSessionSettings m_settings;

    // Makes one row of the fields table for a test.
    static FieldConfig field(const QString &label, int remFirst, double divisor)
    {
        FieldConfig fc;
        fc.label = label;
        fc.remFirst = remFirst;
        fc.divisor = divisor;
        return fc;
    }

    // A fixed time for tests with the given second.
    static QDateTime time(int second)
    {
        return QDateTime(QDate(2026, 12, 7), QTime(14, 3, second, 415));
    }

    // Reads a text file and returns its lines.
    static QStringList readLines(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return {};
        QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
        if (!lines.isEmpty() && lines.last().isEmpty())
            lines.removeLast();
        return lines;
    }

private slots:
    // Runs once before all tests: fills the storage with 3 records and 2 messages
    // and sets up the fields table.
    void initTestCase()
    {
        QVERIFY(m_tempDir.isValid());

        m_store.append(time(1), false, "Serial connected: COM3", {});
        m_store.append(time(2), true, "sssss12;TTT215;DD1;@23#", {"sssss12", "TTT215", "DD1", "@23"});
        m_store.append(time(3), true, "sssss15;TTT218;DD0;@23#", {"sssss15", "TTT218", "DD0", "@23"});
        m_store.append(time(4), false, "TX: run", {});
        m_store.append(time(5), true, "sssss11;TTT221;DD1;@23#", {"sssss11", "TTT221", "DD1", "@23"});

        m_settings.logMode = LogMode::DelimiterFrames;
        m_settings.packetDelimiter = "#";
        m_settings.fieldDelimiter = ';';
        m_settings.fieldParsers = {
            field("Speed", 5, 1.0),
            field("Temperature", 3, 10.0),
            field("", 2, 1.0)
        };
    }

    // Test data for the next test: with time and without time.
    void writeLogLineCountMatchesEntries_data()
    {
        QTest::addColumn<bool>("withTime");
        QTest::newRow("with time") << true;
        QTest::newRow("without time") << false;
    }

    // The log file has one line per stored line, with or without the time in front.
    void writeLogLineCountMatchesEntries()
    {
        QFETCH(bool, withTime);
        const QString path = m_tempDir.filePath(withTime ? "log_time.log" : "log_notime.log");

        QString error;
        QVERIFY(Exporter::writeLog(path, m_store, withTime, error));

        const QStringList lines = readLines(path);
        QCOMPARE(lines.size(), m_store.entries().size());

        static const QRegularExpression timePrefix(R"(^\[\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}\] )");
        for (int i = 0; i < lines.size(); ++i) {
            QCOMPARE(timePrefix.match(lines[i]).hasMatch(), withTime);
            QVERIFY(lines[i].endsWith(m_store.entries().at(i).text));
        }
        if (withTime)
            QCOMPARE(lines.first(), QString("[2026-12-07 14:03:01.415] Serial connected: COM3"));
        else
            QCOMPARE(lines.first(), QString("Serial connected: COM3"));
    }

    // Saving into a folder that does not exist fails and gives an error text.
    void writeLogFailsForMissingFolder()
    {
        QString error;
        QVERIFY(!Exporter::writeLog(m_tempDir.filePath("missing_folder/log.log"), m_store, true, error));
        QVERIFY(!error.isEmpty());
    }

    // Excel Processed with time: header row, Time column, numbers after the table settings.
    void writeExcelProcessedWithTime()
    {
        const QString path = m_tempDir.filePath("processed_time.xlsx");
        int rowCount = 0;
        QVERIFY(Exporter::writeExcel(path, m_store, m_settings, true, true, rowCount));
        QCOMPARE(rowCount, m_store.dataCount());

        QXlsx::Document xlsx(path);
        QCOMPARE(xlsx.read(1, 1).toString(), QString("Time"));
        QCOMPARE(xlsx.read(1, 2).toString(), QString("Speed"));
        QCOMPARE(xlsx.read(1, 3).toString(), QString("Temperature"));
        QCOMPARE(xlsx.read(1, 4).toString(), QString("Field 3"));
        QCOMPARE(xlsx.read(1, 5).toString(), QString("Field 4"));
        QCOMPARE(xlsx.dimension().lastRow(), 1 + m_store.dataCount());
        QCOMPARE(xlsx.dimension().lastColumn(), 5);

        const QVariant timeCell = xlsx.read(2, 1);
        QCOMPARE(timeCell.typeId(), int(QMetaType::QDateTime));
        QVERIFY(qAbs(timeCell.toDateTime().msecsTo(time(2))) <= 1);

        const QVariant speed = xlsx.read(2, 2);
        const QVariant temperature = xlsx.read(2, 3);
        QCOMPARE(speed.typeId(), int(QMetaType::Double));
        QCOMPARE(speed.toDouble(), 12.0);
        QCOMPARE(temperature.typeId(), int(QMetaType::Double));
        QCOMPARE(temperature.toDouble(), 21.5);
        QCOMPARE(xlsx.read(4, 3).toDouble(), 22.1);
        QCOMPARE(xlsx.read(2, 4).toDouble(), 1.0);
        QCOMPARE(xlsx.read(2, 5).toString(), QString("@23"));
    }

    // Excel Raw without time: no Time column, fields exactly as received.
    void writeExcelRawWithoutTime()
    {
        const QString path = m_tempDir.filePath("raw_notime.xlsx");
        int rowCount = 0;
        QVERIFY(Exporter::writeExcel(path, m_store, m_settings, false, false, rowCount));
        QCOMPARE(rowCount, 3);

        QXlsx::Document xlsx(path);
        QCOMPARE(xlsx.read(1, 1).toString(), QString("Speed"));
        QCOMPARE(xlsx.read(1, 4).toString(), QString("Field 4"));
        QCOMPARE(xlsx.dimension().lastColumn(), 4);
        QCOMPARE(xlsx.dimension().lastRow(), 4);

        QCOMPARE(xlsx.read(2, 1).toString(), QString("sssss12"));
        QCOMPARE(xlsx.read(2, 2).typeId(), int(QMetaType::QString));
        QCOMPARE(xlsx.read(2, 2).toString(), QString("TTT215"));
        QCOMPARE(xlsx.read(4, 4).toString(), QString("@23"));
    }

    // The PDF report is created, is not empty and has at least one page.
    void writePdfCreatesNonEmptyDocument()
    {
        const QString path = m_tempDir.filePath("report.pdf");
        QImage chart(400, 200, QImage::Format_ARGB32);
        chart.fill(Qt::white);

        QVERIFY_THROWS_NO_EXCEPTION(Exporter::writePdf(path, chart, m_store, m_settings, true));

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray pdf = file.readAll();
        QVERIFY(pdf.size() > 0);
        QVERIFY(pdf.startsWith("%PDF-"));

        static const QRegularExpression pageObject(R"(/Type\s*/Page[^s])");
        QVERIFY(pageObject.match(QString::fromLatin1(pdf)).hasMatch());
    }

    // Without a graph picture the PDF is not created and an error is reported.
    void writePdfFailsWithoutChartImage()
    {
        const QString path = m_tempDir.filePath("no_chart.pdf");

        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 Exporter::writePdf(path, QImage(), m_store, m_settings, true));
        QVERIFY(!QFile::exists(path));
    }
};

QTEST_MAIN(TestExporter)
#include "tst_exporter.moc"
