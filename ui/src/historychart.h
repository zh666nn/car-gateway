#ifndef HISTORYCHART_H
#define HISTORYCHART_H

#include <QVector>
#include <QWidget>

class HistoryChart : public QWidget
{
public:
    explicit HistoryChart(QWidget *parent = 0);

    void addSample(double temperature, double humidity, qint64 timestampMs);
    void setThresholds(double temperature, double humidity);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Sample {
        double temperature;
        double humidity;
        qint64 timestampMs;
    };

    static const int MaxSamples = 120;

    QVector<Sample> m_samples;
    double m_temperatureThreshold;
    double m_humidityThreshold;
};

#endif // HISTORYCHART_H

