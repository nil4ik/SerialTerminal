#include "serialconnection.h"

#include <QTimer>
#include <QRandomGenerator>

// Device simulator. This file is built instead of serialconnection.cpp
// (SerialTerminalSim program), so the program can be tested without a real device.
// Instead of COM ports it shows SIM ports; a timer creates test records.

namespace {

// Returns the timer that creates the test records.
QTimer *simTimer(QObject *owner) {
    return owner->findChild<QTimer*>("simTimer");
}

// Takes the interval from the port name: "SIM-100ms" -> 100 ms.
// If the name has no valid number, 500 ms is used.
int intervalFromName(const QString &portName) {
    QString digits = portName;
    digits.remove("SIM-").remove("ms");
    bool ok = false;
    const int ms = digits.toInt(&ok);
    return ok && ms > 0 ? ms : 500;
}

}

// Creates the simulator. On every timer tick a test record is made,
// for example "sssss15;TTT231;DD1;@23#". To test the program's logic:
// every 20th record is short and broken ("sssss13;TTT2#"),
// every 7th record is sent in two halves, like a real port sometimes does.
SerialConnection::SerialConnection(QObject *parent)
    : QObject(parent)
{
    auto *timer = new QTimer(this);
    timer->setObjectName("simTimer");
    timer->setTimerType(Qt::PreciseTimer);

    connect(timer, &QTimer::timeout, this, [this]() {
        static int counter = 0;
        ++counter;
        auto *rng = QRandomGenerator::global();

        QByteArray frame;
        if (counter % 20 == 0) {
            frame = "sssss13;TTT2#";
        } else {
            frame = QString("sssss%1;TTT%2;DD%3;@23#")
                        .arg(rng->bounded(10, 20))
                        .arg(rng->bounded(200, 250))
                        .arg(rng->bounded(0, 2))
                        .toUtf8();
        }

        if (counter % 7 == 0) {
            const int half = frame.size() / 2;
            emit dataReceived(frame.left(half));
            emit dataReceived(frame.mid(half));
        } else {
            emit dataReceived(frame);
        }
    });

    connect(&serial, &QSerialPort::readyRead,
            this, &SerialConnection::onSerialData);
}

// Returns the list of simulated ports (one record every 10, 100, 500 or 1000 ms).
QStringList SerialConnection::availablePortNames() {
    return { "SIM-10ms", "SIM-100ms", "SIM-500ms", "SIM-1000ms" };
}

// Only remembers the port name. Speed and other parameters are not used.
bool SerialConnection::applySerialSettingsToPort(const SerialSessionSettings &session) {
    serial.setPortName(session.portName);
    return true;
}

// "Opens" the port: starts the timer with the interval from the port name.
bool SerialConnection::open() {
    simTimer(this)->start(intervalFromName(serial.portName()));
    return true;
}

// "Closes" the port: stops the timer.
void SerialConnection::close() {
    simTimer(this)->stop();
}

// The port counts as open while the timer is running.
bool SerialConnection::isOpen() const {
    return simTimer(const_cast<SerialConnection*>(this))->isActive();
}

// The simulator has no errors, so the text is always empty.
QString SerialConnection::errorString() const {
    return QString();
}

// Not used in the simulator: data comes from the timer, not from a real port.
void SerialConnection::onSerialData() {
}

// Does not send anything anywhere, only shows "TX: ..." in the terminal,
// so the Send button can be tested.
void SerialConnection::sendCommand(const QString &cmd, TerminatorMode terminatorMode) {
    Q_UNUSED(terminatorMode);
    QString trimmed = cmd.trimmed();
    if (trimmed.isEmpty()) return;

    if (!isOpen()) {
        emit logMessage("Port not connected");
        return;
    }

    emit logMessage("TX: " + trimmed);
}
