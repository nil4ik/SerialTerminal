#include "graphdialog.h"
#include "ui_graphdialog.h"

#include <QVBoxLayout>
#include <cmath>
#include <QCloseEvent>
#include <QShowEvent>

#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QLegend>
#include <QtCharts/QDateTimeAxis>
#include <QDateTime>

#include <QFileDialog>
#include <QDir>
#include <QStandardPaths>
#include <QFileInfo>
#include <QPixmap>
#include <QMessageBox>
#include <QSettings>
#include <QToolTip>
#include <QCursor>
#include <algorithm>

// Creates the graph window: builds the chart, connects the buttons
// and the mouse hover, and starts the redraw timer (every 1.5 s).
GraphDialog::GraphDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::GraphDialog)
{
    ui->setupUi(this);

    setupChart();

    connect(ui->clearGraphButton, &QPushButton::clicked, this, &GraphDialog::onClearGraphButtonClicked);
    connect(ui->saveChartButton, &QPushButton::clicked, this, &GraphDialog::onSaveChartButtonClicked);
    connect(m_series, &QLineSeries::hovered, this, &GraphDialog::onSeriesHovered);

    m_redrawTimer.setInterval(RedrawIntervalMs);
    connect(&m_redrawTimer, &QTimer::timeout, this, &GraphDialog::flushPendingPoints);
    m_redrawTimer.start();
}

// Deletes the window form.
GraphDialog::~GraphDialog()
{
    delete ui;
}

// Builds the empty chart: one line without point markers,
// X axis = time (HH:mm:ss), Y axis = value (0..10 at the start).
// The chart is placed inside the chartHost area of the window.
void GraphDialog::setupChart() {
    m_series = new QLineSeries(this);
    m_chart = new QChart();
    m_chart->addSeries(m_series);
    m_chart->legend()->hide();
    m_chart->setTitle("Graph");
    m_series->setPointsVisible(false);

    m_axisX = new QDateTimeAxis(this);
    m_axisY = new QValueAxis(this);

    m_axisX->setTitleText("Time");
    m_axisX->setFormat("HH:mm:ss");
    m_axisX->setTickCount(12);

    m_axisY->setTitleText("Y");
    m_axisY->setTickCount(10);
    m_axisY->setRange(0, 10);

    // At the start the X axis shows the last 5 seconds.
    const QDateTime now = QDateTime::currentDateTime();
    m_axisX->setRange(now.addSecs(-5), now);

    m_chart->addAxis(m_axisX, Qt::AlignBottom);
    m_chart->addAxis(m_axisY, Qt::AlignLeft);

    m_series->attachAxis(m_axisX);
    m_series->attachAxis(m_axisY);

    m_chartView = new QChartView(m_chart, ui->chartHost);
    m_chartView->setRenderHint(QPainter::Antialiasing);
    m_chartView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QVBoxLayout *hostLayout = qobject_cast<QVBoxLayout*>(ui->chartHost->layout());
    if (!hostLayout)
    {
        hostLayout = new QVBoxLayout(ui->chartHost);
        hostLayout->setContentsMargins(0, 0, 0, 0);
        hostLayout->setSpacing(0);
    }

    hostLayout->addWidget(m_chartView);
}

// Adds a new point (X = time in ms, Y = value). The point is not drawn at once:
// it waits in a queue until the next redraw. The queue also keeps
// at most MaxPoints points. The field name is remembered for the titles.
void GraphDialog::appendPoint(qreal x, qreal y, const QString &label) {
    m_pendingPoints.append(QPointF(x, y));
    if (m_pendingPoints.size() > MaxPoints)
        m_pendingPoints.remove(0, m_pendingPoints.size() - MaxPoints);

    if (!label.isEmpty())
        m_pendingLabel = label;
}

// Redraws the graph with the waiting points. Called by the timer every 1.5 s,
// when the window is shown, and before Save Chart and Export PDF.
// Steps:
// 1) update the titles if the field name changed;
// 2) add the waiting points to the line and keep only the last MaxPoints;
// 3) give the whole line to the chart at once (much faster than one point at a time);
// 4) fit the axes to the new points.
void GraphDialog::flushPendingPoints() {
    if (!m_series || m_pendingPoints.isEmpty())
        return;

    if (!m_pendingLabel.isEmpty() && m_axisY->titleText() != m_pendingLabel) {
        m_chart->setTitle(m_pendingLabel + " graph");
        m_axisY->setTitleText(m_pendingLabel);
    }

    QList<QPointF> points = m_series->points();
    points.append(m_pendingPoints);
    m_pendingPoints.clear();

    if (points.size() > MaxPoints)
        points.remove(0, points.size() - MaxPoints);

    m_series->replace(points);

    recalculateBounds();
    updateAxes();
}

// Clears the graph: removes all points (drawn and waiting)
// and returns the axes and titles to the start state.
void GraphDialog::clearGraph() {
    if (!m_series)
        return;

    m_pendingPoints.clear();
    m_pendingLabel.clear();
    m_series->clear();

    m_hasPoints = false;
    m_minX = m_maxX = m_minY = m_maxY = 0.0;

    const QDateTime now = QDateTime::currentDateTime();
    m_axisX->setRange(now.addSecs(-5), now);

    m_axisY->setRange(0, 10);

    m_chart->setTitle("Graph");
    m_axisY->setTitleText("Y");
}

