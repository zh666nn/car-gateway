#include "mainwindow.h"

#include <QApplication>
#include <QImage>
#include <QMetaObject>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>

#include <cstdio>

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    QApplication application(argc, argv);
    QApplication::setStyle(QStringLiteral("Fusion"));
    qRegisterMetaType<ModbusRegisters>("ModbusRegisters");

    const QString outputPath = argc > 1
        ? QString::fromLocal8Bit(argv[1])
        : QStringLiteral("/tmp/car-ui-smoke.png");

    MainWindow window(QStringLiteral("127.0.0.1"), 502);
    window.resize(800, 480);
    window.show();

    QTimer::singleShot(100, &application, [&window]() {
        QMetaObject::invokeMethod(
            &window, "onConnectionChanged", Qt::DirectConnection,
            Q_ARG(bool, true),
            Q_ARG(QString, QStringLiteral("已连接 · 127.0.0.1:502")));

        for (int i = 0; i < 120; ++i) {
            ModbusRegisters registers;
            registers.temperature = static_cast<quint16>(
                2780 + (i * 13) % 210);
            registers.humidity = static_cast<quint16>(
                5800 + (i * 7) % 500);
            registers.alarm = 0;
            registers.led = 2;
            registers.buzzer = 0;
            registers.temperatureThreshold = 3000;
            registers.humidityThreshold = 6500;
            registers.uptime = 3723;
            registers.valid = true;
            QMetaObject::invokeMethod(&window, "onRegistersUpdated",
                                      Qt::DirectConnection,
                                      Q_ARG(ModbusRegisters, registers));
        }
    });

    QTimer::singleShot(250, &application, [&application, &window,
                                           outputPath]() {
        const QImage image = window.grab().toImage();
        if (image.width() != 800 || image.height() != 480) {
            std::fprintf(stderr, "FAIL: screenshot is %dx%d\n",
                         image.width(), image.height());
            QCoreApplication::exit(1);
            return;
        }
        if (!image.save(outputPath)) {
            std::fprintf(stderr, "FAIL: cannot save screenshot\n");
            QCoreApplication::exit(1);
            return;
        }
        std::printf("PASS: main page rendered to %s\n",
                    outputPath.toLocal8Bit().constData());

        QPushButton *trendButton = 0;
        const QList<QPushButton *> buttons =
            window.findChildren<QPushButton *>();
        for (int i = 0; i < buttons.size(); ++i) {
            if (buttons.at(i)->text() == QStringLiteral("趋势")) {
                trendButton = buttons.at(i);
                break;
            }
        }
        if (!trendButton) {
            std::fprintf(stderr, "FAIL: trend button not found\n");
            QCoreApplication::exit(1);
            return;
        }
        trendButton->click();

        QString trendPath = outputPath;
        trendPath.replace(QStringLiteral(".png"),
                          QStringLiteral("-trend.png"));
        QTimer::singleShot(100, &application,
                           [&application, &window, trendPath]() {
            const QImage trendImage = window.grab().toImage();
            if (trendImage.width() != 800 || trendImage.height() != 480
                || !trendImage.save(trendPath)) {
                std::fprintf(stderr, "FAIL: trend page render/save failed\n");
                QCoreApplication::exit(1);
                return;
            }
            std::printf("PASS: trend page rendered to %s\n",
                        trendPath.toLocal8Bit().constData());

            QPushButton *backButton = 0;
            const QList<QPushButton *> trendButtons =
                window.findChildren<QPushButton *>();
            for (int i = 0; i < trendButtons.size(); ++i) {
                if (trendButtons.at(i)->text() == QStringLiteral("返回")) {
                    backButton = trendButtons.at(i);
                    break;
                }
            }
            QStackedWidget *pages =
                window.findChild<QStackedWidget *>("pageStack");
            if (!backButton || !pages) {
                std::fprintf(stderr, "FAIL: trend navigation is incomplete\n");
                QCoreApplication::exit(1);
                return;
            }
            backButton->click();
            if (pages->currentIndex() != 0) {
                std::fprintf(stderr, "FAIL: back button did not return\n");
                QCoreApplication::exit(1);
                return;
            }
            std::printf("PASS: back navigation returned to main page\n");
            QCoreApplication::exit(0);
        });
    });

    return application.exec();
}
