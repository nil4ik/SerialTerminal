#ifndef GRAPHDIALOG_H
#define GRAPHDIALOG_H

#include <QDialog>
#include <QTimer>

#include <QtCharts/QChartView>
#include <QtCharts/QChart>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>

class QCloseEvent;
class QChart;
class QChartView;
class QLineSeries;
class QDateTimeAxis;
class QValueAxis;

namespace Ui {
class GraphDialog;
}

// Graph window: shows the values of the field selected with Plot over time.
// Keeps the last MaxPoints points and redraws the line every RedrawIntervalMs.
class GraphDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GraphDialog(QWidget *parent = nullptr);
    ~GraphDialog();

    static constexpr int MaxPoints = 10000;
    static constexpr int RedrawIntervalMs = 1500;

    void appendPoint(qreal x, qreal y, const QString &label = QString());
    void clearGraph();
    QImage grabChartForExport();

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void setupChart();
    void updateAxes();
    void flushPendingPoints();
    void recalculateBounds();

    QList<QPointF> m_pendingPoints;
    QString m_pendingLabel;
    QTimer m_redrawTimer;

    qreal m_minX, m_maxX, m_minY, m_maxY;
    bool m_hasPoints = false;

    Ui::GraphDialog *ui = nullptr;

    QChart *m_chart = nullptr;
    QChartView *m_chartView = nullptr;
    QLineSeries *m_series = nullptr;
    QDateTimeAxis *m_axisX = nullptr;
    QValueAxis *m_axisY = nullptr;

private slots:
    void onClearGraphButtonClicked();
    void onSaveChartButtonClicked();
    void onSeriesHovered(const QPointF &point, bool state);

};

#endif // GRAPHDIALOG_H
