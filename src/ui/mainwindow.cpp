#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "settingsdialog.h"
#include "graphdialog.h"
#include "profilemanager.h"
#include "fieldprocessor.h"
#include "exporter.h"

#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QSettings>
#include <QStandardPaths>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>


// Creates the main window and prepares everything for work:
// 1) creates the graph and settings windows (hidden);
// 2) loads the "Default settings" profile;
// 3) connects the data path: port -> buffer -> processFrame;
// 4) connects all buttons;
// 5) fills the port list.
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_terminalBuffer(m_session)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    m_graphDialog = new GraphDialog(this);
    m_graphDialog->hide();


    // Start with the factory settings, then load the "Default settings" profile over them.
    m_session = ProfileManager::buildDefaultSettings();

    ProfileManager::ensureDefaultProfile();
    const QString defaultPath = ProfileManager::defaultProfilePath();
    ProfileManager::loadProfileFromFile(defaultPath, m_session);
    m_session.activeProfilePath = defaultPath;
    m_terminalBuffer.applyLogSettings();

    // The terminal shows only the last 10,000 lines, older lines are removed.
    ui->logTextEdit->setMaximumBlockCount(10000);

    // Records counter in the status bar.
    m_statsLabel = new QLabel(this);
    ui->statusbar->addPermanentWidget(m_statsLabel);
    updateStats();

    m_settingsDialog = new SettingsDialog(m_session, this);
    m_settingsDialog->hide();

    // Every change in the Settings window is applied at once:
    // new settings are copied, the buffer and the open port get them,
    // and if another field was selected for Plot, the graph starts from empty.
    connect(m_settingsDialog, &SettingsDialog::settingsChangedLive, this, [this](const SerialSessionSettings &updatedSettings) {
        const bool plotFieldChanged = updatedSettings.activeGraphIndex != m_session.activeGraphIndex;
        m_session = updatedSettings;
        m_terminalBuffer.applyLogSettings();
        if (serial.isOpen()) serial.applySerialSettingsToPort(m_session);
        if (plotFieldChanged) m_graphDialog->clearGraph();
    });

    // The X button of the Settings window only hides it.
    connect(m_settingsDialog, &QDialog::rejected, this, [this]() {
        m_settingsDialog->hide();
    });

    // Data path: port messages go to the terminal,
    // received bytes go to the buffer, ready records go to processFrame.
    connect(&serial, &SerialConnection::logMessage, this, &MainWindow::logLine);

    connect(&serial, &SerialConnection::dataReceived,
            &m_terminalBuffer, &TerminalBuffer::processIncomingBytes);

    connect(&m_terminalBuffer, &TerminalBuffer::frameReady, this, &MainWindow::processFrame);
    connect(&m_terminalBuffer, &TerminalBuffer::delimiterNotFound, this, &MainWindow::showDelimiterNotFound);

    // The port list is refreshed every time the user clicks on it (see eventFilter).
    ui->portComboBox->installEventFilter(this);
    refreshPortsDropdown();

    ui->disconnectPortButton->setEnabled(false);

    connect(ui->sendButton, &QPushButton::clicked,
            this, &MainWindow::onSendButtonClicked);

    connect(ui->commandLineEdit, &QLineEdit::returnPressed,
            this, &MainWindow::onSendButtonClicked);

    connect(ui->saveLogButton, &QPushButton::clicked,
            this, &MainWindow::onSaveLogButtonClicked);

    connect(ui->settingsButton, &QPushButton::clicked,
            this, &MainWindow::onSettingsButtonClicked);

    connect(ui->openGraphButton, &QPushButton::clicked,
            this, &MainWindow::onOpenGraphButtonClicked);

    connect(ui->exportPdfButton, &QPushButton::clicked,
            this, &MainWindow::onExportPdfButtonClicked);

    connect(ui->exportExcelButton, &QPushButton::clicked,
            this, &MainWindow::onExportExcelButtonClicked);

    connect(ui->startRecordingButton, &QPushButton::clicked,
            this, &MainWindow::onStartRecordingButtonClicked);

    connect(ui->stopRecordingButton, &QPushButton::clicked,
            this, &MainWindow::onStopRecordingButtonClicked);

    // Clear button: empties the terminal, the storage, the counter and the graph.
    // The record file is not touched.
    connect(ui->clearLogButton, &QPushButton::clicked, this, [this]() {
        ui->logTextEdit->clear();
        m_store.clear();
        m_graphDialog->clearGraph();
        updateStats();
    });

    // A port is selected in the list. Steps:
    // 1) skip if the same port is selected again;
    // 2) close the old port if it was open;
    // 3) apply the port settings, clear the unfinished record and open the new port.
    connect(ui->portComboBox, qOverload<int>(&QComboBox::activated),
            this, [this](int index){
                if (index < 0) return;

                QVariant data = ui->portComboBox->itemData(index);
                if (!data.isValid()) return;

                QString id = data.toString();
                if (id.isEmpty()) return;

                if (index == m_lastSelectedPortIndex && id == m_selectedPortId)
                    return;

                m_lastSelectedPortIndex = index;
                m_selectedPortId = id;

                QString text = ui->portComboBox->itemText(index);
                logLine("Port selected: " + text);

                if (serial.isOpen()) {
                    serial.close();
                    logLine("Serial disconnected");
                }

                m_session.portName = m_selectedPortId;

                if (!serial.applySerialSettingsToPort(m_session)) {
                    return;
                }

                // A piece of data from the old port must not stick to the new data.
                m_terminalBuffer.clear();

                if (!serial.open()) {
                    logLine("Failed to open port: " + serial.errorString());
                    ui->disconnectPortButton->setEnabled(true);
                    return;
                }

                logLine("Serial connected: " + m_selectedPortId);
                ui->disconnectPortButton->setEnabled(true);
            });

    // Disconnect button: closes the port and clears the port selection.
    connect(ui->disconnectPortButton, &QPushButton::clicked,
            this, [this]() {
                if (serial.isOpen()) {
                    serial.close();
                    logLine("Serial disconnected");
                }

                m_selectedPortId.clear();
                m_lastSelectedPortIndex = -1;

                ui->portComboBox->setCurrentIndex(-1);

                ui->disconnectPortButton->setEnabled(false);
            });
}

