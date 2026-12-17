#include "settingsdialog.h"
#include "ui_settingsdialog.h"
#include "profilemanager.h"
#include "fieldprocessor.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfoList>
#include <QInputDialog>
#include <QFile>
#include <QMessageBox>
#include <QButtonGroup>
#include <QToolButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>

namespace {

// The opposite of delimiterToText: turns the text from the list into the real symbol.
// Returns false if the text is not CR, LF, CRLF and not a single symbol.
bool textToDelimiter(const QString &text, QString &delimiter) {
    if (text == "CR")
        delimiter = "\r";
    else if (text == "LF")
        delimiter = "\n";
    else if (text == "CRLF")
        delimiter = "\r\n";
    else if (text.size() == 1)
        delimiter = text;
    else
        return false;
    return true;
}

}

// Turns the end-of-record symbol into the text shown in the list:
// "\r" -> "CR", "\n" -> "LF", "\r\n" -> "CRLF", any other symbol stays as it is.
QString SettingsDialog::delimiterToText(const QString &delimiter) {
    if (delimiter == "\r")
        return "CR";
    if (delimiter == "\n")
        return "LF";
    if (delimiter == "\r\n")
        return "CRLF";
    return delimiter;
}

// Creates the Settings window. Steps:
// 1) build the fields table and fill all lists (speeds, data bits, parity...);
// 2) fill the profiles list, the table and all inputs from the current settings;
// 3) remember the saved state of the active profile (for the "*" mark);
// 4) connect every input to notifySettingsChanged, so changes apply at once.
SettingsDialog::SettingsDialog(const SerialSessionSettings &initial,
                             QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::SettingsDialog)
    , m_local(initial)
{
    ui->setupUi(this);
    setupFieldsTable();

    // Only one Plot button in the table can be selected at a time.
    m_plotGroup = new QButtonGroup(this);
    m_plotGroup->setExclusive(true);

    connect(ui->saveProfileButton, &QPushButton::clicked, this, &SettingsDialog::onSaveProfileButtonClicked);
    connect(ui->deleteProfileButton, &QPushButton::clicked, this, &SettingsDialog::onDeleteProfileButtonClicked);

    // Port parameter lists. The speed list is editable, so any speed can be typed in.
    ui->baudRateComboBox->setEditable(true);
    ui->baudRateComboBox->clear();
    for (int br : {1200, 2400, 4800, 9600, 14400, 19200, 28800, 38400, 57600, 115200, 230400}) {
        ui->baudRateComboBox->addItem(QString::number(br), br);
    }

    ui->dataBitsComboBox->clear();
    for (int bits : {5, 6, 7, 8}) {
        ui->dataBitsComboBox->addItem(QString::number(bits), bits);
    }

    ui->stopBitsComboBox->clear();
    for (int sb : {1, 2}) {
        ui->stopBitsComboBox->addItem(QString::number(sb), sb);
    }

    ui->parityComboBox->clear();
    ui->parityComboBox->addItem("None",  static_cast<int>(Parity::None));
    ui->parityComboBox->addItem("Even",  static_cast<int>(Parity::Even));
    ui->parityComboBox->addItem("Odd",   static_cast<int>(Parity::Odd));
    ui->parityComboBox->addItem("Mark",  static_cast<int>(Parity::Mark));
    ui->parityComboBox->addItem("Space", static_cast<int>(Parity::Space));

    ui->flowControlComboBox->clear();
    ui->flowControlComboBox->addItem("None",    static_cast<int>(FlowControl::None));
    ui->flowControlComboBox->addItem("RTS/CTS", static_cast<int>(FlowControl::Hardware));
    ui->flowControlComboBox->addItem("XON/XOFF",static_cast<int>(FlowControl::Software));

    // End-of-record list: #, CR, LF, CRLF, or any single symbol typed by the user.
    ui->flushIntervalSpinBox->setMinimum(1);
    ui->delimiterComboBox->addItem("#");
    ui->delimiterComboBox->addItem("CR");
    ui->delimiterComboBox->addItem("LF");
    ui->delimiterComboBox->addItem("CRLF");
    ui->delimiterComboBox->setItemData(1, "Carriage return (\\r)", Qt::ToolTipRole);
    ui->delimiterComboBox->setItemData(2, "Line feed (\\n)", Qt::ToolTipRole);
    ui->delimiterComboBox->setItemData(3, "Carriage return + line feed (\\r\\n)", Qt::ToolTipRole);
    ui->delimiterComboBox->setInsertPolicy(QComboBox::NoInsert);
    ui->delimiterComboBox->setValidator(
        new QRegularExpressionValidator(QRegularExpression("^(.|CR|LF|CRLF)$"), this));
    ui->fieldDelimiterLineEdit->setMaxLength(1);

    // Selecting a profile in the list loads it at once.
    connect(ui->profilesComboBox, &QComboBox::activated,
            this, [this](int index)
            {
                if (index < 0)
                    return;

                const QString filePath = ui->profilesComboBox->itemData(index).toString();
                if (filePath.isEmpty())
                    return;

                loadProfileFromFile(filePath);
            });

    refreshProfilesList();
    populateTableFromSettings();
    applySettingsToUi();

    // Remember how the active profile looks in its file, to compare with it later.
    if (!m_local.activeProfilePath.isEmpty()) {
        m_profileState = m_local;
        ProfileManager::loadProfileFromFile(m_local.activeProfilePath, m_profileState);
    }
    updateProfileModifiedMark();


    // Every input sends the new settings at once.
    connect(ui->baudRateComboBox, &QComboBox::currentTextChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->dataBitsComboBox, &QComboBox::currentIndexChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->stopBitsComboBox, &QComboBox::currentIndexChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->parityComboBox, &QComboBox::currentIndexChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->flowControlComboBox, &QComboBox::currentIndexChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->showTimeCheckBox, &QCheckBox::toggled, this, &SettingsDialog::notifySettingsChanged);

    // Radio buttons send a signal both when checked and unchecked; only "checked" is used.
    auto terminatorAction = [this](bool checked) { if (checked) notifySettingsChanged(); };
    connect(ui->terminatorCrRadioButton, &QRadioButton::toggled, this, terminatorAction);
    connect(ui->terminatorLfRadioButton, &QRadioButton::toggled, this, terminatorAction);
    connect(ui->terminatorCrlfRadioButton, &QRadioButton::toggled, this, terminatorAction);
    connect(ui->terminatorNoneRadioButton, &QRadioButton::toggled, this, terminatorAction);

    auto logModeAction = [this](bool checked) {
        if (!checked) return;
        updateLogModeInputs();
        notifySettingsChanged();
    };
    connect(ui->delimiterRadioButton, &QRadioButton::toggled, this, logModeAction);
    connect(ui->timedRadioButton, &QRadioButton::toggled, this, logModeAction);
    connect(ui->immediateRadioButton, &QRadioButton::toggled, this, logModeAction);

    connect(ui->flushIntervalSpinBox, &QSpinBox::valueChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->delimiterComboBox, &QComboBox::currentTextChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(ui->fieldDelimiterLineEdit, &QLineEdit::textChanged, this, &SettingsDialog::notifySettingsChanged);

}

// Called after any change in the window: reads all inputs,
// sends the new settings to the main window and updates the "*" mark.
void SettingsDialog::notifySettingsChanged() {
    syncUiToLocal();
    emit settingsChangedLive(m_local);
    updateProfileModifiedMark();
}

// Updates the profile names in the list. The active profile gets " *"
// at the end if the current settings differ from what is saved in its file.
void SettingsDialog::updateProfileModifiedMark() {
    for (int i = 0; i < ui->profilesComboBox->count(); ++i) {
        const QString filePath = ui->profilesComboBox->itemData(i).toString();
        if (filePath.isEmpty())
            continue;

        QString text = QFileInfo(filePath).baseName();
        if (filePath == m_local.activeProfilePath &&
            !ProfileManager::sameProfileContent(m_local, m_profileState))
            text += " *";

        ui->profilesComboBox->setItemText(i, text);
    }
}

// Deletes the window form.
SettingsDialog::~SettingsDialog()
{
    delete ui;
}

// Shows the current settings in all inputs of the window.
// While the inputs are being filled, their signals are blocked,
// so filling them is not taken as a change made by the user.
void SettingsDialog::applySettingsToUi()
{
    const QList<QWidget*> widgets = {
        ui->baudRateComboBox, ui->dataBitsComboBox, ui->stopBitsComboBox,
        ui->parityComboBox, ui->flowControlComboBox,
        ui->terminatorCrRadioButton, ui->terminatorLfRadioButton,
        ui->terminatorCrlfRadioButton, ui->terminatorNoneRadioButton,
        ui->delimiterRadioButton, ui->timedRadioButton, ui->immediateRadioButton,
        ui->delimiterComboBox, ui->fieldDelimiterLineEdit,
        ui->flushIntervalSpinBox,
        ui->showTimeCheckBox
    };
    for (QWidget* w : widgets) w->blockSignals(true);

    // A speed that is not in the list is shown as typed text.
    {
        int idx = ui->baudRateComboBox->findData(m_local.baudRate);
        if (idx >= 0)
            ui->baudRateComboBox->setCurrentIndex(idx);
        else
            ui->baudRateComboBox->setCurrentText(QString::number(m_local.baudRate));
    }

    {
        int targetBits = static_cast<int>(m_local.dataBits);
        int dbIndex = ui->dataBitsComboBox->findData(targetBits);
        if (dbIndex >= 0)
            ui->dataBitsComboBox->setCurrentIndex(dbIndex);
    }

    {
        int targetStop = (m_local.stopBits == StopBits::Two) ? 2 : 1;
        int sbIndex = ui->stopBitsComboBox->findData(targetStop);
        if (sbIndex >= 0)
            ui->stopBitsComboBox->setCurrentIndex(sbIndex);
    }

    {
        int targetParity = static_cast<int>(m_local.parity);
        int pIndex = ui->parityComboBox->findData(targetParity);
        if (pIndex >= 0)
            ui->parityComboBox->setCurrentIndex(pIndex);
    }

    {
        int targetFlow = static_cast<int>(m_local.flowControl);
        int fcIndex = ui->flowControlComboBox->findData(targetFlow);
        if (fcIndex >= 0)
            ui->flowControlComboBox->setCurrentIndex(fcIndex);
    }

    switch (m_local.terminatorMode) {
    case TerminatorMode::CR:
        ui->terminatorCrRadioButton->setChecked(true);
        break;
    case TerminatorMode::LF:
        ui->terminatorLfRadioButton->setChecked(true);
        break;
    case TerminatorMode::CRLF:
        ui->terminatorCrlfRadioButton->setChecked(true);
        break;
    case TerminatorMode::None:
    default:
        ui->terminatorNoneRadioButton->setChecked(true);
        break;
    }

    ui->flushIntervalSpinBox->setValue(m_local.flushIntervalMs);
    ui->delimiterComboBox->setCurrentText(delimiterToText(m_local.packetDelimiter));

    switch (m_local.logMode) {
    case LogMode::TimedFlush:
        ui->timedRadioButton->setChecked(true);
        break;

    case LogMode::ImmediateChunks:
        ui->immediateRadioButton->setChecked(true);
        break;

    case LogMode::DelimiterFrames:
    default:
        ui->delimiterRadioButton->setChecked(true);
        break;
    }
    updateLogModeInputs();

    ui->showTimeCheckBox->setChecked(m_local.showTime);

    ui->fieldDelimiterLineEdit->setText(QString(m_local.fieldDelimiter));

    for (QWidget* w : widgets) w->blockSignals(false);
}

// Enables only the input of the selected record mode:
// the end-of-record list for Delimiter, the interval for Timed.
void SettingsDialog::updateLogModeInputs() {
    ui->delimiterComboBox->setEnabled(ui->delimiterRadioButton->isChecked());
    ui->flushIntervalSpinBox->setEnabled(ui->timedRadioButton->isChecked());
}

// Returns the current settings of the window.
SerialSessionSettings SettingsDialog::session() const {
    return m_local;
}

// Reads all inputs of the window into the settings (the opposite of applySettingsToUi).
// Wrong or empty values are replaced: empty end of record -> "#",
// empty field separator -> ";". The fields table is read row by row.
void SettingsDialog::syncUiToLocal() {
    this->blockSignals(true);

    // A speed is taken only if it is a positive number.
    {
        bool ok = false;
        int baud = ui->baudRateComboBox->currentText().toInt(&ok);
        if (ok && baud > 0)
            m_local.baudRate = baud;
    }

    {
        QVariant dbData = ui->dataBitsComboBox->currentData();
        if (dbData.isValid())
            m_local.dataBits = static_cast<DataBits>(dbData.toInt());
    }

    {
        QVariant sbData = ui->stopBitsComboBox->currentData();
        if (sbData.isValid()) {
            int sb = sbData.toInt();
            if (sb == 1)
                m_local.stopBits = StopBits::One;
            else if (sb == 2)
                m_local.stopBits = StopBits::Two;
        }
    }

    {
        QVariant pData = ui->parityComboBox->currentData();
        if (pData.isValid())
            m_local.parity = static_cast<Parity>(pData.toInt());
    }

    {
        QVariant fcData = ui->flowControlComboBox->currentData();
        if (fcData.isValid())
            m_local.flowControl = static_cast<FlowControl>(fcData.toInt());
    }

    if (ui->terminatorCrRadioButton->isChecked())
        m_local.terminatorMode = TerminatorMode::CR;
    else if (ui->terminatorLfRadioButton->isChecked())
        m_local.terminatorMode = TerminatorMode::LF;
    else if (ui->terminatorCrlfRadioButton->isChecked())
        m_local.terminatorMode = TerminatorMode::CRLF;
    else
        m_local.terminatorMode = TerminatorMode::None;

    if (ui->timedRadioButton->isChecked())
        m_local.logMode = LogMode::TimedFlush;
    else if (ui->immediateRadioButton->isChecked())
        m_local.logMode = LogMode::ImmediateChunks;
    else
        m_local.logMode = LogMode::DelimiterFrames;

    {
        int ms = ui->flushIntervalSpinBox->value();
        m_local.flushIntervalMs = (ms < 1) ? 1000 : ms;
    }

    // While the user is still typing (for example "C" before "CR"),
    // the old end of record is kept.
    {
        const QString text = ui->delimiterComboBox->currentText();
        QString delimiter;
        if (text.isEmpty())
            m_local.packetDelimiter = "#";
        else if (textToDelimiter(text, delimiter))
            m_local.packetDelimiter = delimiter;
    }

    {
        QString fieldText = ui->fieldDelimiterLineEdit->text();
        m_local.fieldDelimiter = fieldText.isEmpty() ? ';' : fieldText.at(0);
    }

    m_local.showTime = ui->showTimeCheckBox->isChecked();

    // Number of the row with the selected Plot button, or -1 if none is selected.
    m_local.activeGraphIndex = m_plotGroup->checkedId();

    // Fields table: columns 2..5 are Label, Rem. First, Rem. Last, Divisor.
    m_local.fieldParsers.clear();
    for (int i = 0; i < ui->fieldsTable->rowCount(); ++i) {
        FieldConfig fc;

        auto *nameEdit = qobject_cast<QLineEdit*>(ui->fieldsTable->cellWidget(i, 2));
        if (nameEdit) fc.label = nameEdit->text();

        auto *remFirst = qobject_cast<QSpinBox*>(ui->fieldsTable->cellWidget(i, 3));
        if (remFirst) fc.remFirst = remFirst->value();

        auto *remLast = qobject_cast<QSpinBox*>(ui->fieldsTable->cellWidget(i, 4));
        if (remLast) fc.remLast = remLast->value();

        auto *divisor = qobject_cast<QDoubleSpinBox*>(ui->fieldsTable->cellWidget(i, 5));
        if (divisor) fc.divisor = divisor->value();

        m_local.fieldParsers.append(fc);
    }

    this->blockSignals(false);
}

// Fills the profiles list: "Default settings" always comes first,
// then all other .json files from the profiles folder sorted by name.
// The active profile is selected in the list.
void SettingsDialog::refreshProfilesList() {
    ui->profilesComboBox->blockSignals(true);
    ui->profilesComboBox->clear();

    ProfileManager::ensureDefaultProfile();
    const QFileInfo defaultFile(ProfileManager::defaultProfilePath());
    ui->profilesComboBox->addItem(defaultFile.baseName(), defaultFile.absoluteFilePath());

    QDir dir(ProfileManager::profilesDirPath());
    QFileInfoList files = dir.entryInfoList(
        QStringList() << "*.json",
        QDir::Files,
        QDir::Name
        );

    for (const QFileInfo &file : files) {
        if (file.absoluteFilePath() == defaultFile.absoluteFilePath())
            continue;
        ui->profilesComboBox->addItem(file.baseName(), file.absoluteFilePath());
    }

    int indexToSelect = 0;
    if (!m_local.activeProfilePath.isEmpty()) {
        int index = ui->profilesComboBox->findData(m_local.activeProfilePath);
        if (index >= 0)
            indexToSelect = index;
    }

    ui->profilesComboBox->setCurrentIndex(indexToSelect);
    ui->profilesComboBox->blockSignals(false);
    updateDeleteButton();
}

// Delete profile is active for every profile except "Default settings".
void SettingsDialog::updateDeleteButton() {
    const QString filePath = ui->profilesComboBox->currentData().toString();
    const bool isDefault = QFileInfo(filePath).absoluteFilePath() ==
                           QFileInfo(ProfileManager::defaultProfilePath()).absoluteFilePath();
    ui->deleteProfileButton->setEnabled(!filePath.isEmpty() && !isDefault);
}

// Delete profile button: asks for confirmation, deletes the profile file
// and switches to "Default settings". The default profile cannot be deleted.
void SettingsDialog::onDeleteProfileButtonClicked() {
    const QString filePath = ui->profilesComboBox->currentData().toString();
    if (filePath.isEmpty() ||
        QFileInfo(filePath).absoluteFilePath() == QFileInfo(ProfileManager::defaultProfilePath()).absoluteFilePath())
        return;

    const QString name = QFileInfo(filePath).baseName();
    if (QMessageBox::question(this, "Delete profile",
                              QString("Delete profile \"%1\"?").arg(name)) != QMessageBox::Yes)
        return;

    if (!QFile::remove(filePath)) {
        QMessageBox::warning(this, "Delete profile",
                             QString("Cannot delete profile \"%1\".").arg(name));
        return;
    }

    refreshProfilesList();
    loadProfileFromFile(ProfileManager::defaultProfilePath());
}


// Loads a profile from a file and makes it active:
// shows its settings in the window and the table, sends them
// to the main window and removes the "*" mark.
bool SettingsDialog::loadProfileFromFile(const QString &filePath) {
    if (!ProfileManager::loadProfileFromFile(filePath, m_local))
        return false;

    m_local.activeProfilePath = filePath;
    m_profileState = m_local;

    applySettingsToUi();
    populateTableFromSettings();
    emit settingsChangedLive(m_local);
    updateProfileModifiedMark();
    updateDeleteButton();
    return true;
}


// Save/Create profile button. Steps:
// 1) ask for a profile name (the current name is offered);
// 2) if a profile with this name exists, ask "Overwrite?";
// 3) save the settings to the file and make this profile active.
void SettingsDialog::onSaveProfileButtonClicked() {
    QString currentName;
    int currentIndex = ui->profilesComboBox->currentIndex();
    if (currentIndex >= 0) {
        const QString currentPath = ui->profilesComboBox->itemData(currentIndex).toString();
        if (!currentPath.isEmpty())
            currentName = QFileInfo(currentPath).baseName();
    }

    bool ok = false;
    QString profileName = QInputDialog::getText(
        this,
        "Save settings",
        "Enter profile name:",
        QLineEdit::Normal,
        currentName,
        &ok
        );

    profileName = profileName.trimmed();
    if (!ok || profileName.isEmpty()) return;

    QString fileName = profileName;
    if (!fileName.endsWith(".json", Qt::CaseInsensitive))
        fileName += ".json";

    const QString filePath = QDir(ProfileManager::profilesDirPath()).filePath(fileName);

    if (QFile::exists(filePath)) {
        const QString visibleName = QFileInfo(filePath).baseName();
        auto answer = QMessageBox::question(
            this,
            "Overwrite?",
            QString("Profile \"%1\" already exists. Overwrite?").arg(visibleName)
            );
        if (answer != QMessageBox::Yes)
            return;
    }

    if (!saveProfileToFile(filePath)) return;

    m_local.activeProfilePath = filePath;
    m_profileState = m_local;

    refreshProfilesList();
    updateProfileModifiedMark();

    const QString visibleName = QFileInfo(filePath).baseName();
    int index = ui->profilesComboBox->findText(visibleName);
    if (index >= 0)
        ui->profilesComboBox->setCurrentIndex(index);
}


// Reads the newest values from the window and saves them to a profile file.
bool SettingsDialog::saveProfileToFile(const QString &filePath) {
    syncUiToLocal();
    return ProfileManager::saveProfileToFile(filePath, m_local);
}


// Prepares the fields table: column names, column widths,
// and turns off selection and direct cell editing
// (values are changed only with the inputs inside the cells).
void SettingsDialog::setupFieldsTable() {
    QStringList headers;
    headers << "#" << "Raw Sample" << "Label" << "Rem. First" << "Rem. Last" << "Divisor" << "Preview" << "Plot" << "Delete";
    ui->fieldsTable->setColumnCount(headers.size());
    ui->fieldsTable->setHorizontalHeaderLabels(headers);

    ui->fieldsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->fieldsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->fieldsTable->horizontalHeader()->setSectionResizeMode(7, QHeaderView::ResizeToContents);
    ui->fieldsTable->horizontalHeader()->setSectionResizeMode(8, QHeaderView::ResizeToContents);
    ui->fieldsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    ui->fieldsTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Interactive);

    ui->fieldsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    ui->fieldsTable->verticalHeader()->setVisible(false);

    ui->fieldsTable->setSelectionMode(QAbstractItemView::NoSelection);
    ui->fieldsTable->setFocusPolicy(Qt::NoFocus);
}


