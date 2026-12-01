#include "modbusclient.h"

#include <QCoreApplication>
#include <QHash>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <cstdio>

namespace {

quint16 u16(const QByteArray &data, int offset)
{
    return static_cast<quint16>(
        (static_cast<quint8>(data.at(offset)) << 8)
        | static_cast<quint8>(data.at(offset + 1)));
}

void appendU16(QByteArray &data, quint16 value)
{
    data.append(static_cast<char>((value >> 8) & 0xFF));
    data.append(static_cast<char>(value & 0xFF));
}

QByteArray responseFor(const QByteArray &request)
{
    const quint16 transaction = u16(request, 0);
    const quint8 function = static_cast<quint8>(request.at(7));
    QByteArray pdu;

    if (function == 0x03) {
        pdu.append(static_cast<char>(0x03));
        pdu.append(static_cast<char>(16));
        appendU16(pdu, 2650);
        appendU16(pdu, 5530);
        appendU16(pdu, 1);
        appendU16(pdu, 1);
        appendU16(pdu, 0);
        appendU16(pdu, 3000);
        appendU16(pdu, 6500);
        appendU16(pdu, 123);
    } else {
        pdu = request.mid(7);
    }

    QByteArray response;
    appendU16(response, transaction);
    appendU16(response, 0);
    appendU16(response, static_cast<quint16>(pdu.size() + 1));
    response.append(static_cast<char>(1));
    response.append(pdu);
    return response;
}

} // namespace

class ProtocolHarness : public QObject
{
    Q_OBJECT

public:
    explicit ProtocolHarness(QObject *parent = 0)
        : QObject(parent),
          m_client(0),
          m_peer(0),
          m_connections(0),
          m_readRequests(0),
          m_writeRequests(0),
          m_writeConfirmed(false),
          m_reconnected(false)
    {
        connect(&m_server, &QTcpServer::newConnection,
                this, &ProtocolHarness::onNewConnection);
    }

    bool start()
    {
        if (!m_server.listen(QHostAddress::LocalHost, 0)) {
            std::fprintf(stderr, "listen error: %s\n",
                         m_server.errorString().toLocal8Bit().constData());
            return false;
        }

        m_client = new ModbusClient(QStringLiteral("127.0.0.1"),
                                    m_server.serverPort(), this);
        connect(m_client, &ModbusClient::connectionChanged,
                this, &ProtocolHarness::onConnectionChanged);
        connect(m_client, &ModbusClient::registersUpdated,
                this, &ProtocolHarness::onRegistersUpdated);
        connect(m_client, &ModbusClient::registerWriteConfirmed,
                this, &ProtocolHarness::onWriteConfirmed);
        connect(m_client, &ModbusClient::errorOccurred,
                this, &ProtocolHarness::onError);
        m_client->start();

        QTimer::singleShot(5000, this, &ProtocolHarness::timeout);
        return true;
    }

private slots:
    void onNewConnection()
    {
        while (m_server.hasPendingConnections()) {
            QTcpSocket *socket = m_server.nextPendingConnection();
            ++m_connections;
            m_peer = socket;
            m_buffers.insert(socket, QByteArray());
            connect(socket, &QTcpSocket::readyRead,
                    this, &ProtocolHarness::onServerReadyRead);
        }
    }

    void onServerReadyRead()
    {
        QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
        if (!socket)
            return;

        QByteArray &buffer = m_buffers[socket];
        buffer.append(socket->readAll());

        while (buffer.size() >= 6) {
            const quint16 mbapLength = u16(buffer, 4);
            const int frameLength = 6 + mbapLength;
            if (buffer.size() < frameLength)
                return;

            const QByteArray request = buffer.left(frameLength);
            buffer.remove(0, frameLength);
            if (u16(request, 2) != 0 || request.size() < 12
                || static_cast<quint8>(request.at(6)) != 1) {
                fail(QStringLiteral("请求的 MBAP 格式错误"));
                return;
            }

            const quint8 function = static_cast<quint8>(request.at(7));
            const QByteArray response = responseFor(request);
            if (function == 0x03) {
                ++m_readRequests;
                if (u16(request, 8) != 0 || u16(request, 10) != 8) {
                    fail(QStringLiteral("0x03 请求地址或数量错误"));
                    return;
                }

                // Deliberately split the first response to exercise the
                // client's half-frame handling.
                if (m_readRequests == 1) {
                    socket->write(response.left(5));
                    socket->flush();
                    QTimer::singleShot(20, socket, [socket, response]() {
                        socket->write(response.mid(5));
                        socket->flush();
                    });
                } else {
                    socket->write(response);
                    socket->flush();
                }
            } else if (function == 0x06) {
                ++m_writeRequests;
                if (u16(request, 8) != ModbusClient::RegLed
                    || u16(request, 10) != 2) {
                    fail(QStringLiteral("0x06 请求地址或值错误"));
                    return;
                }
                socket->write(response);
                socket->flush();
            } else {
                fail(QStringLiteral("收到未预期的功能码"));
                return;
            }
        }
    }

    void onConnectionChanged(bool connected, const QString &message)
    {
        std::printf("connection=%d %s\n",
                    connected ? 1 : 0,
                    message.toLocal8Bit().constData());
        if (connected && m_connections >= 2)
            m_reconnected = true;
    }

    void onRegistersUpdated(const ModbusRegisters &registers)
    {
        if (m_readRequests == 1) {
            if (registers.temperature != 2650
                || registers.humidity != 5530
                || registers.alarm != 1
                || registers.temperatureThreshold != 3000
                || registers.humidityThreshold != 6500
                || registers.uptime != 123) {
                fail(QStringLiteral("寄存器解码错误"));
                return;
            }
            if (!m_client->writeRegister(ModbusClient::RegLed, 2)) {
                fail(QStringLiteral("写请求未进入队列"));
                return;
            }
        } else if (m_reconnected && m_writeConfirmed) {
            std::printf("PASS: read, fragmented response, write, reconnect\n");
            QCoreApplication::exit(0);
        }
    }

    void onWriteConfirmed(quint16 address, quint16 value)
    {
        if (address != ModbusClient::RegLed || value != 2) {
            fail(QStringLiteral("写回显不匹配"));
            return;
        }

        m_writeConfirmed = true;
        if (m_peer)
            m_peer->disconnectFromHost();
    }

    void onError(const QString &message)
    {
        fail(QStringLiteral("未预期错误: %1").arg(message));
    }

    void timeout()
    {
        fail(QStringLiteral("测试超时"));
    }

private:
    void fail(const QString &message)
    {
        std::fprintf(stderr, "FAIL: %s\n", message.toLocal8Bit().constData());
        QCoreApplication::exit(1);
    }

    QTcpServer m_server;
    ModbusClient *m_client;
    QTcpSocket *m_peer;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    int m_connections;
    int m_readRequests;
    int m_writeRequests;
    bool m_writeConfirmed;
    bool m_reconnected;
};

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    ProtocolHarness harness;
    if (!harness.start()) {
        std::fprintf(stderr, "FAIL: 无法启动本地测试从站\n");
        return 1;
    }
    return application.exec();
}

#include "modbusclient_test.moc"
