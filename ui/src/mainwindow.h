#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "modbusclient.h"

#include <QMainWindow>

class QLabel;
class QPushButton;
class QDoubleSpinBox;
class QTimer;
class HistoryChart;
class QStackedWidget;
class TemperatureTrendChart;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const QString &host, quint16 port,
                        QWidget *parent = 0);
    void start();

private slots:
    void updateClock();
    void onConnectionChanged(bool connected, const QString &message);
    void onRegistersUpdated(const ModbusRegisters &registers);
    void onWriteConfirmed(quint16 address, quint16 value);
    void onNetworkError(const QString &message);
    void applyThresholds();

private:
    QWidget *createMetricCard(const QString &title, const QString &unit,
                              QLabel **valueLabel, QLabel **hintLabel,
                              const QString &objectName);
    QPushButton *createControlButton(const QString &text);
    QWidget *createThresholdRow(const QString &label,
                                QPushButton **minusButton,
                                QPushButton **plusButton,
                                QDoubleSpinBox **spinBox);
    QWidget *createTrendPage();
    void buildUi();
    void applyStyle();
    void setControlsEnabled(bool enabled);
    void setAlarmDisplay(quint16 alarm);
    void setThresholdControlsEnabled(bool enabled);
    static QString formatUptime(quint16 seconds);

    ModbusClient *m_modbus;
    QStackedWidget *m_pages;
    QWidget *m_mainPage;
    QWidget *m_trendPage;
    HistoryChart *m_chart;
    TemperatureTrendChart *m_trendChart;
    QLabel *m_clockLabel;
    QLabel *m_connectionLabel;
    QLabel *m_temperatureValue;
    QLabel *m_temperatureHint;
    QLabel *m_humidityValue;
    QLabel *m_humidityHint;
    QLabel *m_alarmValue;
    QLabel *m_alarmHint;
    QLabel *m_uptimeValue;
    QLabel *m_uptimeHint;
    QLabel *m_thresholdHint;
    QPushButton *m_trendButton;
    QPushButton *m_backButton;
    QPushButton *m_ledOffButton;
    QPushButton *m_ledOnButton;
    QPushButton *m_ledBlinkButton;
    QPushButton *m_buzzerOffButton;
    QPushButton *m_buzzerOnButton;
    QPushButton *m_temperatureMinusButton;
    QPushButton *m_temperaturePlusButton;
    QPushButton *m_humidityMinusButton;
    QPushButton *m_humidityPlusButton;
    QPushButton *m_applyThresholdButton;
    QDoubleSpinBox *m_temperatureThreshold;
    QDoubleSpinBox *m_humidityThreshold;
    QTimer *m_clockTimer;
    bool m_connected;
    bool m_thresholdsDirty;
};

#endif // MAINWINDOW_H