// Creates the inputs of one table row: Label, Rem. First, Rem. Last,
// Divisor and the Plot button, and connects them so every change applies at once.
void SettingsDialog::setupRowWidgets(int row) {
    QLineEdit *nameEdit = new QLineEdit();
    nameEdit->setPlaceholderText("Field " + QString::number(row + 1));
    nameEdit->setFrame(false);
    ui->fieldsTable->setCellWidget(row, 2, nameEdit);

    QSpinBox *remFirst = new QSpinBox();
    remFirst->setRange(0, 50);
    remFirst->setAlignment(Qt::AlignCenter);
    ui->fieldsTable->setCellWidget(row, 3, remFirst);

    QSpinBox *remLast = new QSpinBox();
    remLast->setRange(0, 50);
    remLast->setAlignment(Qt::AlignCenter);
    ui->fieldsTable->setCellWidget(row, 4, remLast);

    QDoubleSpinBox *divisor = new QDoubleSpinBox();
    divisor->setRange(0.001, 1000000.0);
    divisor->setValue(1.0);
    divisor->setDecimals(3);
    divisor->setAlignment(Qt::AlignCenter);
    ui->fieldsTable->setCellWidget(row, 5, divisor);

    // The Plot button is put into a container so it stays in the middle of the cell.
    QRadioButton *plotBtn = new QRadioButton();
    m_plotGroup->addButton(plotBtn, row);
    QWidget *container = new QWidget();
    QHBoxLayout *layout = new QHBoxLayout(container);
    layout->addWidget(plotBtn);
    layout->setAlignment(Qt::AlignCenter);
    layout->setContentsMargins(0, 0, 0, 0);
    ui->fieldsTable->setCellWidget(row, 7, container);

    connect(nameEdit, &QLineEdit::textChanged, this, &SettingsDialog::notifySettingsChanged);
    connect(remFirst, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsDialog::notifySettingsChanged);
    connect(remLast, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsDialog::notifySettingsChanged);
    connect(divisor, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SettingsDialog::notifySettingsChanged);
    connect(plotBtn, &QRadioButton::toggled, this, [this](bool checked) {
        if (checked) notifySettingsChanged();
    });
    // A second click on a selected Plot button unselects it (no field on the graph).
    // When the button is pressed, we remember whether it was already selected.
    connect(plotBtn, &QRadioButton::pressed, this, [plotBtn]() {
        plotBtn->setProperty("wasChecked", plotBtn->isChecked());
    });
    // A group where only one button can be selected does not allow unselecting,
    // so this rule is turned off for a moment.
    connect(plotBtn, &QRadioButton::clicked, this, [this, plotBtn]() {
        if (!plotBtn->property("wasChecked").toBool())
            return;

        m_plotGroup->setExclusive(false);
        plotBtn->setChecked(false);
        m_plotGroup->setExclusive(true);
        notifySettingsChanged();
    });
}


