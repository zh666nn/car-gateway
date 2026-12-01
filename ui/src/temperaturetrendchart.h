#ifndef TEMPERATURETRENDCHART_H
#define TEMPERATURETRENDCHART_H

#include <QVector>
#include <QWidget>

class TemperatureTrendChart : public QWidget
{
public:
    explicit TemperatureTrendChart(QWidget *parent = 0);

    void addSample(double temperature);
    int sampleCount() const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    static const int MaxSamples = 120;

    QVector<double> m_samples;
};

#endif // TEMPERATURETRENDCHART_H

