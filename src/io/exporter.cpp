#include "exporter.h"
#include "fieldprocessor.h"

#include <QApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QMessageBox>
#include <QPushButton>
#include <QPdfWriter>
#include <QTextDocument>
#include <QBuffer>
#include <limits>

#include "xlsxdocument.h"
#include "xlsxworksheet.h"
#include "xlsxworkbook.h"
#include "xlsxformat.h"

namespace {

// Returns the folder that is offered in the save dialog:
// the last used folder for this export type, or Downloads, or the home folder.
QString defaultExportDir(const QString &key) {
    QSettings settings;
    QString dir = settings.value(key, QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
    if (dir.isEmpty() || !QDir(dir).exists())
        dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    return dir;
}

// Turns milliseconds into text "HH:MM:SS" (session duration in the PDF).
QString formatDuration(qint64 ms) {
    const qint64 totalSeconds = ms / 1000;
    return QString("%1:%2:%3")
        .arg(totalSeconds / 3600, 2, 10, QChar('0'))
        .arg((totalSeconds / 60) % 60, 2, 10, QChar('0'))
        .arg(totalSeconds % 60, 2, 10, QChar('0'));
}

// Turns a number into short text without extra zeros (PDF statistics).
QString formatNumber(double value) {
    return QString::number(value, 'g', 10);
}

}

// Returns the file name part that shows whether time is included: "_time" or "_notime".
QString Exporter::timeTag(bool withTime) {
    return withTime ? "_time" : "_notime";
}

// Returns the file name part that shows the value type: "_processed" or "_raw".
QString Exporter::valueTag(bool processed) {
    return processed ? "_processed" : "_raw";
}

// Asks the user which values to save: Processed (after the fields table settings)
// or Raw (as received). Returns false if the user pressed Cancel.
bool Exporter::askValueMode(QWidget *parent, const QString &title, bool &processed) {
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setIcon(QMessageBox::Question);
    box.setText(tr("Which field values to save?"));
    box.setInformativeText(tr("Processed: field names from Label, values after Rem. First / Rem. Last / Divisor.\n"
                              "Raw: fields exactly as received from the device."));
    QPushButton *processedButton = box.addButton(tr("Processed"), QMessageBox::AcceptRole);
    QPushButton *rawButton = box.addButton(tr("Raw"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(processedButton);
    box.exec();

    if (box.clickedButton() == processedButton) {
        processed = true;
        return true;
    }
    if (box.clickedButton() == rawButton) {
        processed = false;
        return true;
    }
    return false;
}

// Save log button. Steps:
// 1) offer a file name with date and time in the last used folder;
// 2) if the storage is empty, ask whether to save an empty file;
// 3) write the file, remember the folder and show how many lines were saved.
void Exporter::saveLog(QWidget *parent, const DataStore &store, bool withTime) {
    QSettings settings;
    QString defaultDir = settings.value(
                                     "log/lastDir",
                                     QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                     ).toString();

    QString defaultFileName = QDir(defaultDir).filePath(
        QDateTime::currentDateTime().toString("'Terminal_log_'yyyyMMdd_HHmmss") + timeTag(withTime) + ".log"
        );

    QString fileName = QFileDialog::getSaveFileName(
        parent,
        tr("Save log"),
        defaultFileName,
        tr("Log files (*.log);;Text files (*.txt);;All files (*.*)")
        );

    if (fileName.isEmpty()) return;

    if (store.entries().isEmpty()) {
        if (QMessageBox::question(
                parent,
                tr("Empty log"),
                tr("Log window is empty. Save empty file anyway?")
                ) != QMessageBox::Yes) {
            return;
        }
    }

    QString error;
    if (!writeLog(fileName, store, withTime, error)) {
        QMessageBox::warning(
            parent,
            tr("Save error"),
            tr("Cannot open file for writing:\n%1").arg(error)
            );
        return;
    }

    settings.setValue("log/lastDir", QFileInfo(fileName).absolutePath());

    QMessageBox::information(parent, tr("Log saved"),
                             tr("Log saved to:\n%1\n\n%2 lines saved.")
                                 .arg(fileName)
                                 .arg(store.entries().size()));
}

// Writes all lines of the storage to a text file (UTF-8), one line per record,
// with or without time. Returns false if the file cannot be opened.
bool Exporter::writeLog(const QString &fileName, const DataStore &store, bool withTime, QString &errorString) {
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        errorString = file.errorString();
        return false;
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    for (const LogEntry &entry : store.entries())
        out << DataStore::formatEntry(entry, withTime) << '\n';
    file.close();

    return true;
}

// Export PDF button: asks for a file name, creates the report with writePdf
// and shows a message about success or an error.
void Exporter::exportPdf(QWidget *parent, const QImage &chartImage, const DataStore &store,
                         const SerialSessionSettings &session, bool withTime) {
    QSettings settings;
    const QString defaultFileName = QDir(defaultExportDir("pdf/lastDir")).filePath(
        QDateTime::currentDateTime().toString("'Report_'yyyyMMdd_HHmmss") + timeTag(withTime) + ".pdf"
        );

    QString fileName = QFileDialog::getSaveFileName(
        parent,
        tr("Export Report to PDF"),
        defaultFileName,
        tr("PDF files (*.pdf)")
        );

    if (fileName.isEmpty())
        return;

    if (!fileName.endsWith(".pdf", Qt::CaseInsensitive))
        fileName += ".pdf";

    // While the report is being created, the mouse cursor shows waiting.
    QApplication::setOverrideCursor(Qt::WaitCursor);

    try {
        writePdf(fileName, chartImage, store, session, withTime);

        settings.setValue("pdf/lastDir", QFileInfo(fileName).absolutePath());

        QApplication::restoreOverrideCursor();
        QMessageBox::information(parent, tr("Success"),
                                 tr("PDF report saved successfully:\n%1").arg(fileName));
    }
    catch (const std::exception& e) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(parent, tr("Export Error"),
                              tr("An error occurred during PDF export:\n%1").arg(QString::fromUtf8(e.what())));
    }
    catch (...) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(parent, tr("Export Error"),
                              tr("An unknown error occurred during PDF export."));
    }
}

// Creates the PDF report. The report has four parts:
// Session (start, end, duration, number of records),
// Field statistics (count, min, max and average of every numeric field),
// the graph picture and Events (sent commands and messages).
// Steps: go through the storage and collect statistics, turn the graph
// into a PNG picture, build an HTML page and print it to an A4 PDF.
// On error an exception with the error text is thrown.
void Exporter::writePdf(const QString &fileName, const QImage &chartImage, const DataStore &store,
                        const SerialSessionSettings &session, bool withTime) {
    struct FieldStats {
        int count = 0;
        double min = std::numeric_limits<double>::max();
        double max = std::numeric_limits<double>::lowest();
        double sum = 0.0;
    };

    QList<FieldStats> stats;
    QDateTime firstData;
    QDateTime lastData;
    QStringList events;

    // Step 1: go through all lines once.
    // Records give the time range and the statistics, other lines become events.
    for (const LogEntry &entry : store.entries()) {
        if (!entry.isData) {
            events << DataStore::formatEntry(entry, withTime).toHtmlEscaped();
            continue;
        }

        if (!firstData.isValid())
            firstData = entry.time;
        lastData = entry.time;

        if (stats.size() < entry.fields.size())
            stats.resize(entry.fields.size());

        // Only fields that turned into a number are counted.
        for (int i = 0; i < entry.fields.size(); ++i) {
            const QVariant value = FieldProcessor::fieldValue(entry.fields[i], session, i, true);
            if (value.typeId() != QMetaType::Double)
                continue;
            const double v = value.toDouble();
            FieldStats &fs = stats[i];
            ++fs.count;
            fs.min = qMin(fs.min, v);
            fs.max = qMax(fs.max, v);
            fs.sum += v;
        }
    }

    // Step 2: the graph picture is saved as PNG and put into the page as text (base64).
    if (chartImage.isNull())
        throw std::runtime_error("Failed to capture chart image.");

    QByteArray chartBytes;
    QBuffer buffer(&chartBytes);
    buffer.open(QIODevice::WriteOnly);

    if (!chartImage.save(&buffer, "PNG"))
        throw std::runtime_error("Failed to save chart image to buffer.");

    const QString base64Chart = QString::fromLatin1(chartBytes.toBase64());

    const QString cellStyle = "style=\"font-size: 7pt; padding: 3px;\"";
    const QString headStyle = "style=\"font-size: 7pt; padding: 3px; background-color: #f2f2f2;\"";

    // Step 3: build the tables of the page.
    QString sessionRows;
    auto addSessionRow = [&](const QString &name, const QString &value) {
        sessionRows += "<tr><td " + headStyle + ">" + name + "</td><td " + cellStyle + ">" + value + "</td></tr>";
    };
    if (firstData.isValid()) {
        addSessionRow("Start", DataStore::fullTime(firstData));
        addSessionRow("End", DataStore::fullTime(lastData));
        addSessionRow("Duration", formatDuration(firstData.msecsTo(lastData)));
    }
    addSessionRow("Records", QString::number(store.dataCount()));

    QString statsRows;
    for (int i = 0; i < stats.size(); ++i) {
        const FieldStats &fs = stats[i];
        if (fs.count == 0)
            continue;
        statsRows += "<tr><td " + cellStyle + ">" + FieldProcessor::fieldLabel(session, i).toHtmlEscaped()
                     + "</td><td " + cellStyle + ">" + QString::number(fs.count)
                     + "</td><td " + cellStyle + ">" + formatNumber(fs.min)
                     + "</td><td " + cellStyle + ">" + formatNumber(fs.max)
                     + "</td><td " + cellStyle + ">" + formatNumber(fs.sum / fs.count) + "</td></tr>";
    }

    QString statsTable;
    if (statsRows.isEmpty()) {
        statsTable = "<p align=\"center\" style=\"font-size: 7pt;\"><i>No numeric field values.</i></p>";
    } else {
        statsTable = "<table align=\"center\" width=\"60%\" border=\"1\" cellspacing=\"0\" style=\"border-color: #cccccc;\">"
                     "<tr><td " + headStyle + ">Field</td><td " + headStyle + ">Values</td><td " + headStyle
                     + ">Min</td><td " + headStyle + ">Max</td><td " + headStyle + ">Average</td></tr>"
                     + statsRows + "</table>"
                     "<p align=\"center\" style=\"font-size: 6pt; color: gray;\">Processed values (Rem. First / Rem. Last / Divisor).</p>";
    }

    const QString eventsBlock = events.isEmpty()
        ? QStringLiteral("<i>No events.</i>")
        : events.join("<br>");

    const QString sectionStyle = "style=\"background-color: #f2f2f2; padding: 5px; font-size: 8.4pt; margin-left: 20%; margin-right: 20%;\"";

    // Step 4: join everything into one HTML page.
    QString html = R"(
        <html>
        <body style="font-family: sans-serif;">
            <div align="center">
                <div align="center"><h2 style="margin-top: 10px; margin-bottom: 5px; color: #2c3e50; font-size: 5pt;">TERMINAL REPORT</h2></div>
                <p style="font-size: 7pt; color: gray;">Generated on: )"
                   + QDateTime::currentDateTime().toString("dd.MM.yyyy HH:mm") + R"(</p>
            </div>
            <h4 )" + sectionStyle + R"(>Session</h4>
            <table align="center" width="60%" border="1" cellspacing="0" style="border-color: #cccccc;">
                )" + sessionRows + R"(
            </table>
            <h4 )" + sectionStyle + R"(>Field statistics</h4>
            )" + statsTable + R"(
            <h4 )" + sectionStyle + R"(>Graph Visualization</h4>
            <div align="center">
                <img src="data:image/png;base64,)" + base64Chart + R"(" width="600">
            </div>
            <h4 )" + sectionStyle + R"(>Events</h4>
            <div style="font-family: 'Courier New', monospace; font-size: 7pt; margin-left: 20%; margin-right: 20%;">
                )" + eventsBlock + R"(
            </div>
        </body>
        </html>
    )";

    // Step 5: print the page to an A4 PDF file and check that the file was created.
    QPdfWriter pdfWriter(fileName);
    pdfWriter.setPageSize(QPageSize(QPageSize::A4));
    pdfWriter.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
    pdfWriter.setResolution(300);

    QTextDocument doc;
    doc.setDocumentMargin(0);
    doc.setHtml(html);
    doc.print(&pdfWriter);

    QFileInfo writtenFile(fileName);
    if (!writtenFile.exists() || writtenFile.size() <= 0)
        throw std::runtime_error("PDF file was not created or is empty.");
}

