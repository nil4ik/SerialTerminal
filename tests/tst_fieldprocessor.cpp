#include "fieldprocessor.h"

#include <QtTest>

// Tests of FieldProcessor: splitting records into fields and turning fields into numbers.
class TestFieldProcessor : public QObject
{
    Q_OBJECT

private:
    // Makes one row of the fields table for a test.
    static FieldConfig field(const QString &label, int remFirst, int remLast, double divisor)
    {
        FieldConfig fc;
        fc.label = label;
        fc.remFirst = remFirst;
        fc.remLast = remLast;
        fc.divisor = divisor;
        return fc;
    }

    // Makes test settings: Delimiter "#", separator ";", three table rows, Plot on row 2.
    static SerialSessionSettings settings()
    {
        SerialSessionSettings s;
        s.logMode = LogMode::DelimiterFrames;
        s.packetDelimiter = "#";
        s.fieldDelimiter = ';';
        s.fieldParsers = {
            field("Speed", 5, 0, 1.0),
            field("Temperature", 3, 0, 10.0),
            field("", 2, 0, 1.0)
        };
        s.activeGraphIndex = 1;
        return s;
    }

private slots:
    // The end-of-record symbol is removed and the record is split into four fields.
    void splitFrameRemovesRecordDelimiter()
    {
        QStringList parts;
        QVERIFY(FieldProcessor::splitFrame("sssss12;TTT215;DD1;@23#", settings(), parts));
        QCOMPARE(parts, (QStringList{"sssss12", "TTT215", "DD1", "@23"}));
    }

    // In other modes the "#" symbol is not removed and stays inside the fields.
    void splitFrameKeepsDelimiterOutsideDelimiterMode()
    {
        SerialSessionSettings s = settings();
        s.logMode = LogMode::TimedFlush;

        QStringList parts;
        QVERIFY(FieldProcessor::splitFrame("a;1#b;2#", s, parts));
        QCOMPARE(parts, (QStringList{"a", "1#b", "2#"}));
    }

    // Without a field separator the record is not split.
    void splitFrameWithoutFieldDelimiterFails()
    {
        SerialSessionSettings s = settings();
        s.fieldDelimiter = QChar();

        QStringList parts;
        QVERIFY(!FieldProcessor::splitFrame("a;1#", s, parts));
        QVERIFY(parts.isEmpty());
    }

    // Test data for the next test: text, characters to cut, expected text and number.
    void processFieldRemovesFirstAndLast_data()
    {
        QTest::addColumn<QString>("raw");
        QTest::addColumn<int>("remFirst");
        QTest::addColumn<int>("remLast");
        QTest::addColumn<QString>("cleaned");
        QTest::addColumn<double>("value");

        QTest::newRow("first only") << "TTT215" << 3 << 0 << "215" << 215.0;
        QTest::newRow("last only") << "215ms" << 0 << 2 << "215" << 215.0;
        QTest::newRow("both sides") << "x12.5ms" << 1 << 2 << "12.5" << 12.5;
        QTest::newRow("nothing removed") << "-7" << 0 << 0 << "-7" << -7.0;
    }

    // Rem. First and Rem. Last cut the right characters and the rest becomes a number.
    void processFieldRemovesFirstAndLast()
    {
        QFETCH(QString, raw);
        QFETCH(int, remFirst);
        QFETCH(int, remLast);
        QFETCH(QString, cleaned);
        QFETCH(double, value);

        double result = 0.0;
        QString resultText;
        QVERIFY(FieldProcessor::processField(raw, field("", remFirst, remLast, 1.0), result, resultText));
        QCOMPARE(resultText, cleaned);
        QCOMPARE(result, value);
    }

    // Test data for the next test: cases where nothing is left after cutting.
    void processFieldRemovingWholeTextGivesEmpty_data()
    {
        QTest::addColumn<QString>("raw");
        QTest::addColumn<int>("remFirst");
        QTest::addColumn<int>("remLast");

        QTest::newRow("equal to length") << "abc" << 3 << 0;
        QTest::newRow("sum equal to length") << "abc" << 2 << 1;
        QTest::newRow("longer than text") << "abc" << 2 << 5;
        QTest::newRow("empty field") << "" << 0 << 0;
    }

