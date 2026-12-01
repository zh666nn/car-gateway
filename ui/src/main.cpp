#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFont>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("car-ui"));
    QApplication::setApplicationVersion(QStringLiteral("1.0.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("i.MX6ULL 车载环境监控 Qt5 界面"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption hostOption(
        QStringList() << QStringLiteral("H") << QStringLiteral("host"),
        QStringLiteral("Modbus TCP 主机地址。"),
        QStringLiteral("address"),
        QStringLiteral("127.0.0.1"));
    QCommandLineOption portOption(
        QStringList() << QStringLiteral("p") << QStringLiteral("port"),
        QStringLiteral("Modbus TCP 端口。"),
        QStringLiteral("port"),
        QStringLiteral("502"));
    QCommandLineOption windowedOption(
        QStringLiteral("windowed"),
        QStringLiteral("窗口模式启动，便于桌面调试。"));
    parser.addOption(hostOption);
    parser.addOption(portOption);
    parser.addOption(windowedOption);
    parser.process(application);

    bool portOk = false;
    const uint parsedPort = parser.value(portOption).toUInt(&portOk);
    if (!portOk || parsedPort == 0 || parsedPort > 65535) {
        parser.showHelp(2);
    }

    QApplication::setStyle(QStringLiteral("Fusion"));
    QFont applicationFont(QStringLiteral("Noto Sans CJK SC"));
    applicationFont.setPixelSize(12);
    application.setFont(applicationFont);

    MainWindow window(parser.value(hostOption),
                      static_cast<quint16>(parsedPort));
    if (parser.isSet(windowedOption)) {
        window.show();
    } else {
        window.setCursor(Qt::BlankCursor);
        window.showFullScreen();
    }
    window.start();

    return application.exec();
}