// Called for every received record: shows its fields in the Raw Sample
// column and updates Preview. If the record has more fields than the
// table has rows, new rows are added.
void SettingsDialog::updateTableFromPacket(const QStringList &parts) {
    if (parts.size() > ui->fieldsTable->rowCount()) {
        int oldSize = ui->fieldsTable->rowCount();
        ui->fieldsTable->setRowCount(parts.size());
        for (int i = oldSize; i < parts.size(); ++i) {
            setupRowWidgets(i);
            ui->fieldsTable->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
            ui->fieldsTable->item(i, 0)->setTextAlignment(Qt::AlignCenter);
        }
        updateDeleteRowButton();
    }

    for (int i = 0; i < parts.size(); ++i) {
        if (!ui->fieldsTable->item(i, 1))
            ui->fieldsTable->setItem(i, 1, new QTableWidgetItem());
        ui->fieldsTable->item(i, 1)->setText(parts[i]);
        updateRowPreview(i, parts[i]);
    }
}

// Calculates the Preview column of one row: the raw field after
// Rem. First, Rem. Last and Divisor of this row.
void SettingsDialog::updateRowPreview(int row, const QString &rawText) {
    auto *remFirst  = qobject_cast<QSpinBox*>(ui->fieldsTable->cellWidget(row, 3));
    auto *remLast   = qobject_cast<QSpinBox*>(ui->fieldsTable->cellWidget(row, 4));
    auto *divisor   = qobject_cast<QDoubleSpinBox*>(ui->fieldsTable->cellWidget(row, 5));

    if (!remFirst || !remLast || !divisor)
        return;

    QString preview = FieldProcessor::previewText(rawText, remFirst->value(), remLast->value(), divisor->value());

    if (!ui->fieldsTable->item(row, 6))
        ui->fieldsTable->setItem(row, 6, new QTableWidgetItem());
    ui->fieldsTable->item(row, 6)->setText(preview);
    ui->fieldsTable->item(row, 6)->setTextAlignment(Qt::AlignCenter);
}