    // If everything is cut, the result is empty text and the value is not changed.
    void processFieldRemovingWholeTextGivesEmpty()
    {
        QFETCH(QString, raw);
        QFETCH(int, remFirst);
        QFETCH(int, remLast);

        double value = 123.0;
        QString cleaned = "not empty";
        QVERIFY(!FieldProcessor::processField(raw, field("", remFirst, remLast, 1.0), value, cleaned));
        QVERIFY(cleaned.isEmpty());
        QCOMPARE(value, 123.0);
    }

    // The number is divided by Divisor: 215 / 10 = 21.5.
    void processFieldDividesByDivisor()
    {
        double value = 0.0;
        QString cleaned;
        QVERIFY(FieldProcessor::processField("TTT215", field("", 3, 0, 10.0), value, cleaned));
        QCOMPARE(value, 21.5);
    }

    // Divisor 0 is treated as 1, so there is no division by zero.
    void processFieldZeroDivisorUsesOne()
    {
        double value = 0.0;
        QString cleaned;
        QVERIFY(FieldProcessor::processField("TTT215", field("", 3, 0, 0.0), value, cleaned));
        QCOMPARE(value, 215.0);
    }

    // Text that is not a number is not converted; Preview shows the cut text instead.
    void processFieldNonNumericValue()
    {
        double value = 0.0;
        QString cleaned;
        QVERIFY(!FieldProcessor::processField("DDx1", field("", 2, 0, 1.0), value, cleaned));
        QCOMPARE(cleaned, QString("x1"));
        QCOMPARE(FieldProcessor::previewText("DDx1", 2, 0, 1.0), QString("x1"));
        QCOMPARE(FieldProcessor::previewText("TTT215", 3, 0, 10.0), QString("21.50"));
    }

    // Processed gives the number after the table settings, Raw gives the field as received.
    // A field without a table row stays text.
    void fieldValueProcessedAndRaw()
    {
        const SerialSessionSettings s = settings();

        const QVariant processed = FieldProcessor::fieldValue("TTT215", s, 1, true);
        QCOMPARE(processed.typeId(), int(QMetaType::Double));
        QCOMPARE(processed.toDouble(), 21.5);

        const QVariant raw = FieldProcessor::fieldValue("TTT215", s, 1, false);
        QCOMPARE(raw.typeId(), int(QMetaType::QString));
        QCOMPARE(raw.toString(), QString("TTT215"));

        const QVariant rawNumber = FieldProcessor::fieldValue("42", s, 1, false);
        QCOMPARE(rawNumber.typeId(), int(QMetaType::Double));
        QCOMPARE(rawNumber.toDouble(), 42.0);

        const QVariant withoutTableRow = FieldProcessor::fieldValue("@23", s, 3, true);
        QCOMPARE(withoutTableRow.typeId(), int(QMetaType::QString));
        QCOMPARE(withoutTableRow.toString(), QString("@23"));
    }

    // A field without a name gets the name "Field N" (numbering from 1).
    void fieldLabelFallsBackToFieldN()
    {
        const SerialSessionSettings s = settings();
        QCOMPARE(FieldProcessor::fieldLabel(s, 0), QString("Speed"));
        QCOMPARE(FieldProcessor::fieldLabel(s, 2), QString("Field 3"));
        QCOMPARE(FieldProcessor::fieldLabel(s, 4), QString("Field 5"));
    }

    // The graph takes the field selected with Plot; with no Plot or too few fields there is no value.
    void graphValueUsesSelectedField()
    {
        SerialSessionSettings s = settings();
        const QStringList parts{"sssss12", "TTT215", "DD1", "@23"};

        double value = 0.0;
        QString label;
        QVERIFY(FieldProcessor::graphValue(parts, s, value, label));
        QCOMPARE(value, 21.5);
        QCOMPARE(label, QString("Temperature"));

        s.activeGraphIndex = -1;
        QVERIFY(!FieldProcessor::graphValue(parts, s, value, label));

        s.activeGraphIndex = 1;
        QVERIFY(!FieldProcessor::graphValue(QStringList{"sssss12"}, s, value, label));
    }
};

QTEST_GUILESS_MAIN(TestFieldProcessor)
#include "tst_fieldprocessor.moc"
