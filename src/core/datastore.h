#ifndef DATASTORE_H
#define DATASTORE_H

#include <QDateTime>
#include <QList>
#include <QStringList>

// One line of the session: a received record or a sent command (TX: ...).
// For received records the fields are stored already split.
struct LogEntry {
    QDateTime time;
    bool isData = false;
    QString text;
    QStringList fields;
};

// Session storage in memory. Keeps the last MaxEntries lines;
// Save log, Export Excel and Export PDF take their data from here.
class DataStore
{
public:
    static constexpr int MaxEntries = 100000;

    const LogEntry &append(const QDateTime &time, bool isData, const QString &text, const QStringList &fields);
    void clear();

    const QList<LogEntry> &entries() const;
    int dataCount() const;
    qint64 receivedCount() const;
    qint64 droppedCount() const;

    static QString fullTime(const QDateTime &time);
    static QString formatEntry(const LogEntry &entry, bool withTime);
    static QString formatScreenLine(const LogEntry &entry, bool showTime);

private:
    QList<LogEntry> m_entries;
    int m_dataCount = 0;
    qint64 m_receivedCount = 0;
    qint64 m_droppedCount = 0;
};

#endif // DATASTORE_H
