#ifndef EXPORTER_H
#define EXPORTER_H

#include "appsettings.h"
#include "datastore.h"

#include <QCoreApplication>
#include <QImage>

class QWidget;

// Saves the session data to files: Save log (.log), Export PDF and Export Excel.
// Functions without "write" in the name show dialogs to the user;
// write... functions only create the file and can be used without windows (tests).
class Exporter
{
    Q_DECLARE_TR_FUNCTIONS(Exporter)

public:
    static void saveLog(QWidget *parent, const DataStore &store, bool withTime);
    static void exportPdf(QWidget *parent, const QImage &chartImage, const DataStore &store,
                          const SerialSessionSettings &session, bool withTime);
    static void exportExcel(QWidget *parent, const DataStore &store,
                            const SerialSessionSettings &session, bool withTime);
    static bool askValueMode(QWidget *parent, const QString &title, bool &processed);
    static QString timeTag(bool withTime);
    static QString valueTag(bool processed);

    static bool writeLog(const QString &fileName, const DataStore &store, bool withTime, QString &errorString);
    static void writePdf(const QString &fileName, const QImage &chartImage, const DataStore &store,
                         const SerialSessionSettings &session, bool withTime);
    static bool writeExcel(const QString &fileName, const DataStore &store,
                           const SerialSessionSettings &session, bool withTime, bool processed, int &rowCount);
};

#endif // EXPORTER_H