// When the window closes: the record file is closed and the port is closed.
MainWindow::~MainWindow()
{
    m_recorder.stop();

    if (serial.isOpen())
        serial.close();

    delete ui;
}

// Adds a message (not a record from the device) to the terminal,
// for example "Serial connected" or "TX: ...".
void MainWindow::logLine(const QString& text) {
    addEntry(text, false, QStringList());
}

// Updates the Records counter in the status bar. When old lines start
// being removed from the storage, a note is added that exports contain
// only the last lines.
void MainWindow::updateStats() {
    if (m_store.droppedCount() > 0)
        m_statsLabel->setText(tr("Records: %1 (Save log / Excel / PDF: last %2 lines)")
                                  .arg(m_store.receivedCount()).arg(DataStore::MaxEntries));
    else
        m_statsLabel->setText(tr("Records: %1").arg(m_store.receivedCount()));
}

// Adds one line everywhere it has to go:
// to the storage (with the current time), to the terminal,
// to the counter (only records) and to the record file if recording is on.
// If writing to the file fails, recording is stopped and a warning is shown.
void MainWindow::addEntry(const QString &text, bool isData, const QStringList &fields) {
    const LogEntry &entry = m_store.append(QDateTime::currentDateTime(), isData, text, fields);
    ui->logTextEdit->appendPlainText(DataStore::formatScreenLine(entry, m_session.showTime));

    if (isData)
        updateStats();

    if (m_recorder.isRecording() && !m_recorder.writeEntry(entry)) {
        setRecordingUi(false);
        const QString error = m_recorder.errorString();
        // The warning is shown a moment later, so it does not stop the data processing.
        QMetaObject::invokeMethod(this, [this, error]() {
            QMessageBox::warning(this, tr("Recording error"),
                                 tr("Failed to write to recording file:\n%1\n\nRecording stopped.").arg(error));
        }, Qt::QueuedConnection);
    }
}

// Catches a mouse click on the port list and refreshes the list
// before it opens, so newly connected devices appear.
bool MainWindow::eventFilter(QObject *obj, QEvent *event) {
    if (obj == ui->portComboBox && event->type() == QEvent::MouseButtonPress) {
        refreshPortsDropdown();
    }

    return QMainWindow::eventFilter(obj, event);
}

// Fills the port list with the ports that exist right now.
// If the selected port is still there, it stays selected.
// If there are no ports, "(no ports)" is shown and the list is disabled.
void MainWindow::refreshPortsDropdown() {

    QString previousSelectedId = m_selectedPortId;
    ui->portComboBox->clear();

    const QStringList ports = SerialConnection::availablePortNames();

    if (ports.isEmpty()) {
        ui->portComboBox->addItem("(no ports)");
        ui->portComboBox->setEnabled(false);

        m_lastSelectedPortIndex = -1;
        m_selectedPortId.clear();
        return;
    }

    ui->portComboBox->setEnabled(true);
    int indexToSelect = -1;

    // Add every port and remember where the previously selected port is now.
    for (const QString &portName : ports) {
        QString text = portName;
        QString id = portName;
        int newIndex = ui->portComboBox->count();

        ui->portComboBox->addItem(text, id);
        if (!previousSelectedId.isEmpty() && id == previousSelectedId) {
            indexToSelect = newIndex;
        }
    }

    if (indexToSelect >= 0) {
        ui->portComboBox->setCurrentIndex(indexToSelect);
        m_lastSelectedPortIndex = indexToSelect;
        m_selectedPortId = previousSelectedId;

    }
    else {
        ui->portComboBox->setCurrentIndex(-1);
        m_lastSelectedPortIndex = -1;
        m_selectedPortId.clear();
    }

    ui->portComboBox->setPlaceholderText("Select port...");
}

