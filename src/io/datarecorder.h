#ifndef DATARECORDER_H
#define DATARECORDER_H

#include "datastore.h"

#include <QFile>
#include <QTextStream>

// Record to file: writes every new line to a file right away,
// so the data is not lost even if the program stops.
class DataRecorder
{
public:
    DataRecorder() = default;
    ~DataRecorder();

    bool start(const QString &filePath, bool withTime);
    void stop();
    bool isRecording() const;
    bool writeEntry(const LogEntry &entry);
    QString errorString() const;

private:
    QFile m_file;
    QTextStream m_stream;
    QString m_errorString;
    bool m_withTime = true;
};

#endif // DATARECORDER_H
