#include "profilemanager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QStandardPaths>

// Returns the factory settings: 9600 8N1, Delimiter mode with "#",
// field separator ";" and 5 empty fields in the table.
SerialSessionSettings ProfileManager::buildDefaultSettings() {
    SerialSessionSettings s;

    s.portName = QString();
    s.baudRate = 9600;
    s.dataBits = DataBits::Data8;
    s.parity = Parity::None;
    s.stopBits = StopBits::One;
    s.flowControl = FlowControl::None;
    s.terminatorMode = TerminatorMode::None;

    s.logMode = LogMode::DelimiterFrames;
    s.showTime = false;
    s.flushIntervalMs = 1000;
    s.packetDelimiter = "#";
    s.fieldDelimiter = ';';


    s.activeProfilePath = "";

    s.activeGraphIndex = -1;
    s.fieldParsers.clear();
    for (int i = 0; i < 5; ++i) {
        FieldConfig fc;
        fc.label = "Field " + QString::number(i + 1);
        s.fieldParsers.append(fc);
    }

    return s;
}

// Compares two sets of settings. Used to show "*" next to the profile name
// when the current settings differ from the saved profile.
// The port name is not compared.
bool ProfileManager::sameProfileContent(const SerialSessionSettings &a, const SerialSessionSettings &b) {
    if (a.baudRate != b.baudRate || a.dataBits != b.dataBits || a.parity != b.parity ||
        a.stopBits != b.stopBits || a.flowControl != b.flowControl ||
        a.terminatorMode != b.terminatorMode ||
        a.logMode != b.logMode || a.showTime != b.showTime || a.flushIntervalMs != b.flushIntervalMs ||
        a.packetDelimiter != b.packetDelimiter || a.fieldDelimiter != b.fieldDelimiter ||
        a.activeGraphIndex != b.activeGraphIndex ||
        a.fieldParsers.size() != b.fieldParsers.size())
        return false;

    // The fields table is compared row by row.
    for (int i = 0; i < a.fieldParsers.size(); ++i) {
        const FieldConfig &fa = a.fieldParsers[i];
        const FieldConfig &fb = b.fieldParsers[i];
        if (fa.label != fb.label || fa.remFirst != fb.remFirst ||
            fa.remLast != fb.remLast || fa.divisor != fb.divisor)
            return false;
    }

    return true;
}

// Returns the profiles folder (%LOCALAPPDATA%\SerialTerminal\profiles)
// and creates it if it does not exist yet.
QString ProfileManager::profilesDirPath() {
    QDir configDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    QString path = configDir.filePath(QCoreApplication::applicationName() + "/profiles");

    QDir().mkpath(path);
    return path;
}

// Returns the path of the "Default settings.json" profile file.
QString ProfileManager::defaultProfilePath() {
    return QDir(profilesDirPath()).filePath("Default settings.json");
}

// Makes sure the "Default settings" profile exists.
// If the file is missing, it is created with the factory settings.
void ProfileManager::ensureDefaultProfile() {
    const QString path = defaultProfilePath();
    if (!QFile::exists(path))
        saveProfileToFile(path, buildDefaultSettings());
}

