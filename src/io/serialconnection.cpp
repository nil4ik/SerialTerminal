#include "serialconnection.h"

#include <QSerialPortInfo>

// Creates the connection. When the port has new data, onSerialData is called.
SerialConnection::SerialConnection(QObject *parent)
    : QObject(parent)
{
    connect(&serial, &QSerialPort::readyRead,
            this, &SerialConnection::onSerialData);
}

// Returns the names of all COM ports that exist in the system right now.
QStringList SerialConnection::availablePortNames() {
    QStringList names;

    const auto ports = QSerialPortInfo::availablePorts();

    for (const QSerialPortInfo &info : ports)
        names << info.portName();

    return names;
}

// Sets the port name, speed, data bits, parity, stop bits and flow control
// from the settings. Returns false if the speed cannot be set.
bool SerialConnection::applySerialSettingsToPort(const SerialSessionSettings &session) {
    serial.setPortName(session.portName);

    if (!serial.setBaudRate(session.baudRate)) {
        emit logMessage("Failed to set baud rate: " + QString::number(session.baudRate));
        return false;
    }

    // The program's own enums have the same numbers as QSerialPort, so they are converted directly.
    serial.setDataBits(static_cast<QSerialPort::DataBits>(static_cast<int>(session.dataBits)));
    serial.setParity(static_cast<QSerialPort::Parity>(static_cast<int>(session.parity)));
    serial.setStopBits(static_cast<QSerialPort::StopBits>(static_cast<int>(session.stopBits)));
    serial.setFlowControl(static_cast<QSerialPort::FlowControl>(static_cast<int>(session.flowControl)));

    return true;
}

// Opens the port for reading and writing. Returns false on error.
bool SerialConnection::open() {
    return serial.open(QIODevice::ReadWrite);
}

// Closes the port.
void SerialConnection::close() {
    serial.close();
}

// Returns true if the port is open.
bool SerialConnection::isOpen() const {
    return serial.isOpen();
}

// Returns the text of the last port error.
QString SerialConnection::errorString() const {
    return serial.errorString();
}

// Called when the port has new data: reads all bytes and sends them on.
void SerialConnection::onSerialData() {
    if (!serial.isOpen()) return;
    const QByteArray data = serial.readAll();
    if (data.isEmpty()) return;
    emit dataReceived(data);
}

// Sends a command to the device. Spaces around the command are removed,
// then the selected end-of-line characters are added (none, CR, LF or CR+LF).
// The command is also shown in the terminal as "TX: ...".
void SerialConnection::sendCommand(const QString &cmd, TerminatorMode terminatorMode) {
    QString trimmed = cmd.trimmed();
    if (trimmed.isEmpty()) return;

    if (!serial.isOpen()) {
        emit logMessage("Port not connected");
        return;
    }

    QString finalCommand = trimmed;

    switch (terminatorMode) {
    case TerminatorMode::None:
        break;
    case TerminatorMode::CR:
        finalCommand += "\r";
        break;
    case TerminatorMode::LF:
        finalCommand += "\n";
        break;
    case TerminatorMode::CRLF:
        finalCommand += "\r\n";
        break;
    }

    emit logMessage("TX: " + trimmed);
    serial.write(finalCommand.toUtf8());
}
