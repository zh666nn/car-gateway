#include "historychart.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRectF>

#include <algorithm>

HistoryChart::HistoryChart(QWidget *parent)
    : QWidget(parent),
      m_temperatureThreshold(30.0),
      m_humidityThreshold(65.0)
{
    setMinimumHeight(150);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void HistoryChart::addSample(double temperature, double humidity,
                             qint64 timestampMs)
{
    Sample sample;
    sample.temperature = temperature;
    sample.humidity = humidity;
    sample.timestampMs = timestampMs;
    m_samples.append(sample);

    while (m_samples.size() > MaxSamples)
        m_samples.removeFirst();

    update();
}

void HistoryChart::setThresholds(double temperature, double humidity)
{
    m_temperatureThreshold = temperature;
    m_humidityThreshold = humidity;
    update();
}

void HistoryChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF panel = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(QColor("#17354a"), 1.0));
    painter.setBrush(QColor("#0c1d2a"));
    painter.drawRoundedRect(panel, 8.0, 8.0);

    QFont titleFont = font();
    titleFont.setPixelSize(13);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor("#dcebf7"));
    painter.drawText(QRectF(12, 6, 220, 22),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("最近 60 秒环境曲线"));

    QFont legendFont = font();
    legendFont.setPixelSize(11);
    painter.setFont(legendFont);
    painter.setPen(QColor("#42d9f5"));
    painter.drawText(QRectF(width() - 232, 6, 92, 22),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("━ 温度"));
    painter.setPen(QColor("#55dc92"));
    painter.drawText(QRectF(width() - 136, 6, 124, 22),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("━ 湿度"));

    const QRectF plot(40, 31, width() - 80, height() - 57);
    if (plot.width() < 20 || plot.height() < 20)
        return;

    QFont axisFont = font();
    axisFont.setPixelSize(9);
    painter.setFont(axisFont);

    painter.setPen(QPen(QColor("#173447"), 1.0));
    for (int i = 0; i <= 4; ++i) {
        const qreal y = plot.top() + plot.height() * i / 4.0;
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));

        const double tempValue = 60.0 - i * 20.0;
        const double humiValue = 100.0 - i * 25.0;
        painter.setPen(QColor("#7892a6"));
        painter.drawText(QRectF(0, y - 8, 35, 16),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(tempValue, 'f', 0));
        painter.drawText(QRectF(plot.right() + 5, y - 8, 34, 16),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QString::number(humiValue, 'f', 0));
        painter.setPen(QPen(QColor("#173447"), 1.0));
    }

    for (int i = 0; i <= 6; ++i) {
        const qreal x = plot.left() + plot.width() * i / 6.0;
        painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    const qreal tempThresholdY =
        plot.bottom() - ((m_temperatureThreshold + 20.0) / 80.0) * plot.height();
    if (tempThresholdY >= plot.top() && tempThresholdY <= plot.bottom()) {
        QPen thresholdPen(QColor(66, 217, 245, 100), 1.0, Qt::DashLine);
        painter.setPen(thresholdPen);
        painter.drawLine(QPointF(plot.left(), tempThresholdY),
                         QPointF(plot.right(), tempThresholdY));
    }

    const qreal humiThresholdY =
        plot.bottom() - (m_humidityThreshold / 100.0) * plot.height();
    if (humiThresholdY >= plot.top() && humiThresholdY <= plot.bottom()) {
        QPen thresholdPen(QColor(85, 220, 146, 100), 1.0, Qt::DashLine);
        painter.setPen(thresholdPen);
        painter.drawLine(QPointF(plot.left(), humiThresholdY),
                         QPointF(plot.right(), humiThresholdY));
    }

    if (m_samples.isEmpty()) {
        QFont emptyFont = font();
        emptyFont.setPixelSize(13);
        painter.setFont(emptyFont);
        painter.setPen(QColor("#7892a6"));
        painter.drawText(plot, Qt::AlignCenter,
                         QStringLiteral("等待环境数据…"));
        return;
    }

    const qreal horizontalStep =
        plot.width() / static_cast<qreal>(MaxSamples - 1);
    const int firstIndex = MaxSamples - m_samples.size();

    QPainterPath tempPath;
    QPainterPath humiPath;
    QPolygonF tempPoints;
    QPolygonF humiPoints;

    for (int i = 0; i < m_samples.size(); ++i) {
        const qreal x = plot.right()
            - (MaxSamples - 1 - (firstIndex + i)) * horizontalStep;
        const qreal tempY = plot.bottom()
            - ((m_samples.at(i).temperature + 20.0) / 80.0) * plot.height();
        const qreal humiY = plot.bottom()
            - (m_samples.at(i).humidity / 100.0) * plot.height();
        const QPointF tempPoint(x, std::max(plot.top(),
                                            std::min(plot.bottom(), tempY)));
        const QPointF humiPoint(x, std::max(plot.top(),
                                            std::min(plot.bottom(), humiY)));

        if (i == 0) {
            tempPath.moveTo(tempPoint);
            humiPath.moveTo(humiPoint);
        } else {
            tempPath.lineTo(tempPoint);
            humiPath.lineTo(humiPoint);
        }
        tempPoints.append(tempPoint);
        humiPoints.append(humiPoint);
    }

    painter.save();
    painter.setClipRect(plot.adjusted(0, 0, 1, 0));

    QPainterPath humiFill = humiPath;
    humiFill.lineTo(humiPoints.last().x(), plot.bottom());
    humiFill.lineTo(humiPoints.first().x(), plot.bottom());
    humiFill.closeSubpath();
    QLinearGradient humiGradient(plot.topLeft(), plot.bottomLeft());
    humiGradient.setColorAt(0.0, QColor(85, 220, 146, 72));
    humiGradient.setColorAt(1.0, QColor(85, 220, 146, 0));
    painter.fillPath(humiFill, humiGradient);

    QPainterPath tempFill = tempPath;
    tempFill.lineTo(tempPoints.last().x(), plot.bottom());
    tempFill.lineTo(tempPoints.first().x(), plot.bottom());
    tempFill.closeSubpath();
    QLinearGradient tempGradient(plot.topLeft(), plot.bottomLeft());
    tempGradient.setColorAt(0.0, QColor(66, 217, 245, 55));
    tempGradient.setColorAt(1.0, QColor(66, 217, 245, 0));
    painter.fillPath(tempFill, tempGradient);

    painter.setPen(QPen(QColor("#55dc92"), 2.0, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(humiPath);
    painter.setPen(QPen(QColor("#42d9f5"), 2.2, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(tempPath);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#42d9f5"));
    painter.drawEllipse(tempPoints.last(), 3.0, 3.0);
    painter.setBrush(QColor("#55dc92"));
    painter.drawEllipse(humiPoints.last(), 3.0, 3.0);
    painter.restore();

    painter.setPen(QColor("#7892a6"));
    painter.drawText(QRectF(plot.left(), plot.bottom() + 4,
                            plot.width(), 16),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("−60 s"));
    painter.drawText(QRectF(plot.left(), plot.bottom() + 4,
                            plot.width(), 16),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("现在"));
}

