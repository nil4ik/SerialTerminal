#include "datastore.h"

// Adds a new line to the storage and returns it.
// If the storage is full, the oldest line is removed first,
// so only the last MaxEntries lines are kept.
const LogEntry &DataStore::append(const QDateTime &time, bool isData, const QString &text, const QStringList &fields) {
    LogEntry entry;
    entry.time = time;
    entry.isData = isData;
    entry.text = text;
    entry.fields = fields;

    // Storage is full: remove the oldest line and count it as dropped.
    if (m_entries.size() >= MaxEntries) {
        if (m_entries.constFirst().isData)
            --m_dataCount;
        m_entries.removeFirst();
        ++m_droppedCount;
    }

    // Only received records are counted, sent commands are not.
    if (isData) {
        ++m_dataCount;
        ++m_receivedCount;
    }

    m_entries.append(entry);
    return m_entries.constLast();
}

// Deletes all lines and resets all counters (Clear button).
void DataStore::clear() {
    m_entries.clear();
    m_dataCount = 0;
    m_receivedCount = 0;
    m_droppedCount = 0;
}

// Returns all lines that are currently in the storage.
const QList<LogEntry> &DataStore::entries() const {
    return m_entries;
}

// Returns how many received records are currently in the storage.
int DataStore::dataCount() const {
    return m_dataCount;
}

// Returns how many records were received since the last Clear,
// including the ones already removed from the storage.
qint64 DataStore::receivedCount() const {
    return m_receivedCount;
}

// Returns how many old lines were removed because the storage was full.
qint64 DataStore::droppedCount() const {
    return m_droppedCount;
}

// Formats a time as full date and time with milliseconds, used in files.
QString DataStore::fullTime(const QDateTime &time) {
    return time.toString("yyyy-MM-dd HH:mm:ss.zzz");
}

// Makes the text of a line for a file: with full time in front or without it.
QString DataStore::formatEntry(const LogEntry &entry, bool withTime) {
    if (!withTime)
        return entry.text;
    return "[" + fullTime(entry.time) + "] " + entry.text;
}

// Makes the text of a line for the terminal: with short time (HH:mm:ss) or without it.
QString DataStore::formatScreenLine(const LogEntry &entry, bool showTime) {
    if (!showTime)
        return entry.text;
    return entry.time.toString("[HH:mm:ss] ") + entry.text;
}
