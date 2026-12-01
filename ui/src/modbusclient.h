#ifndef MODBUSCLIENT_H
#define MODBUSCLIENT_H

#include <QByteArray>
#include <QMetaType>
#include <QObject>
#include <QQueue>
#include <QString>

class QTcpSocket;
class QTimer;

struct ModbusRegisters {
    ModbusRegisters()
        : temperature(0),
          humidity(0),
          alarm(0),
          led(0),
          buzzer(0),
          temperatureThreshold(3000),
          humidityThreshold(6500),
          uptime(0),
          valid(false),
          receivedAtMs(0)
    {
    }

    quint16 temperature;
    quint16 humidity;
    quint16 alarm;
    quint16 led;
    quint16 buzzer;
    quint16 temperatureThreshold;
    quint16 humidityThreshold;
    quint16 uptime;
    bool valid;
    qint64 receivedAtMs;
};

Q_DECLARE_METATYPE(ModbusRegisters)

class ModbusClient : public QObject
{
    Q_OBJECT

public:
    enum RegisterAddress {
        RegTemperature = 0x0000,
        RegHumidity = 0x0001,
        RegAlarm = 0x0002,
        RegLed = 0x0003,
        RegBuzzer = 0x0004,
        RegTemperatureThreshold = 0x0005,
        RegHumidityThreshold = 0x0006,
        RegUptime = 0x0007,
        RegisterCount = 0x0008
    };

    explicit ModbusClient(const QString &host, quint16 port,
                          QObject *parent = 0);

    void start();
    bool isConnected() const;
    bool writeRegister(quint16 address, quint16 value);
    QString endpoint() const;

signals:
    void connectionChanged(bool connected, const QString &message);
    void registersUpdated(const ModbusRegisters &registers);
    void registerWriteConfirmed(quint16 address, quint16 value);
    void errorOccurred(const QString &message);

private slots:
    void connectToServer();
    void onConnected();
    void onDisconnected();
    void onSocketError();
    void onReadyRead();
    void onPollTimeout();
    void onRequestTimeout();

private:
    enum RequestKind {
        ReadAllRegisters,
        WriteSingleRegister
    };

    struct Request {
        RequestKind kind;
        QByteArray frame;
        quint16 transaction;
        quint16 address;
        quint16 value;
    };

    Request makeReadRequest();
    Request makeWriteRequest(quint16 address, quint16 value);
    QByteArray buildFrame(quint16 transaction, const QByteArray &pdu) const;
    void sendNextRequest();
    void handleFrame(const QByteArray &frame);
    void handleException(const QByteArray &pdu);
    void requestPoll();
    void scheduleReconnect();
    void setConnected(bool connected, const QString &message);
    void failLink(const QString &message);

    QString m_host;
    quint16 m_port;
    QTcpSocket *m_socket;
    QTimer *m_pollTimer;
    QTimer *m_requestTimer;
    QTimer *m_reconnectTimer;
    QByteArray m_receiveBuffer;
    QQueue<Request> m_requestQueue;
    Request m_activeRequest;
    bool m_hasActiveRequest;
    bool m_reportedConnected;
    quint16 m_nextTransaction;
    ModbusRegisters m_registers;
};

#endif // MODBUSCLIENT_H