// Reads a profile from a JSON file into the settings.
// If a value is missing in the file, the current value is kept.
// Returns false if the file cannot be opened or is not valid JSON.
bool ProfileManager::loadProfileFromFile(const QString &filePath, SerialSessionSettings &outSettings) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    QJsonObject obj = doc.object();

    // Port parameters. Enums are stored in the file as numbers.
    outSettings.portName = obj.value("portName").toString(outSettings.portName);
    outSettings.baudRate = obj.value("baudRate").toInt(outSettings.baudRate);
    outSettings.dataBits = static_cast<DataBits>(
        obj.value("dataBits").toInt(static_cast<int>(outSettings.dataBits)));
    outSettings.parity = static_cast<Parity>(
        obj.value("parity").toInt(static_cast<int>(outSettings.parity)));
    outSettings.stopBits = static_cast<StopBits>(
        obj.value("stopBits").toInt(static_cast<int>(outSettings.stopBits)));
    outSettings.flowControl = static_cast<FlowControl>(
        obj.value("flowControl").toInt(static_cast<int>(outSettings.flowControl)));

    // Record mode and terminal settings.
    outSettings.terminatorMode = static_cast<TerminatorMode>(
        obj.value("terminatorMode").toInt(static_cast<int>(outSettings.terminatorMode)));
    outSettings.logMode = static_cast<LogMode>(
        obj.value("logMode").toInt(static_cast<int>(outSettings.logMode)));
    outSettings.showTime = obj.value("showTime").toBool(outSettings.showTime);

    outSettings.flushIntervalMs = obj.value("flushIntervalMs").toInt(outSettings.flushIntervalMs);

    // End of record: CR, LF and CRLF are kept as they are, any other value is cut to one symbol.
    {
        QString packetDelim = obj.value("packetDelimiter").toString();
        if (packetDelim == "\r" || packetDelim == "\n" || packetDelim == "\r\n")
            outSettings.packetDelimiter = packetDelim;
        else if (!packetDelim.isEmpty())
            outSettings.packetDelimiter = packetDelim.left(1);
    }

    // Field separator: only the first symbol is used.
    {
        QString fieldDelim = obj.value("fieldDelimiter").toString();
        if (!fieldDelim.isEmpty())
            outSettings.fieldDelimiter = fieldDelim.at(0);
    }


    // Fields table: the old rows are replaced with the rows from the file.
    outSettings.fieldParsers.clear();
    const QJsonArray fieldArray = obj.value("tableFields").toArray();
    for (const QJsonValue &val : fieldArray) {
        QJsonObject fcObj = val.toObject();
        FieldConfig fc;
        fc.label = fcObj.value("label").toString();
        fc.remFirst = fcObj.value("remFirst").toInt(0);
        fc.remLast = fcObj.value("remLast").toInt(0);
        fc.divisor = fcObj.value("divisor").toDouble(1.0);
        outSettings.fieldParsers.append(fc);
    }
    outSettings.activeGraphIndex = obj.value("activeGraphIndex").toInt(-1);

    return true;
}

// Saves the settings to a JSON file. An existing file is overwritten.
// Returns false if the file cannot be written.
bool ProfileManager::saveProfileToFile(const QString &filePath, const SerialSessionSettings &settings) {
    QJsonObject obj;

    obj["portName"] = settings.portName;
    obj["baudRate"] = settings.baudRate;
    obj["dataBits"] = static_cast<int>(settings.dataBits);
    obj["parity"] = static_cast<int>(settings.parity);
    obj["stopBits"] = static_cast<int>(settings.stopBits);
    obj["flowControl"] = static_cast<int>(settings.flowControl);

    obj["terminatorMode"] = static_cast<int>(settings.terminatorMode);
    obj["logMode"] = static_cast<int>(settings.logMode);
    obj["showTime"] = settings.showTime;
    obj["flushIntervalMs"] = settings.flushIntervalMs;

    obj["packetDelimiter"] = settings.packetDelimiter;
    obj["fieldDelimiter"] = QString(settings.fieldDelimiter);


    // Every row of the fields table becomes one object in the "tableFields" list.
    QJsonArray fieldArray;
    for (const FieldConfig &fc : settings.fieldParsers) {
        QJsonObject fcObj;
        fcObj["label"] = fc.label;
        fcObj["remFirst"] = fc.remFirst;
        fcObj["remLast"] = fc.remLast;
        fcObj["divisor"] = fc.divisor;
        fieldArray.append(fcObj);
    }
    obj["tableFields"] = fieldArray;
    obj["activeGraphIndex"] = settings.activeGraphIndex;

    QJsonDocument doc(obj);

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    return true;
}
