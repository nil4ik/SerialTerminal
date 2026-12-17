#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "appsettings.h"
#include "serialconnection.h"
#include "terminalbuffer.h"
#include "datarecorder.h"
#include "datastore.h"

#include <QMainWindow>

class QLabel;
class GraphDialog;

class SettingsDialog;


QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

// Main window of the program. Connects all parts together:
// port -> buffer (records) -> storage, terminal, record file, fields table and graph.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    SerialSessionSettings m_session;

    void logLine(const QString& text);
    void addEntry(const QString &text, bool isData, const QStringList &fields);
    void updateStats();

    DataStore m_store;
    QLabel *m_statsLabel = nullptr;

    void refreshPortsDropdown();
    int m_lastSelectedPortIndex = -1;

    QString m_selectedPortId;
    SerialConnection serial;
    TerminalBuffer m_terminalBuffer;
    DataRecorder m_recorder;

    GraphDialog *m_graphDialog = nullptr;

    SettingsDialog *m_settingsDialog = nullptr;

    void processGraphData(const QStringList &parts);
    void processFrame(const QString &frame);
    void showDelimiterNotFound(const QString &received);

    void setRecordingUi(bool recording);

    Ui::MainWindow *ui;

private slots:
    void onSendButtonClicked();

    void onSaveLogButtonClicked();

    void onSettingsButtonClicked();

    void onOpenGraphButtonClicked();

    void onExportPdfButtonClicked();

    void onExportExcelButtonClicked();

    void onStartRecordingButtonClicked();

    void onStopRecordingButtonClicked();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

};

#endif // MAINWINDOW_H
