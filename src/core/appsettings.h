#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <QString>
#include <QList>
#include <QChar>

// Number of data bits in one serial character.
// The values match QSerialPort::DataBits, so old profiles keep working.
enum class DataBits { Data5 = 5, Data6 = 6, Data7 = 7, Data8 = 8 };

// Parity check of the serial port (same values as QSerialPort::Parity).
enum class Parity { None = 0, Even = 2, Odd = 3, Space = 4, Mark = 5 };

// Number of stop bits (same values as QSerialPort::StopBits).
enum class StopBits { One = 1, Two = 2, OneAndHalf = 3 };

// Flow control of the serial port (same values as QSerialPort::FlowControl).
enum class FlowControl { None = 0, Hardware = 1, Software = 2 };

// End-of-line characters added to every command sent with Send.
enum class TerminatorMode { None, CR, LF, CRLF };

// How received bytes are turned into records:
// TimedFlush - everything collected during the interval is one record;
// DelimiterFrames - a record ends with the end-of-record symbol (#, CR, LF or CRLF);
// ImmediateChunks - every piece of data is shown as soon as it arrives.
enum class LogMode { TimedFlush, DelimiterFrames, ImmediateChunks };

// Settings of one row of the fields table (one field of a record).
struct FieldConfig {
    QString label;
    int remFirst = 0;
    int remLast = 0;
    double divisor = 1.0;
};

// All settings of the program. One object of this structure is saved as a profile.
struct SerialSessionSettings
{
    QString portName;
    int baudRate;
    DataBits dataBits;
    Parity parity;
    StopBits stopBits;
    FlowControl flowControl;

    TerminatorMode terminatorMode;
    QString activeProfilePath;

    LogMode logMode;
    int flushIntervalMs;

    QString packetDelimiter;
    QChar fieldDelimiter;


    QList<FieldConfig> fieldParsers;
    int activeGraphIndex = -1;

    bool showTime = false;
};

#endif // APPSETTINGS_H