// Export Excel button. Steps:
// 1) if no records were received, show a warning and stop;
// 2) ask Processed or Raw;
// 3) ask for a file name (the name contains the time and value tags);
// 4) create the file with writeExcel and show how many rows were exported.
void Exporter::exportExcel(QWidget *parent, const DataStore &store,
                           const SerialSessionSettings &session, bool withTime) {
    if (store.dataCount() == 0) {
        QMessageBox::warning(parent, tr("Export Excel"),
                             tr("No data received from the device - nothing to export."));
        return;
    }

    bool processed = true;
    if (!askValueMode(parent, tr("Export Excel"), processed))
        return;

    QSettings settings;
    const QString defaultFileName = QDir(defaultExportDir("excel/lastDir")).filePath(
        QDateTime::currentDateTime().toString("'Report_'yyyyMMdd_HHmmss")
            + timeTag(withTime) + valueTag(processed) + ".xlsx");

    QString fileName = QFileDialog::getSaveFileName(
        parent,
        tr("Export Report to Excel"),
        defaultFileName,
        tr("Excel files (*.xlsx)"));

    if (fileName.isEmpty())
        return;

    if (!fileName.endsWith(".xlsx", Qt::CaseInsensitive))
        fileName += ".xlsx";

    QApplication::setOverrideCursor(Qt::WaitCursor);

    int rowCount = 0;
    const bool saved = writeExcel(fileName, store, session, withTime, processed, rowCount);
    QApplication::restoreOverrideCursor();

    if (!saved) {
        QMessageBox::critical(parent, tr("Export Error"),
                              tr("Failed to write Excel file:\n%1").arg(fileName));
        return;
    }

    settings.setValue("excel/lastDir", QFileInfo(fileName).absolutePath());

    QMessageBox::information(
        parent, tr("Export Successful"),
        tr("Excel report saved:\n%1\n\n%2 data rows exported.")
            .arg(fileName)
            .arg(rowCount));
}