// Rebuilds the fields table from the settings (for example after loading a profile).
// Old rows are removed, then one row is created for every field and filled
// with its values. Signals are blocked while filling, so it is not taken as a user change.
void SettingsDialog::populateTableFromSettings() {
    int count = m_local.fieldParsers.size();
    if (count == 0) return;

    clearTableRows();

    ui->fieldsTable->setRowCount(count);

    for (int i = 0; i < count; ++i) {
        setupRowWidgets(i);

        const FieldConfig &fc = m_local.fieldParsers[i];

        ui->fieldsTable->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
        ui->fieldsTable->item(i, 0)->setTextAlignment(Qt::AlignCenter);

        auto *nameEdit = qobject_cast<QLineEdit*>(ui->fieldsTable->cellWidget(i, 2));
        if (nameEdit) {
            nameEdit->blockSignals(true);
            nameEdit->setText(fc.label);
            nameEdit->blockSignals(false);
        }

        auto *remFirst = qobject_cast<QSpinBox*>(ui->fieldsTable->cellWidget(i, 3));
        if (remFirst) {
            remFirst->blockSignals(true);
            remFirst->setValue(fc.remFirst);
            remFirst->blockSignals(false);
        }

        auto *remLast = qobject_cast<QSpinBox*>(ui->fieldsTable->cellWidget(i, 4));
        if (remLast) {
            remLast->blockSignals(true);
            remLast->setValue(fc.remLast);
            remLast->blockSignals(false);
        }

        auto *divisor = qobject_cast<QDoubleSpinBox*>(ui->fieldsTable->cellWidget(i, 5));
        if (divisor) {
            divisor->blockSignals(true);
            divisor->setValue(fc.divisor);
            divisor->blockSignals(false);
        }

        if (i == m_local.activeGraphIndex) {
            QAbstractButton *btn = m_plotGroup->button(i);
            if (btn) {
                btn->blockSignals(true);
                btn->setChecked(true);
                btn->blockSignals(false);
            }
        }
    }

    updateDeleteRowButton();
}

