#include "mainwindow.h"

#include "historychart.h"
#include "temperaturetrendchart.h"

#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>

namespace {

const char *const CardStyle =
    "QFrame[card=\"true\"], QFrame#controlCard {"
    "  background: #0c1d2a;"
    "  border: 1px solid #17354a;"
    "  border-radius: 8px;"
    "}";

void requiteStyle(QWidget *widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

MainWindow::MainWindow(const QString &host, quint16 port, QWidget *parent)
    : QMainWindow(parent),
      m_modbus(new ModbusClient(host, port, this)),
      m_pages(0),
      m_mainPage(0),
      m_trendPage(0),
      m_chart(0),
      m_trendChart(0),
      m_clockLabel(0),
      m_connectionLabel(0),
      m_temperatureValue(0),
      m_temperatureHint(0),
      m_humidityValue(0),
      m_humidityHint(0),
      m_alarmValue(0),
      m_alarmHint(0),
      m_uptimeValue(0),
      m_uptimeHint(0),
      m_thresholdHint(0),
      m_trendButton(0),
      m_backButton(0),
      m_ledOffButton(0),
      m_ledOnButton(0),
      m_ledBlinkButton(0),
      m_buzzerOffButton(0),
      m_buzzerOnButton(0),
      m_temperatureMinusButton(0),
      m_temperaturePlusButton(0),
      m_humidityMinusButton(0),
      m_humidityPlusButton(0),
      m_applyThresholdButton(0),
      m_temperatureThreshold(0),
      m_humidityThreshold(0),
      m_clockTimer(new QTimer(this)),
      m_connected(false),
      m_thresholdsDirty(false)
{
    setWindowTitle(QStringLiteral("车载环境终端"));
    setObjectName("mainWindow");
    resize(800, 480);
    setMinimumSize(800, 480);

    buildUi();
    applyStyle();

    connect(m_modbus, &ModbusClient::connectionChanged,
            this, &MainWindow::onConnectionChanged);
    connect(m_modbus, &ModbusClient::registersUpdated,
            this, &MainWindow::onRegistersUpdated);
    connect(m_modbus, &ModbusClient::registerWriteConfirmed,
            this, &MainWindow::onWriteConfirmed);
    connect(m_modbus, &ModbusClient::errorOccurred,
            this, &MainWindow::onNetworkError);
    connect(m_clockTimer, &QTimer::timeout,
            this, &MainWindow::updateClock);

    updateClock();
    m_clockTimer->start(1000);
    onConnectionChanged(false, QStringLiteral("正在连接 %1")
                        .arg(m_modbus->endpoint()));
}

void MainWindow::start()
{
    m_modbus->start();
}

void MainWindow::buildUi()
{
    m_pages = new QStackedWidget(this);
    m_pages->setObjectName("pageStack");
    setCentralWidget(m_pages);

    QWidget *root = new QWidget(m_pages);
    root->setObjectName("root");
    m_mainPage = root;
    m_pages->addWidget(root);

    QVBoxLayout *outer = new QVBoxLayout(root);
    outer->setContentsMargins(8, 8, 8, 8);
    outer->setSpacing(6);

    QWidget *header = new QWidget(root);
    header->setObjectName("header");
    header->setFixedHeight(48);
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(4, 0, 4, 0);
    headerLayout->setSpacing(10);

    QWidget *titleBlock = new QWidget(header);
    QVBoxLayout *titleLayout = new QVBoxLayout(titleBlock);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(0);
    QLabel *eyebrow = new QLabel(QStringLiteral("CAR GATEWAY  /  W4"), titleBlock);
    eyebrow->setObjectName("eyebrow");
    QLabel *title = new QLabel(QStringLiteral("车载环境终端"), titleBlock);
    title->setObjectName("title");
    titleLayout->addWidget(eyebrow);
    titleLayout->addWidget(title);
    headerLayout->addWidget(titleBlock);

    headerLayout->addStretch(1);

    m_connectionLabel = new QLabel(header);
    m_connectionLabel->setObjectName("connection");
    m_connectionLabel->setAlignment(Qt::AlignCenter);
    m_connectionLabel->setMinimumWidth(190);
    m_connectionLabel->setFixedHeight(30);
    headerLayout->addWidget(m_connectionLabel);

    m_clockLabel = new QLabel(header);
    m_clockLabel->setObjectName("clock");
    m_clockLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_clockLabel->setMinimumWidth(128);
    headerLayout->addWidget(m_clockLabel);

    m_trendButton = createControlButton(QStringLiteral("趋势"));
    m_trendButton->setObjectName("navButton");
    m_trendButton->setFixedSize(58, 30);
    headerLayout->addWidget(m_trendButton);
    outer->addWidget(header);

    QHBoxLayout *metrics = new QHBoxLayout;
    metrics->setSpacing(6);
    metrics->addWidget(createMetricCard(
        QStringLiteral("温度"), QStringLiteral("°C"),
        &m_temperatureValue, &m_temperatureHint,
        QStringLiteral("temperatureCard")), 1);
    metrics->addWidget(createMetricCard(
        QStringLiteral("湿度"), QStringLiteral("%RH"),
        &m_humidityValue, &m_humidityHint,
        QStringLiteral("humidityCard")), 1);
    metrics->addWidget(createMetricCard(
        QStringLiteral("报警状态"), QString(),
        &m_alarmValue, &m_alarmHint,
        QStringLiteral("alarmCard")), 1);
    metrics->addWidget(createMetricCard(
        QStringLiteral("运行时间"), QString(),
        &m_uptimeValue, &m_uptimeHint,
        QStringLiteral("uptimeCard")), 1);
    metrics->setContentsMargins(0, 0, 0, 0);
    outer->addLayout(metrics, 0);

    m_chart = new HistoryChart(root);
    outer->addWidget(m_chart, 1);

    QHBoxLayout *bottom = new QHBoxLayout;
    bottom->setSpacing(6);

    QFrame *controlCard = new QFrame(root);
    controlCard->setObjectName("controlCard");
    controlCard->setMinimumHeight(122);
    QVBoxLayout *controlLayout = new QVBoxLayout(controlCard);
    controlLayout->setContentsMargins(10, 8, 10, 9);
    controlLayout->setSpacing(6);

    QLabel *controlTitle = new QLabel(QStringLiteral("执行器控制"), controlCard);
    controlTitle->setObjectName("sectionTitle");
    controlLayout->addWidget(controlTitle);

    QHBoxLayout *buttonLayout = new QHBoxLayout;
    buttonLayout->setSpacing(5);
    m_ledOffButton = createControlButton(QStringLiteral("LED 灭"));
    m_ledOnButton = createControlButton(QStringLiteral("LED 亮"));
    m_ledBlinkButton = createControlButton(QStringLiteral("LED 闪"));
    m_buzzerOffButton = createControlButton(QStringLiteral("蜂鸣器 停"));
    m_buzzerOnButton = createControlButton(QStringLiteral("蜂鸣器 响"));
    buttonLayout->addWidget(m_ledOffButton);
    buttonLayout->addWidget(m_ledOnButton);
    buttonLayout->addWidget(m_ledBlinkButton);
    buttonLayout->addWidget(m_buzzerOffButton);
    buttonLayout->addWidget(m_buzzerOnButton);
    controlLayout->addLayout(buttonLayout, 1);

    connect(m_ledOffButton, &QPushButton::clicked, this, [this]() {
        m_modbus->writeRegister(ModbusClient::RegLed, 0);
    });
    connect(m_ledOnButton, &QPushButton::clicked, this, [this]() {
        m_modbus->writeRegister(ModbusClient::RegLed, 1);
    });
    connect(m_ledBlinkButton, &QPushButton::clicked, this, [this]() {
        m_modbus->writeRegister(ModbusClient::RegLed, 2);
    });
    connect(m_buzzerOffButton, &QPushButton::clicked, this, [this]() {
        m_modbus->writeRegister(ModbusClient::RegBuzzer, 0);
    });
    connect(m_buzzerOnButton, &QPushButton::clicked, this, [this]() {
        m_modbus->writeRegister(ModbusClient::RegBuzzer, 1);
    });
    bottom->addWidget(controlCard, 3);

    QFrame *thresholdCard = new QFrame(root);
    thresholdCard->setObjectName("controlCard");
    thresholdCard->setMinimumHeight(122);
    QVBoxLayout *thresholdLayout = new QVBoxLayout(thresholdCard);
    thresholdLayout->setContentsMargins(10, 8, 10, 9);
    thresholdLayout->setSpacing(5);

    QHBoxLayout *thresholdTitleLayout = new QHBoxLayout;
    QLabel *thresholdTitle = new QLabel(QStringLiteral("报警阈值"), thresholdCard);
    thresholdTitle->setObjectName("sectionTitle");
    thresholdTitleLayout->addWidget(thresholdTitle);
    thresholdTitleLayout->addStretch(1);
    m_thresholdHint = new QLabel(QStringLiteral("修改后需应用"), thresholdCard);
    m_thresholdHint->setObjectName("smallHint");
    thresholdTitleLayout->addWidget(m_thresholdHint);
    thresholdLayout->addLayout(thresholdTitleLayout);

    QHBoxLayout *thresholdBody = new QHBoxLayout;
    thresholdBody->setSpacing(7);
    QVBoxLayout *thresholdRows = new QVBoxLayout;
    thresholdRows->setSpacing(5);
    thresholdRows->addWidget(createThresholdRow(
        QStringLiteral("温度"), &m_temperatureMinusButton,
        &m_temperaturePlusButton, &m_temperatureThreshold));
    thresholdRows->addWidget(createThresholdRow(
        QStringLiteral("湿度"), &m_humidityMinusButton,
        &m_humidityPlusButton, &m_humidityThreshold));
    thresholdBody->addLayout(thresholdRows, 1);

    m_applyThresholdButton = createControlButton(QStringLiteral("应用"));
    m_applyThresholdButton->setObjectName("applyButton");
    m_applyThresholdButton->setMinimumWidth(56);
    thresholdBody->addWidget(m_applyThresholdButton);
    thresholdLayout->addLayout(thresholdBody, 1);
    bottom->addWidget(thresholdCard, 2);

    outer->addLayout(bottom, 0);

    connect(m_temperatureMinusButton, &QPushButton::clicked, this, [this]() {
        m_thresholdsDirty = true;
        m_temperatureThreshold->setValue(m_temperatureThreshold->value() - 0.1);
    });
    connect(m_temperaturePlusButton, &QPushButton::clicked, this, [this]() {
        m_thresholdsDirty = true;
        m_temperatureThreshold->setValue(m_temperatureThreshold->value() + 0.1);
    });
    connect(m_humidityMinusButton, &QPushButton::clicked, this, [this]() {
        m_thresholdsDirty = true;
        m_humidityThreshold->setValue(m_humidityThreshold->value() - 1.0);
    });
    connect(m_humidityPlusButton, &QPushButton::clicked, this, [this]() {
        m_thresholdsDirty = true;
        m_humidityThreshold->setValue(m_humidityThreshold->value() + 1.0);
    });
    connect(m_temperatureThreshold,
            static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
            this, [this]() { m_thresholdsDirty = true; });
    connect(m_humidityThreshold,
            static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
            this, [this]() { m_thresholdsDirty = true; });
    connect(m_applyThresholdButton, &QPushButton::clicked,
            this, &MainWindow::applyThresholds);

    m_trendPage = createTrendPage();
    m_pages->addWidget(m_trendPage);
    m_pages->setCurrentWidget(m_mainPage);

    connect(m_trendButton, &QPushButton::clicked, this, [this]() {
        m_pages->setCurrentWidget(m_trendPage);
    });
    connect(m_backButton, &QPushButton::clicked, this, [this]() {
        m_pages->setCurrentWidget(m_mainPage);
    });

    setControlsEnabled(false);
}

QWidget *MainWindow::createTrendPage()
{
    QWidget *page = new QWidget(m_pages);
    page->setObjectName("root");

    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    QWidget *header = new QWidget(page);
    header->setObjectName("header");
    header->setFixedHeight(48);
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(4, 0, 4, 0);
    headerLayout->setSpacing(10);

    QWidget *titleBlock = new QWidget(header);
    QVBoxLayout *titleLayout = new QVBoxLayout(titleBlock);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(0);
    QLabel *eyebrow = new QLabel(
        QStringLiteral("TEMPERATURE HISTORY  /  120 SAMPLES"), titleBlock);
    eyebrow->setObjectName("eyebrow");
    QLabel *title = new QLabel(QStringLiteral("历史趋势"), titleBlock);
    title->setObjectName("title");
    titleLayout->addWidget(eyebrow);
    titleLayout->addWidget(title);
    headerLayout->addWidget(titleBlock);
    headerLayout->addStretch(1);

    m_backButton = createControlButton(QStringLiteral("返回"));
    m_backButton->setObjectName("navButton");
    m_backButton->setFixedSize(64, 32);
    headerLayout->addWidget(m_backButton);
    layout->addWidget(header);

    m_trendChart = new TemperatureTrendChart(page);
    layout->addWidget(m_trendChart, 1);
    return page;
}

QWidget *MainWindow::createMetricCard(const QString &title,
                                      const QString &unit,
                                      QLabel **valueLabel,
                                      QLabel **hintLabel,
                                      const QString &objectName)
{
    QFrame *card = new QFrame(this);
    card->setObjectName(objectName);
    card->setProperty("card", true);
    card->setMinimumWidth(120);
    card->setStyleSheet(CardStyle);

    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(11, 7, 11, 7);
    layout->setSpacing(1);

    QLabel *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName("cardTitle");
    layout->addWidget(titleLabel);

    QHBoxLayout *valueLayout = new QHBoxLayout;
    valueLayout->setSpacing(4);
    QLabel *value = new QLabel(QStringLiteral("—"), card);
    value->setObjectName("metricValue");
    value->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    valueLayout->addWidget(value);
    if (!unit.isEmpty()) {
        QLabel *unitLabel = new QLabel(unit, card);
        unitLabel->setObjectName("unit");
        unitLabel->setAlignment(Qt::AlignLeft | Qt::AlignBottom);
        unitLabel->setContentsMargins(0, 0, 0, 5);
        valueLayout->addWidget(unitLabel);
    }
    valueLayout->addStretch(1);
    layout->addLayout(valueLayout, 1);

    QLabel *hint = new QLabel(QStringLiteral("等待数据"), card);
    hint->setObjectName("cardHint");
    layout->addWidget(hint);

    *valueLabel = value;
    *hintLabel = hint;
    return card;
}

QPushButton *MainWindow::createControlButton(const QString &text)
{
    QPushButton *button = new QPushButton(text, this);
    button->setMinimumHeight(45);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QWidget *MainWindow::createThresholdRow(const QString &label,
                                        QPushButton **minusButton,
                                        QPushButton **plusButton,
                                        QDoubleSpinBox **spinBox)
{
    QWidget *row = new QWidget(this);
    QHBoxLayout *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    QLabel *nameLabel = new QLabel(label, row);
    nameLabel->setObjectName("thresholdLabel");
    nameLabel->setFixedWidth(31);
    layout->addWidget(nameLabel);

    QPushButton *minus = createControlButton(QStringLiteral("−"));
    minus->setObjectName("stepButton");
    minus->setFixedWidth(34);
    minus->setMinimumHeight(34);
    layout->addWidget(minus);

    QDoubleSpinBox *value = new QDoubleSpinBox(row);
    value->setButtonSymbols(QAbstractSpinBox::NoButtons);
    value->setAlignment(Qt::AlignCenter);
    value->setKeyboardTracking(false);
    value->setMinimumHeight(34);
    layout->addWidget(value, 1);

    QPushButton *plus = createControlButton(QStringLiteral("+"));
    plus->setObjectName("stepButton");
    plus->setFixedWidth(34);
    plus->setMinimumHeight(34);
    layout->addWidget(plus);

    if (label == QStringLiteral("温度")) {
        value->setRange(20.0, 50.0);
        value->setDecimals(1);
        value->setSingleStep(0.1);
        value->setSuffix(QStringLiteral(" °C"));
        value->setValue(30.0);
    } else {
        value->setRange(30.0, 90.0);
        value->setDecimals(0);
        value->setSingleStep(1.0);
        value->setSuffix(QStringLiteral(" %"));
        value->setValue(65.0);
    }

    *minusButton = minus;
    *plusButton = plus;
    *spinBox = value;
    return row;
}

void MainWindow::applyStyle()
{
    setStyleSheet(QStringLiteral(
        "QWidget { color: #dcebf7; font-family: 'Noto Sans CJK SC';"
        "           font-size: 12px; }"
        "QWidget#root { background: #071521; }"
        "QStackedWidget#pageStack { background: #071521; }"
        "QWidget#header { background: transparent; }"
        "QLabel#eyebrow { color: #42d9f5; font-size: 9px;"
        "                 font-weight: bold; letter-spacing: 1px; }"
        "QLabel#title { color: #f2f8fc; font-size: 20px; font-weight: bold; }"
        "QLabel#connection { background: #382d18; color: #f2b94b;"
        "                    border: 1px solid #6b5427; border-radius: 15px;"
        "                    padding: 0 12px; font-size: 11px; }"
        "QLabel#connection[connected=\"true\"] {"
        "  background: #10362d; color: #58dda1; border-color: #1f7057; }"
        "QLabel#clock { color: #a8bdcc; font-size: 15px; font-weight: bold; }"
        "QLabel#cardTitle { color: #89a3b7; font-size: 11px; }"
        "QLabel#metricValue { color: #f2f8fc; font-size: 29px;"
        "                     font-weight: bold; }"
        "QLabel#unit { color: #84a0b5; font-size: 11px; }"
        "QLabel#cardHint { color: #668297; font-size: 9px; }"
        "QFrame#alarmCard { border-left: 4px solid #2ecc88; }"
        "QFrame#alarmCard[alarm=\"true\"] { border-left-color: #ff5d68;"
        "                                  background: #30191e; }"
        "QLabel#sectionTitle { color: #b9cedd; font-size: 11px;"
        "                      font-weight: bold; }"
        "QLabel#smallHint, QLabel#thresholdHint { color: #668297;"
        "                                          font-size: 9px; }"
        "QLabel#thresholdLabel { color: #8aa4b8; font-size: 10px; }"
        "QPushButton { background: #19354b; color: #dcebf7;"
        "              border: 1px solid #28516d; border-radius: 7px;"
        "              padding: 3px 7px; font-size: 11px; }"
        "QPushButton:pressed { background: #247b91; border-color: #42d9f5; }"
        "QPushButton[selected=\"true\"] { background: #126577;"
        "                               border-color: #42d9f5; color: #ffffff; }"
        "QPushButton:disabled { background: #111f2a; color: #526675;"
        "                       border-color: #1a2d3b; }"
        "QPushButton#stepButton { background: #132d40; font-size: 18px;"
        "                         font-weight: bold; padding: 0; }"
        "QPushButton#applyButton { background: #167c72; border-color: #30bda9;"
        "                          font-weight: bold; }"
        "QPushButton#applyButton:pressed { background: #23a894; }"
        "QPushButton#navButton { background: #12354a; border-color: #2e6b87;"
        "                        font-weight: bold; padding: 0 8px; }"
        "QPushButton#navButton:pressed { background: #167c72;"
        "                               border-color: #42d9f5; }"
        "QDoubleSpinBox { background: #091924; color: #f2f8fc;"
        "                 border: 1px solid #244459; border-radius: 6px;"
        "                 font-size: 12px; font-weight: bold; padding: 0 3px; }"
        "QDoubleSpinBox:disabled { color: #526675; border-color: #1a2d3b; }"
        "QToolTip { background: #102536; color: #dcebf7;"
        "           border: 1px solid #28516d; padding: 4px; }"
    ));
}

void MainWindow::updateClock()
{
    m_clockLabel->setText(QDateTime::currentDateTime()
                          .toString(QStringLiteral("MM-dd  HH:mm:ss")));
}

void MainWindow::onConnectionChanged(bool connected,
                                     const QString &message)
{
    m_connected = connected;
    m_connectionLabel->setText(message);
    m_connectionLabel->setProperty("connected", connected);
    requiteStyle(m_connectionLabel);

    setControlsEnabled(connected);
    if (!connected) {
        m_temperatureHint->setText(QStringLiteral("数据可能已过期"));
        m_humidityHint->setText(QStringLiteral("数据可能已过期"));
    }
}

void MainWindow::onRegistersUpdated(const ModbusRegisters &registers)
{
    const double temperature = registers.temperature / 100.0;
    const double humidity = registers.humidity / 100.0;

    m_temperatureValue->setText(QString::number(temperature, 'f', 2));
    m_humidityValue->setText(QString::number(humidity, 'f', 2));
    m_temperatureHint->setText(
        QStringLiteral("阈值 %1 °C")
        .arg(registers.temperatureThreshold / 100.0, 0, 'f', 1));
    m_humidityHint->setText(
        QStringLiteral("阈值 %1 %RH")
        .arg(registers.humidityThreshold / 100.0, 0, 'f', 1));
    m_uptimeValue->setText(formatUptime(registers.uptime));
    m_uptimeHint->setText(QStringLiteral("守护进程运行秒数"));

    setAlarmDisplay(registers.alarm);
    m_chart->addSample(temperature, humidity, registers.receivedAtMs);
    m_trendChart->addSample(temperature);
    m_chart->setThresholds(registers.temperatureThreshold / 100.0,
                           registers.humidityThreshold / 100.0);

    m_ledOffButton->setProperty("selected", registers.led == 0);
    m_ledOnButton->setProperty("selected", registers.led == 1);
    m_ledBlinkButton->setProperty("selected", registers.led == 2);
    m_buzzerOffButton->setProperty("selected", registers.buzzer == 0);
    m_buzzerOnButton->setProperty("selected", registers.buzzer == 1);
    requiteStyle(m_ledOffButton);
    requiteStyle(m_ledOnButton);
    requiteStyle(m_ledBlinkButton);
    requiteStyle(m_buzzerOffButton);
    requiteStyle(m_buzzerOnButton);

    if (!m_thresholdsDirty) {
        QSignalBlocker temperatureBlocker(m_temperatureThreshold);
        QSignalBlocker humidityBlocker(m_humidityThreshold);
        m_temperatureThreshold->setValue(
            registers.temperatureThreshold / 100.0);
        m_humidityThreshold->setValue(
            registers.humidityThreshold / 100.0);
    } else if (std::fabs(m_temperatureThreshold->value()
                         - registers.temperatureThreshold / 100.0) < 0.001
               && std::fabs(m_humidityThreshold->value()
                            - registers.humidityThreshold / 100.0) < 0.001) {
        m_thresholdsDirty = false;
        m_thresholdHint->setText(QStringLiteral("已同步"));
    }
}

void MainWindow::setAlarmDisplay(quint16 alarm)
{
    QString text;
    QString hint;
    bool active = false;

    switch (alarm) {
    case 0:
        text = QStringLiteral("正常");
        hint = QStringLiteral("环境参数在安全范围");
        break;
    case 1:
        text = QStringLiteral("高温");
        hint = QStringLiteral("已触发温度报警条件");
        active = true;
        break;
    case 2:
        text = QStringLiteral("高湿");
        hint = QStringLiteral("已触发湿度报警条件");
        active = true;
        break;
    case 3:
        text = QStringLiteral("高温 + 高湿");
        hint = QStringLiteral("已触发双重报警条件");
        active = true;
        break;
    default:
        text = QStringLiteral("未知");
        hint = QStringLiteral("报警状态码 %1").arg(alarm);
        active = true;
        break;
    }

    m_alarmValue->setText(text);
    m_alarmHint->setText(hint);
    m_alarmValue->setStyleSheet(active
        ? QStringLiteral("color:#ff7c84; font-size:24px; font-weight:bold;")
        : QStringLiteral("color:#55dc92; font-size:24px; font-weight:bold;"));

    QFrame *card = qobject_cast<QFrame *>(m_alarmValue->parentWidget());
    if (card) {
        card->setProperty("alarm", active);
        requiteStyle(card);
    }
}

void MainWindow::onWriteConfirmed(quint16 address, quint16 value)
{
    if (address == ModbusClient::RegTemperatureThreshold
        || address == ModbusClient::RegHumidityThreshold) {
        m_thresholdHint->setText(QStringLiteral("阈值写入成功"));
    } else if (address == ModbusClient::RegLed) {
        m_ledOffButton->setProperty("selected", value == 0);
        m_ledOnButton->setProperty("selected", value == 1);
        m_ledBlinkButton->setProperty("selected", value == 2);
        requiteStyle(m_ledOffButton);
        requiteStyle(m_ledOnButton);
        requiteStyle(m_ledBlinkButton);
    } else if (address == ModbusClient::RegBuzzer) {
        m_buzzerOffButton->setProperty("selected", value == 0);
        m_buzzerOnButton->setProperty("selected", value == 1);
        requiteStyle(m_buzzerOffButton);
        requiteStyle(m_buzzerOnButton);
    }
}

void MainWindow::onNetworkError(const QString &message)
{
    m_thresholdHint->setText(message);
}

void MainWindow::applyThresholds()
{
    const quint16 temperature = static_cast<quint16>(
        std::lround(m_temperatureThreshold->value() * 100.0));
    const quint16 humidity = static_cast<quint16>(
        std::lround(m_humidityThreshold->value() * 100.0));

    m_thresholdsDirty = true;
    if (m_modbus->writeRegister(ModbusClient::RegTemperatureThreshold,
                                temperature)
        && m_modbus->writeRegister(ModbusClient::RegHumidityThreshold,
                                   humidity)) {
        m_thresholdHint->setText(QStringLiteral("正在写入…"));
    }
}

void MainWindow::setControlsEnabled(bool enabled)
{
    m_ledOffButton->setEnabled(enabled);
    m_ledOnButton->setEnabled(enabled);
    m_ledBlinkButton->setEnabled(enabled);
    m_buzzerOffButton->setEnabled(enabled);
    m_buzzerOnButton->setEnabled(enabled);
    setThresholdControlsEnabled(enabled);
}

void MainWindow::setThresholdControlsEnabled(bool enabled)
{
    m_temperatureMinusButton->setEnabled(enabled);
    m_temperaturePlusButton->setEnabled(enabled);
    m_humidityMinusButton->setEnabled(enabled);
    m_humidityPlusButton->setEnabled(enabled);
    m_temperatureThreshold->setEnabled(enabled);
    m_humidityThreshold->setEnabled(enabled);
    m_applyThresholdButton->setEnabled(enabled);
}

QString MainWindow::formatUptime(quint16 seconds)
{
    const int hours = seconds / 3600;
    const int minutes = (seconds % 3600) / 60;
    const int secs = seconds % 60;
    return QStringLiteral("%1:%2:%3")
        .arg(hours, 2, 10, QLatin1Char('0'))
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}
