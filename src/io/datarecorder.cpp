#include "datarecorder.h"

// When the program closes, the recording is stopped and the file is closed correctly.
DataRecorder::~DataRecorder()
{
    stop();
}

// Starts recording into a file. If the file already exists,
// new lines are added to the end of it. Returns false if the file cannot be opened.
bool DataRecorder::start(const QString &filePath, bool withTime) {
    stop();

    m_file.setFileName(filePath);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        m_errorString = m_file.errorString();
        return false;
    }

    m_stream.setDevice(&m_file);
    m_stream.setEncoding(QStringConverter::Utf8);
    m_stream.resetStatus();

    m_withTime = withTime;
    return true;
}

// Stops recording: writes everything left to the disk and closes the file.
void DataRecorder::stop() {
    if (!m_file.isOpen())
        return;

    m_stream.flush();
    m_file.flush();
    m_stream.setDevice(nullptr);
    m_file.close();
}

// Returns true while recording is running.
bool DataRecorder::isRecording() const {
    return m_file.isOpen();
}

// Writes one line to the file and saves it to the disk at once.
// If writing fails (for example the disk is full), the file is closed,
// the error is remembered and false is returned.
bool DataRecorder::writeEntry(const LogEntry &entry) {
    if (!m_file.isOpen())
        return false;

    m_stream << DataStore::formatEntry(entry, m_withTime) << '\n';
    m_stream.flush();

    if (m_stream.status() != QTextStream::Ok || !m_file.flush()) {
        m_errorString = m_file.errorString();
        m_stream.setDevice(nullptr);
        m_file.close();
        return false;
    }

    return true;
}

// Returns the text of the last file error.
QString DataRecorder::errorString() const {
    return m_errorString;
}