// Creates the Excel file: one row per received record, one column per field.
// The first row is a header with field names and a filter.
// If time is included, it is in the first column.
// Sent commands are not written. In rowCount the number of data rows is returned.
bool Exporter::writeExcel(const QString &fileName, const DataStore &store,
                          const SerialSessionSettings &session, bool withTime, bool processed, int &rowCount) {
    // The number of field columns is the largest number of fields in one record.
    int fieldColumns = 0;
    for (const LogEntry &entry : store.entries())
        if (entry.isData)
            fieldColumns = qMax(fieldColumns, entry.fields.size());

    const int firstFieldColumn = withTime ? 2 : 1;
    const int maxCols = fieldColumns + firstFieldColumn - 1;

    QXlsx::Document xlsx;

    QXlsx::Format headerFmt;
    headerFmt.setFontBold(true);
    headerFmt.setPatternBackgroundColor(QColor(0xD9, 0xD9, 0xD9));
    headerFmt.setBorderStyle(QXlsx::Format::BorderThin);

    QXlsx::Format timeFmt;
    timeFmt.setNumberFormat("yyyy-mm-dd hh:mm:ss.000");

    // Header row.
    if (withTime) {
        xlsx.write(1, 1, tr("Time"), headerFmt);
        xlsx.setColumnWidth(1, 24);
    }
    for (int i = 0; i < fieldColumns; ++i)
        xlsx.write(1, firstFieldColumn + i, FieldProcessor::fieldLabel(session, i), headerFmt);

    QXlsx::Worksheet *ws = static_cast<QXlsx::Worksheet*>(xlsx.workbook()->activeSheet());
    if (ws && maxCols > 0)
        ws->setAutoFilter(QXlsx::CellRange(1, 1, 1, maxCols));

    // Data rows start from row 2.
    int row = 2;
    for (const LogEntry &entry : store.entries()) {
        if (!entry.isData)
            continue;

        if (withTime)
            xlsx.write(row, 1, entry.time, timeFmt);
        for (int i = 0; i < entry.fields.size(); ++i)
            xlsx.write(row, firstFieldColumn + i,
                       FieldProcessor::fieldValue(entry.fields[i], session, i, processed));
        ++row;
    }

    rowCount = row - 2;
    return xlsx.saveAs(fileName);
}