// Finds the smallest and largest X and Y of all points on the line.
// These limits are used to fit the axes.
void GraphDialog::recalculateBounds() {
    const QList<QPointF> points = m_series->points();
    m_hasPoints = !points.isEmpty();
    if (!m_hasPoints)
        return;

    m_minX = m_maxX = points.first().x();
    m_minY = m_maxY = points.first().y();
    for (const QPointF &p : points) {
        m_minX = qMin(m_minX, p.x());
        m_maxX = qMax(m_maxX, p.x());
        m_minY = qMin(m_minY, p.y());
        m_maxY = qMax(m_maxY, p.y());
    }
}

// Shows a tooltip when the mouse is over the line: the time and value
// of the nearest record. When the mouse leaves the line, the tooltip is hidden.
// How the nearest record is found: points are sorted by time, so a fast
// binary search finds the first point to the right of the mouse;
// then it is compared with the point to the left, and the closer one is taken.
void GraphDialog::onSeriesHovered(const QPointF &point, bool state) {
    const QList<QPointF> points = m_series->points();
    if (!state || points.isEmpty()) {
        QToolTip::hideText();
        return;
    }

    auto after = std::lower_bound(points.cbegin(), points.cend(), point.x(),
                                  [](const QPointF &p, qreal x) { return p.x() < x; });
    if (after == points.cend())
        after = std::prev(after);
    else if (after != points.cbegin() && point.x() - std::prev(after)->x() < after->x() - point.x())
        after = std::prev(after);
    const QPointF nearest = *after;

    const QString time = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(nearest.x())).toString("HH:mm:ss.zzz");
    QToolTip::showText(QCursor::pos(),
                       tr("Time: %1\n%2: %3").arg(time, m_axisY->titleText(), QString::number(nearest.y(), 'g', 10)),
                       m_chartView);
}

// Fits the axes so that all points are visible.
// X axis: from the first to the last point (if there is only one moment, +-1 second).
// Y axis: from min to max with a 10% margin above and below (at least 0.2).
void GraphDialog::updateAxes() {
    if (!m_series || !m_axisX || !m_axisY || !m_hasPoints)
        return;

    qreal minX = m_minX;
    qreal maxX = m_maxX;
    if (minX == maxX) {
        minX -= 1000.0;
        maxX += 1000.0;
    }
    qreal yRange = m_maxY - m_minY;
    if (yRange == 0.0)
        yRange = 1.0;
    const qreal yPadding = qMax<qreal>(yRange * 0.1, 0.2);

    m_axisX->setRange(
        QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(minX)),
        QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(maxX))
        );
    m_axisY->setRange(m_minY - yPadding, m_maxY + yPadding);
}

// The X button only hides the window. The graph keeps collecting points.
void GraphDialog::closeEvent(QCloseEvent *event) {
    hide();
    event->ignore();
}

// When the window is opened, the waiting points are drawn at once,
// so the user does not wait for the next timer tick.
void GraphDialog::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    flushPendingPoints();
}

// Clear graph button.
void GraphDialog::onClearGraphButtonClicked() {
    clearGraph();
}

// Save Chart button: saves a picture of the graph (PNG or JPEG).
// The file name contains the date and time; the folder is remembered.
void GraphDialog::onSaveChartButtonClicked() {
    QSettings settings;

    QString defaultDir = settings.value(
                                     "chart/lastDir",
                                     QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
                                     ).toString();

    QString defaultFileName = QDir(defaultDir).filePath(
        QDateTime::currentDateTime().toString("'Chart_'yyyyMMdd_HHmmss'.png'")
        );

    QString fileName = QFileDialog::getSaveFileName(
        this,
        tr("Save chart screenshot"),
        defaultFileName,
        tr("PNG image (*.png);;JPEG image (*.jpg *.jpeg);;All files (*.*)")
        );

    if (fileName.isEmpty())
        return;

    if (!m_chartView) {
        QMessageBox::warning(this, tr("Save chart"), tr("Chart is not available."));
        return;
    }

    // Draw the waiting points first, so the picture has the newest data.
    flushPendingPoints();
    QPixmap pixmap = m_chartView->grab();

    if (!pixmap.save(fileName)) {
        QMessageBox::warning(
            this,
            tr("Save chart"),
            tr("Failed to save chart image.")
            );
        return;
    }

    settings.setValue(
        "chart/lastDir",
        QFileInfo(fileName).absolutePath()
        );
}

// Makes a picture of the graph for the PDF report (1200 x 800, white background).
// It works even if the graph window is hidden.
// Steps: draw the waiting points, temporarily resize the chart to the picture size,
// draw it into the picture, then return the chart to its old size.
QImage GraphDialog::grabChartForExport() {
    if (!m_chartView || !m_chartView->chart())
        return {};

    flushPendingPoints();

    constexpr QSize exportSize(1200, 800);
    QImage chartImage(exportSize, QImage::Format_ARGB32);
    chartImage.fill(Qt::white);

    QPainter painter(&chartImage);
    if (!painter.isActive())
        return {};

    painter.setRenderHints(
        QPainter::Antialiasing |
        QPainter::TextAntialiasing |
        QPainter::SmoothPixmapTransform
        );

    QChart* chart = m_chartView->chart();
    const QSizeF oldSize = chart->size();

    // The old chart size is returned automatically when the function ends.
    auto guard = qScopeGuard([&]{ chart->resize(oldSize); });

    chart->resize(exportSize);
    m_chartView->scene()->render(
        &painter,
        QRectF(QPointF(0,0), QSizeF(exportSize)),
        chart->boundingRect()
        );

    return chartImage;
}
