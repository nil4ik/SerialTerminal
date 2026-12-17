#include "datastore.h"

#include <QtTest>

// Tests of DataStore: session storage, counters and line formats.
class TestDataStore : public QObject
{
    Q_OBJECT

private:
    // A fixed time for tests, so the expected text is always the same.
    static QDateTime sampleTime()
    {
        return QDateTime(QDate(2026, 12, 7), QTime(14, 3, 27, 415));
    }

private slots:
    // All lines are stored, but only records from the device are counted.
    void appendCountsOnlyDeviceRecords()
    {
        DataStore store;

        store.append(sampleTime(), false, "Serial connected: COM3", {});
        store.append(sampleTime(), true, "a;1#", {"a", "1"});
        store.append(sampleTime(), true, "b;2#", {"b", "2"});
        store.append(sampleTime(), false, "TX: run", {});

        QCOMPARE(store.entries().size(), 4);
        QCOMPARE(store.dataCount(), 2);
        QCOMPARE(store.receivedCount(), qint64(2));
        QCOMPARE(store.droppedCount(), qint64(0));
        QVERIFY(store.entries().at(1).isData);
        QCOMPARE(store.entries().at(1).fields, (QStringList{"a", "1"}));
        QVERIFY(!store.entries().first().isData);
        QCOMPARE(store.entries().last().text, QString("TX: run"));
    }

    // Clear removes all lines and resets the counters; counting starts again from zero.
    void clearRemovesEverything()
    {
        DataStore store;
        store.append(sampleTime(), true, "a;1#", {"a", "1"});
        store.append(sampleTime(), false, "Serial disconnected", {});

        store.clear();

        QVERIFY(store.entries().isEmpty());
        QCOMPARE(store.dataCount(), 0);

        store.append(sampleTime(), true, "c;3#", {"c", "3"});
        QCOMPARE(store.dataCount(), 1);
    }

    // When the storage is full, the oldest lines are removed and only the last
    // MaxEntries lines stay; the counters of received and removed lines stay correct.
    void storageKeepsOnlyLastLines()
    {
        DataStore store;
        const int extra = 5;
        const int total = DataStore::MaxEntries + extra;
        for (int i = 0; i < total; ++i)
            store.append(sampleTime(), i % 2 == 0, QString::number(i), {});

        QCOMPARE(store.entries().size(), DataStore::MaxEntries);
        QCOMPARE(store.entries().first().text, QString::number(extra));
        QCOMPARE(store.entries().last().text, QString::number(total - 1));
        QCOMPARE(store.droppedCount(), qint64(extra));
        QCOMPARE(store.receivedCount(), qint64((total + 1) / 2));

        int storedData = 0;
        for (const LogEntry &entry : store.entries())
            storedData += entry.isData ? 1 : 0;
        QCOMPARE(store.dataCount(), storedData);

        store.clear();
        QCOMPARE(store.receivedCount(), qint64(0));
        QCOMPARE(store.droppedCount(), qint64(0));
    }

    // A line for a file: with full date and time in front, or only the text.
    void formatEntryWithAndWithoutTime()
    {
        DataStore store;
        const LogEntry &entry = store.append(sampleTime(), true, "a;1#", {"a", "1"});

        QCOMPARE(DataStore::formatEntry(entry, true), QString("[2026-12-07 14:03:27.415] a;1#"));
        QCOMPARE(DataStore::formatEntry(entry, false), QString("a;1#"));
        QCOMPARE(DataStore::fullTime(sampleTime()), QString("2026-12-07 14:03:27.415"));
    }

    // A line for the terminal: with short time (HH:mm:ss) in front, or only the text.
    void formatScreenLineShortTime()
    {
        DataStore store;
        const LogEntry &entry = store.append(sampleTime(), false, "Port not connected", {});

        QCOMPARE(DataStore::formatScreenLine(entry, true), QString("[14:03:27] Port not connected"));
        QCOMPARE(DataStore::formatScreenLine(entry, false), QString("Port not connected"));
    }
};

QTEST_GUILESS_MAIN(TestDataStore)
#include "tst_datastore.moc"
