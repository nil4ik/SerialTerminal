#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include "appsettings.h"
#include <QButtonGroup>
#include <QDialog>

namespace Ui {
class SettingsDialog;
}


// Settings window: port parameters, record mode, fields table and profiles.
// Every change is sent to the main window at once (settingsChangedLive).
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(const SerialSessionSettings &initial,
                            QWidget *parent = nullptr);
    ~SettingsDialog();

    SerialSessionSettings session() const;

    static QString delimiterToText(const QString &delimiter);

public slots:
    void updateTableFromPacket(const QStringList &parts);

signals:
    // Sent after every change in the window, with the full new settings.
    void settingsChangedLive(const SerialSessionSettings &newSettings);

private:
    Ui::SettingsDialog *ui;

    void refreshProfilesList();

    bool loadProfileFromFile(const QString &filePath);
    void applySettingsToUi();
    bool saveProfileToFile(const QString &filePath);
    void syncUiToLocal();

    SerialSessionSettings m_local;

    SerialSessionSettings m_profileState;
    void updateProfileModifiedMark();
    void updateDeleteButton();

    void setupFieldsTable();
    void setupRowWidgets(int row);
    QButtonGroup *m_plotGroup = nullptr;
    void populateTableFromSettings();
    void updateRowPreview(int row, const QString &rawText);
    void clearTableRows();
    void updateDeleteRowButton();
    void updateLogModeInputs();
    void removeLastRow();

private slots:
    void onSaveProfileButtonClicked();
    void onDeleteProfileButtonClicked();
    void notifySettingsChanged();
};

#endif // SETTINGSDIALOG_H
