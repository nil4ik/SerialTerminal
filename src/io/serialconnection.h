#ifndef SERIALCONNECTION_H
#define SERIALCONNECTION_H

#include "appsettings.h"

#include <QObject>
#include <QSerialPort>
#include <QStringList>

// Works with the real serial (COM) port: opens and closes it,
// receives bytes and sends commands.
class SerialConnection : public QObject
{
    Q_OBJECT

public:
    explicit SerialConnection(QObject *parent = nullptr);

    static QStringList availablePortNames();

    bool applySerialSettingsToPort(const SerialSessionSettings &session);
    bool open();
    void close();
    bool isOpen() const;
    QString errorString() const;

    void sendCommand(const QString &cmd, TerminatorMode terminatorMode);

signals:
    // Sent when new bytes have arrived from the port.
    void dataReceived(const QByteArray &data);
    // Sent when there is a message for the terminal (sent command or error).
    void logMessage(const QString &text);

private slots:
    void onSerialData();

private:
    QSerialPort serial;
};

#endif // SERIALCONNECTION_H
