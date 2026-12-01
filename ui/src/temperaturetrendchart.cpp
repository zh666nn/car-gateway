#include "temperaturetrendchart.h"

#include <QFont>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRectF>
#include <QSizePolicy>

#include <cmath>

namespace {

double niceStep(double rawStep)
{
    if (rawStep <= 0.0)
        return 1.0;

    const double exponent = std::floor(std::log10(rawStep));
    const double magnitude = std::pow(10.0, exponent);
    const double fraction = rawStep / magnitude;

    double niceFraction = 10.0;
    if (fraction <= 1.0)
        niceFraction = 1.0;
    else if (fraction <= 2.0)
        niceFraction = 2.0;
    else if (fraction <= 5.0)
        niceFraction = 5.0;

    return niceFraction * magnitude;
}

} // namespace

TemperatureTrendChart::TemperatureTrendChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(300);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void TemperatureTrendChart::addSample(double temperature)
{
    m_samples.append(temperature);
    while (m_samples.size() > MaxSamples)
        m_samples.removeFirst();
    update();
}

int TemperatureTrendChart::sampleCount() const
{
    return m_samples.size();
}

void TemperatureTrendChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF panel = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(QColor("#17354a"), 1.0));
    painter.setBrush(QColor("#0c1d2a"));
    painter.drawRoundedRect(panel, 8.0, 8.0);

    QFont headingFont = font();
    headingFont.setPixelSize(13);
    headingFont.setBold(true);
    painter.setFont(headingFont);
    painter.setPen(QColor("#dcebf7"));
    painter.drawText(QRectF(16, 9, 230, 24),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("温度采样曲线"));

    QFont metaFont = font();
    metaFont.setPixelSize(10);
    painter.setFont(metaFont);
    painter.setPen(QColor("#7892a6"));
    painter.drawText(QRectF(16, 31, 280, 18),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("最近 120 点 · 500 ms/点 · Y 轴自适应"));

    if (m_samples.isEmpty()) {
        QFont emptyFont = font();
        emptyFont.setPixelSize(15);
        painter.setFont(emptyFont);
        painter.setPen(QColor("#7892a6"));
        painter.drawText(panel, Qt::AlignCenter,
                         QStringLiteral("等待温度采样数据…"));
        return;
    }

    double minimum = m_samples.first();
    double maximum = m_samples.first();
    for (int i = 1; i < m_samples.size(); ++i) {
        if (m_samples.at(i) < minimum)
            minimum = m_samples.at(i);
        if (m_samples.at(i) > maximum)
            maximum = m_samples.at(i);
    }

    double range = maximum - minimum;
    if (range < 0.2) {
        const double center = (minimum + maximum) / 2.0;
        minimum = center - 0.1;
        maximum = center + 0.1;
        range = 0.2;
    }

    const double paddedMinimum = minimum - range * 0.18;
    const double paddedMaximum = maximum + range * 0.18;
    const double step = niceStep((paddedMaximum - paddedMinimum) / 4.0);
    const double axisMinimum =
        std::floor(paddedMinimum / step) * step;
    const double axisMaximum =
        std::ceil(paddedMaximum / step) * step;
    const double axisRange = axisMaximum - axisMinimum;

    const QRectF plot(64, 62, width() - 88, height() - 106);
    if (plot.width() < 50 || plot.height() < 50)
        return;

    QFont axisFont = font();
    axisFont.setPixelSize(10);
    painter.setFont(axisFont);

    painter.setClipRect(plot.adjusted(-1, -1, 1, 1));
    painter.setPen(QPen(QColor("#1b3a4f"), 1.0));
    for (double value = axisMinimum;
         value <= axisMaximum + step * 0.25;
         value += step) {
        const qreal y = plot.bottom()
            - ((value - axisMinimum) / axisRange) * plot.height();
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    for (int i = 0; i <= 6; ++i) {
        const qreal x = plot.left() + plot.width() * i / 6.0;
        painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }
    painter.setClipping(false);

    painter.setPen(QColor("#7892a6"));
    const int decimals = step < 1.0 ? 1 : 0;
    for (double value = axisMinimum;
         value <= axisMaximum + step * 0.25;
         value += step) {
        const qreal y = plot.bottom()
            - ((value - axisMinimum) / axisRange) * plot.height();
        painter.drawText(QRectF(3, y - 9, 54, 18),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(value, 'f', decimals));
    }
    painter.drawText(QRectF(6, plot.top() - 22, 52, 18),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("°C"));

    for (int i = 0; i <= 6; ++i) {
        const qreal x = plot.left() + plot.width() * i / 6.0;
        QString label;
        if (i == 6)
            label = QStringLiteral("现在");
        else
            label = QStringLiteral("-%1s").arg((6 - i) * 10);
        painter.drawText(QRectF(x - 25, plot.bottom() + 7, 50, 18),
                         Qt::AlignCenter, label);
    }

    const qreal horizontalStep =
        plot.width() / static_cast<qreal>(MaxSamples - 1);
    const int firstIndex = MaxSamples - m_samples.size();
    QPainterPath linePath;
    QVector<QPointF> points;
    points.reserve(m_samples.size());

    for (int i = 0; i < m_samples.size(); ++i) {
        const qreal x = plot.right()
            - (MaxSamples - 1 - (firstIndex + i)) * horizontalStep;
        const qreal y = plot.bottom()
            - ((m_samples.at(i) - axisMinimum) / axisRange) * plot.height();
        const QPointF point(x, y);
        if (i == 0)
            linePath.moveTo(point);
        else
            linePath.lineTo(point);
        points.append(point);
    }

    painter.save();
    painter.setClipRect(plot.adjusted(0, 0, 1, 0));

    QPainterPath fillPath = linePath;
    fillPath.lineTo(points.last().x(), plot.bottom());
    fillPath.lineTo(points.first().x(), plot.bottom());
    fillPath.closeSubpath();
    QLinearGradient fillGradient(plot.topLeft(), plot.bottomLeft());
    fillGradient.setColorAt(0.0, QColor(66, 217, 245, 80));
    fillGradient.setColorAt(1.0, QColor(66, 217, 245, 0));
    painter.fillPath(fillPath, fillGradient);

    painter.setPen(QPen(QColor("#42d9f5"), 2.5, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(linePath);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#42d9f5"));
    painter.drawEllipse(points.last(), 4.0, 4.0);
    painter.restore();

    const double current = m_samples.last();
    const QString currentLabel =
        QStringLiteral("当前 %1 °C").arg(current, 0, 'f', 2);
    QFont currentFont = font();
    currentFont.setPixelSize(12);
    currentFont.setBold(true);
    painter.setFont(currentFont);
    const QFontMetrics metrics(currentFont);
    const qreal bubbleWidth = metrics.horizontalAdvance(currentLabel) + 20.0;
    const qreal bubbleHeight = 27.0;
    QRectF bubble(points.last().x() - bubbleWidth - 8.0,
                  points.last().y() - bubbleHeight - 10.0,
                  bubbleWidth, bubbleHeight);
    if (bubble.left() < plot.left())
        bubble.moveLeft(plot.left());
    if (bubble.top() < plot.top())
        bubble.moveTop(points.last().y() + 12.0);

    painter.setPen(QPen(QColor("#42d9f5"), 1.0));
    painter.setBrush(QColor(8, 25, 36, 235));
    painter.drawRoundedRect(bubble, 6.0, 6.0);
    painter.setPen(QColor("#eaf8fc"));
    painter.drawText(bubble, Qt::AlignCenter, currentLabel);
}

