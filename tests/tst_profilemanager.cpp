#include "profilemanager.h"
#include "settingsdialog.h"

#include <QtTest>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

// Tests of profiles: saving, loading, damaged files, the default profile and the profiles list.
// The tests use a separate test folder, so the user's real profiles are not touched.
class TestProfileManager : public QObject
{
    Q_OBJECT

private:
    QString m_profilesRoot;

    // Writes the given bytes to a file (used to create damaged profiles).
    static void writeFile(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }

    // Opens a new Settings window and returns the names in its profiles list.
    static QStringList profileListOfNewDialog()
    {
        SerialSessionSettings s = ProfileManager::buildDefaultSettings();
        ProfileManager::ensureDefaultProfile();
        ProfileManager::loadProfileFromFile(ProfileManager::defaultProfilePath(), s);
        s.activeProfilePath = ProfileManager::defaultProfilePath();

        SettingsDialog dialog(s);
        const QComboBox *box = dialog.findChild<QComboBox*>("profilesComboBox");
        QStringList items;
        for (int i = 0; box && i < box->count(); ++i)
            items << box->itemText(i);
        return items;
    }

private slots:
    // Runs once before all tests: turns on the test folders mode.
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName("SerialTerminalTests");
        m_profilesRoot = QFileInfo(ProfileManager::profilesDirPath()).absolutePath();
        qInfo().noquote() << "Test profiles folder:" << ProfileManager::profilesDirPath();
    }

    // Runs before every test: empties the test profiles folder.
    void init()
    {
        QDir dir(ProfileManager::profilesDirPath());
        for (const QString &name : dir.entryList(QDir::Files))
            dir.remove(name);
    }

    // Runs once after all tests: deletes the test folders.
    void cleanupTestCase()
    {
        QDir(m_profilesRoot).removeRecursively();
        QDir().rmdir(QFileInfo(m_profilesRoot).absolutePath());
    }

    // A profile saved to a file and loaded back has exactly the same settings.
    void saveAndLoadRoundTrip()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString path = tempDir.filePath("Device 1.json");

        SerialSessionSettings original = ProfileManager::buildDefaultSettings();
        original.portName = "COM7";
        original.baudRate = 115200;
        original.dataBits = DataBits::Data7;
        original.parity = Parity::Even;
        original.stopBits = StopBits::Two;
        original.flowControl = FlowControl::Hardware;
        original.terminatorMode = TerminatorMode::CRLF;
        original.logMode = LogMode::TimedFlush;
        original.flushIntervalMs = 250;
        original.packetDelimiter = "\r\n";
        original.fieldDelimiter = ',';
        original.showTime = true;
        original.activeGraphIndex = 1;
        original.fieldParsers[1].label = "Temperature";
        original.fieldParsers[1].remFirst = 3;
        original.fieldParsers[1].divisor = 10.0;

        QVERIFY(ProfileManager::saveProfileToFile(path, original));
        QVERIFY(QFile::exists(path));

        SerialSessionSettings loaded = ProfileManager::buildDefaultSettings();
        QVERIFY(ProfileManager::loadProfileFromFile(path, loaded));
        QVERIFY(ProfileManager::sameProfileContent(original, loaded));
        QCOMPARE(loaded.portName, QString("COM7"));
        QCOMPARE(loaded.packetDelimiter, QString("\r\n"));
        QCOMPARE(loaded.fieldParsers.size(), 5);
        QCOMPARE(loaded.fieldParsers[1].label, QString("Temperature"));
    }

    // Test data for the next test: different kinds of damaged or missing files.
    void loadCorruptedProfileFails_data()
    {
        QTest::addColumn<bool>("createFile");
        QTest::addColumn<QByteArray>("content");

        QTest::newRow("broken json") << true << QByteArray("{\"baudRate\": 19200,");
        QTest::newRow("array instead of object") << true << QByteArray("[1, 2, 3]");
        QTest::newRow("plain text") << true << QByteArray("not a profile");
        QTest::newRow("empty file") << true << QByteArray();
        QTest::newRow("missing file") << false << QByteArray();
    }

    // A damaged or missing file is not loaded and the current settings are not changed.
    void loadCorruptedProfileFails()
    {
        QFETCH(bool, createFile);
        QFETCH(QByteArray, content);

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString path = tempDir.filePath("broken.json");
        if (createFile)
            writeFile(path, content);

        const SerialSessionSettings defaults = ProfileManager::buildDefaultSettings();
        SerialSessionSettings loaded = defaults;
        QVERIFY(!ProfileManager::loadProfileFromFile(path, loaded));
        QVERIFY(ProfileManager::sameProfileContent(loaded, defaults));
    }

    // An old profile with unknown and missing values is loaded:
    // known values are taken, unknown ones are ignored.
    void loadOldProfileWithExtraAndMissingKeys()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString path = tempDir.filePath("old.json");
        writeFile(path, R"({"baudRate": 19200, "rtsEnabled": true, "graphEnabled": false, "selectedConfigName": "config_default"})");

        SerialSessionSettings loaded = ProfileManager::buildDefaultSettings();
        QVERIFY(ProfileManager::loadProfileFromFile(path, loaded));
        QCOMPARE(loaded.baudRate, 19200);
        QCOMPARE(loaded.logMode, LogMode::DelimiterFrames);
        QCOMPARE(loaded.packetDelimiter, QString("#"));
        QCOMPARE(loaded.fieldParsers.size(), 0);
        QCOMPARE(loaded.activeGraphIndex, -1);
    }

    // "Default settings" is created with factory settings only if it does not exist;
    // an existing (changed) default profile is not overwritten.
    void ensureDefaultProfileCreatesFileOnce()
    {
        const QString path = ProfileManager::defaultProfilePath();
        QVERIFY(!QFile::exists(path));

        ProfileManager::ensureDefaultProfile();
        QVERIFY(QFile::exists(path));
        QCOMPARE(QFileInfo(path).fileName(), QString("Default settings.json"));

        SerialSessionSettings loaded = ProfileManager::buildDefaultSettings();
        loaded.baudRate = 1;
        QVERIFY(ProfileManager::loadProfileFromFile(path, loaded));
        QVERIFY(ProfileManager::sameProfileContent(loaded, ProfileManager::buildDefaultSettings()));

        SerialSessionSettings changed = ProfileManager::buildDefaultSettings();
        changed.baudRate = 19200;
        QVERIFY(ProfileManager::saveProfileToFile(path, changed));
        ProfileManager::ensureDefaultProfile();
        QVERIFY(ProfileManager::loadProfileFromFile(path, loaded));
        QCOMPARE(loaded.baudRate, 19200);
    }

    // In the profiles list "Default settings" is always first, then the others by name.
    void defaultProfileIsFirstInList()
    {
        const SerialSessionSettings s = ProfileManager::buildDefaultSettings();
        QVERIFY(ProfileManager::saveProfileToFile(QDir(ProfileManager::profilesDirPath()).filePath("Alpha.json"), s));
        QVERIFY(ProfileManager::saveProfileToFile(QDir(ProfileManager::profilesDirPath()).filePath("Zeta.json"), s));

        QCOMPARE(profileListOfNewDialog(), (QStringList{"Default settings", "Alpha", "Zeta"}));
    }

    // A deleted profile file is no longer shown in the list.
    void deletedProfileDisappearsFromList()
    {
        const SerialSessionSettings s = ProfileManager::buildDefaultSettings();
        const QString alpha = QDir(ProfileManager::profilesDirPath()).filePath("Alpha.json");
        const QString zeta = QDir(ProfileManager::profilesDirPath()).filePath("Zeta.json");
        QVERIFY(ProfileManager::saveProfileToFile(alpha, s));
        QVERIFY(ProfileManager::saveProfileToFile(zeta, s));

        QVERIFY(QFile::remove(zeta));

        QCOMPARE(profileListOfNewDialog(), (QStringList{"Default settings", "Alpha"}));
    }

    // The "*" comparison ignores the port and file path,
    // but notices a changed name, end-of-line mode or number of table rows.
    void sameProfileContentDetectsChanges()
    {
        const SerialSessionSettings base = ProfileManager::buildDefaultSettings();

        SerialSessionSettings same = base;
        same.portName = "COM9";
        same.activeProfilePath = "C:/somewhere/profile.json";
        QVERIFY(ProfileManager::sameProfileContent(base, same));

        SerialSessionSettings label = base;
        label.fieldParsers[0].label = "Speed";
        QVERIFY(!ProfileManager::sameProfileContent(base, label));

        SerialSessionSettings terminator = base;
        terminator.terminatorMode = TerminatorMode::CR;
        QVERIFY(!ProfileManager::sameProfileContent(base, terminator));

        SerialSessionSettings rows = base;
        rows.fieldParsers.removeLast();
        QVERIFY(!ProfileManager::sameProfileContent(base, rows));
    }
};

QTEST_MAIN(TestProfileManager)
#include "tst_profilemanager.moc"