// Puts the delete button (✕) only into the last row of the table.
// The button is shown only when there are at least 2 rows,
// so the table can never become empty.
void SettingsDialog::updateDeleteRowButton() {
    const int rows = ui->fieldsTable->rowCount();
    for (int i = 0; i < rows; ++i) {
        if (ui->fieldsTable->cellWidget(i, 8))
            ui->fieldsTable->removeCellWidget(i, 8);
    }

    if (rows < 2)
        return;

    QToolButton *deleteBtn = new QToolButton();
    deleteBtn->setText(QStringLiteral("✕"));
    deleteBtn->setAutoRaise(true);
    deleteBtn->setFocusPolicy(Qt::NoFocus);
    deleteBtn->setToolTip("Delete this row");

    QWidget *container = new QWidget();
    QHBoxLayout *layout = new QHBoxLayout(container);
    layout->addWidget(deleteBtn);
    layout->setAlignment(Qt::AlignCenter);
    layout->setContentsMargins(0, 0, 0, 0);
    ui->fieldsTable->setCellWidget(rows - 1, 8, container);

    // The row is deleted a moment after the click, because the button
    // itself is inside the row and must finish handling the click first.
    connect(deleteBtn, &QToolButton::clicked, this, &SettingsDialog::removeLastRow, Qt::QueuedConnection);
}

// Deletes the last row of the fields table (the first row is never deleted),
// moves the delete button to the new last row and applies the change.
void SettingsDialog::removeLastRow() {
    const int row = ui->fieldsTable->rowCount() - 1;
    if (row < 1)
        return;

    if (QAbstractButton *plotBtn = m_plotGroup->button(row))
        m_plotGroup->removeButton(plotBtn);

    ui->fieldsTable->setRowCount(row);
    updateDeleteRowButton();
    notifySettingsChanged();
}

// Removes all rows of the fields table and all Plot buttons from their group.
void SettingsDialog::clearTableRows() {
    const QList<QAbstractButton*> buttons = m_plotGroup->buttons();
    for (QAbstractButton *btn : buttons) {
        m_plotGroup->removeButton(btn);
    }
    ui->fieldsTable->setRowCount(0);
}