// Handles one ready record from the buffer:
// splits it into fields, saves and shows it, then updates
// the Raw Sample column of the fields table and the graph.
void MainWindow::processFrame(const QString &frame) {
    QStringList parts;
    const bool split = FieldProcessor::splitFrame(frame, m_session, parts);

    addEntry(frame, true, parts);

    if (!split)
        return;

    if (m_settingsDialog) m_settingsDialog->updateTableFromPacket(parts);
    processGraphData(parts);
}

// Tells the user in the terminal that the end-of-record symbol does not come,
// and shows the first 100 characters of the received data, so the right symbol
// can be found. Line breaks are written as \r and \n to make them visible.
void MainWindow::showDelimiterNotFound(const QString &received) {
    QString sample = received.left(100);
    sample.replace("\r", "\\r").replace("\n", "\\n");

    logLine(QString("End of record \"%1\" not found in %2 bytes. Check Settings. Received: %3...")
                .arg(SettingsDialog::delimiterToText(m_session.packetDelimiter))
                .arg(TerminalBuffer::MaxPendingBytes)
                .arg(sample));
}

// Takes the value of the field selected with Plot and adds it
// to the graph as a point (X = current time, Y = value).
void MainWindow::processGraphData(const QStringList &parts) {
    if (!m_graphDialog) return;

    double finalValue = 0.0;
    QString label;
    if (!FieldProcessor::graphValue(parts, m_session, finalValue, label))
        return;

    const qint64 ts = QDateTime::currentMSecsSinceEpoch();
    m_graphDialog->appendPoint(static_cast<qreal>(ts), finalValue, label);
}

// Send button or Enter: sends the command from the input line and clears the line.
void MainWindow::onSendButtonClicked() {
    QString text = ui->commandLineEdit->text();
    serial.sendCommand(text, m_session.terminatorMode);

    ui->commandLineEdit->clear();
}

// Save log button: saves the storage to a .log file.
void MainWindow::onSaveLogButtonClicked() {
    Exporter::saveLog(this, m_store, ui->includeTimeCheckBox->isChecked());
}

// Settings button: shows the Settings window in front of the main window.
void MainWindow::onSettingsButtonClicked() {
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}

// Open graph button: shows the graph window in front of the main window.
void MainWindow::onOpenGraphButtonClicked() {
    if (!m_graphDialog)
        return;

    m_graphDialog->show();
    m_graphDialog->raise();
    m_graphDialog->activateWindow();
}

// Export PDF button: takes a picture of the graph and creates the PDF report.
void MainWindow::onExportPdfButtonClicked() {
    Exporter::exportPdf(this, m_graphDialog->grabChartForExport(), m_store, m_session, ui->includeTimeCheckBox->isChecked());
}

// Export Excel button: creates the Excel file from the storage.
void MainWindow::onExportExcelButtonClicked() {
    Exporter::exportExcel(this, m_store, m_session, ui->includeTimeCheckBox->isChecked());
}

// Switches the Start/Stop Recording buttons: while recording, only Stop is active.
void MainWindow::setRecordingUi(bool recording) {
    ui->startRecordingButton->setEnabled(!recording);
    ui->stopRecordingButton->setEnabled(recording);
}

// Start Recording button. Steps:
// 1) ask whether to write time;
// 2) offer a file name with date and time in the last used folder;
// 3) start recording and remember the folder.
void MainWindow::onStartRecordingButtonClicked() {
    const bool withTime = QMessageBox::question(
        this,
        tr("Record to file"),
        tr("Record with time?"),
        QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;

    QSettings settings;
    const QString defaultDir = settings.value(
        "record/lastDir",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();

    const QString defaultFileName = QDir(defaultDir).filePath(
        QDateTime::currentDateTime().toString("'log_'yyyy-MM-dd_HH-mm-ss") + Exporter::timeTag(withTime) + ".log");

    const QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Record to file"),
        defaultFileName,
        tr("Log files (*.log);;Text files (*.txt)"));

    if (fileName.isEmpty())
        return;

    if (!m_recorder.start(fileName, withTime)) {
        QMessageBox::warning(this, tr("Record to file"),
                             tr("Cannot open file for writing:\n%1").arg(m_recorder.errorString()));
        return;
    }

    settings.setValue("record/lastDir", QFileInfo(fileName).absolutePath());
    setRecordingUi(true);
}

// Stop Recording button: closes the record file.
void MainWindow::onStopRecordingButtonClicked() {
    m_recorder.stop();
    setRecordingUi(false);
}
