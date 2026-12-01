#include "modbusclient.h"

#include <QAbstractSocket>
#include <QDateTime>
#include <QTcpSocket>
#include <QTimer>

namespace {

void appendU16(QByteArray &data, quint16 value)
{
    data.append(static_cast<char>((value >> 8) & 0xFF));
    data.append(static_cast<char>(value & 0xFF));
}

quint16 readU16(const QByteArray &data, int offset)
{
    return static_cast<quint16>(
        (static_cast<quint8>(data.at(offset)) << 8)
        | static_cast<quint8>(data.at(offset + 1)));
}

QString exceptionText(quint8 code)
{
    switch (code) {
    case 0x01:
        return QStringLiteral("不支持的功能码");
    case 0x02:
        return QStringLiteral("非法寄存器地址");
    case 0x03:
        return QStringLiteral("非法寄存器值");
    case 0x04:
        return QStringLiteral("从站设备故障");
    default:
        return QStringLiteral("Modbus 异常 0x%1")
            .arg(code, 2, 16, QLatin1Char('0'));
    }
}

} // namespace

ModbusClient::ModbusClient(const QString &host, quint16 port, QObject *parent)
    : QObject(parent),
      m_host(host),
      m_port(port),
      m_socket(new QTcpSocket(this)),
      m_pollTimer(new QTimer(this)),
      m_requestTimer(new QTimer(this)),
      m_reconnectTimer(new QTimer(this)),
      m_hasActiveRequest(false),
      m_reportedConnected(false),
      m_nextTransaction(1)
{
    qRegisterMetaType<ModbusRegisters>("ModbusRegisters");

    m_pollTimer->setInterval(500);
    m_requestTimer->setSingleShot(true);
    m_requestTimer->setInterval(1500);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(1500);

    connect(m_socket, &QTcpSocket::connected,
            this, &ModbusClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &ModbusClient::onDisconnected);
    connect(m_socket,
            static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(
                &QAbstractSocket::error),
            this, &ModbusClient::onSocketError);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &ModbusClient::onReadyRead);
    connect(m_pollTimer, &QTimer::timeout,
            this, &ModbusClient::onPollTimeout);
    connect(m_requestTimer, &QTimer::timeout,
            this, &ModbusClient::onRequestTimeout);
    connect(m_reconnectTimer, &QTimer::timeout,
            this, &ModbusClient::connectToServer);
}

void ModbusClient::start()
{
    scheduleReconnect();
}

bool ModbusClient::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

QString ModbusClient::endpoint() const
{
    return QStringLiteral("%1:%2").arg(m_host).arg(m_port);
}

void ModbusClient::connectToServer()
{
    if (isConnected() || m_socket->state() == QAbstractSocket::ConnectingState)
        return;

    m_socket->abort();
    m_socket->connectToHost(m_host, m_port);
}

void ModbusClient::onConnected()
{
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_receiveBuffer.clear();
    m_requestQueue.clear();
    m_hasActiveRequest = false;
    m_requestTimer->stop();
    m_reportedConnected = true;

    emit connectionChanged(true, QStringLiteral("已连接 · %1").arg(endpoint()));
    m_pollTimer->start();
    requestPoll();
}

void ModbusClient::onDisconnected()
{
    m_pollTimer->stop();
    m_requestTimer->stop();
    m_receiveBuffer.clear();
    m_requestQueue.clear();
    m_hasActiveRequest = false;
    setConnected(false, QStringLiteral("连接断开，正在重连"));
    scheduleReconnect();
}

void ModbusClient::onSocketError()
{
    if (isConnected())
        return;

    QString message = m_socket->errorString();
    if (message.trimmed().isEmpty())
        message = QStringLiteral("无法连接");

    m_pollTimer->stop();
    m_requestTimer->stop();
    m_receiveBuffer.clear();
    m_requestQueue.clear();
    m_hasActiveRequest = false;
    setConnected(false, QStringLiteral("%1，正在重连").arg(message));
    scheduleReconnect();
}

void ModbusClient::onReadyRead()
{
    m_receiveBuffer.append(m_socket->readAll());

    while (m_receiveBuffer.size() >= 6) {
        const quint16 mbapLength = readU16(m_receiveBuffer, 4);
        if (mbapLength < 2 || mbapLength > 254) {
            failLink(QStringLiteral("收到非法 MBAP 长度"));
            return;
        }

        const int frameLength = 6 + mbapLength;
        if (m_receiveBuffer.size() < frameLength)
            return;

        const QByteArray frame = m_receiveBuffer.left(frameLength);
        m_receiveBuffer.remove(0, frameLength);
        handleFrame(frame);

        if (!isConnected())
            return;
    }
}

void ModbusClient::onPollTimeout()
{
    requestPoll();
}

void ModbusClient::onRequestTimeout()
{
    failLink(QStringLiteral("请求超时"));
}

void ModbusClient::requestPoll()
{
    if (!isConnected() || m_hasActiveRequest || !m_requestQueue.isEmpty())
        return;

    m_requestQueue.enqueue(makeReadRequest());
    sendNextRequest();
}

void ModbusClient::sendNextRequest()
{
    if (!isConnected() || m_hasActiveRequest || m_requestQueue.isEmpty())
        return;

    m_activeRequest = m_requestQueue.dequeue();
    m_hasActiveRequest = true;
    m_socket->write(m_activeRequest.frame);
    m_socket->flush();
    m_requestTimer->start();
}

ModbusClient::Request ModbusClient::makeReadRequest()
{
    Request request;
    request.kind = ReadAllRegisters;
    request.transaction = m_nextTransaction++;
    if (m_nextTransaction == 0)
        m_nextTransaction = 1;
    request.address = 0;
    request.value = RegisterCount;

    QByteArray pdu;
    pdu.append(static_cast<char>(0x03));
    appendU16(pdu, 0);
    appendU16(pdu, RegisterCount);
    request.frame = buildFrame(request.transaction, pdu);
    return request;
}

ModbusClient::Request ModbusClient::makeWriteRequest(quint16 address,
                                                     quint16 value)
{
    Request request;
    request.kind = WriteSingleRegister;
    request.transaction = m_nextTransaction++;
    if (m_nextTransaction == 0)
        m_nextTransaction = 1;
    request.address = address;
    request.value = value;

    QByteArray pdu;
    pdu.append(static_cast<char>(0x06));
    appendU16(pdu, address);
    appendU16(pdu, value);
    request.frame = buildFrame(request.transaction, pdu);
    return request;
}

QByteArray ModbusClient::buildFrame(quint16 transaction,
                                    const QByteArray &pdu) const
{
    QByteArray frame;
    frame.reserve(pdu.size() + 7);
    appendU16(frame, transaction);
    appendU16(frame, 0);
    appendU16(frame, static_cast<quint16>(pdu.size() + 1));
    frame.append(static_cast<char>(1));
    frame.append(pdu);
    return frame;
}

void ModbusClient::handleFrame(const QByteArray &frame)
{
    if (!m_hasActiveRequest) {
        failLink(QStringLiteral("收到无请求对应的响应"));
        return;
    }

    const quint16 transaction = readU16(frame, 0);
    const quint16 protocol = readU16(frame, 2);
    const quint8 unit = static_cast<quint8>(frame.at(6));
    const QByteArray pdu = frame.mid(7);

    if (transaction != m_activeRequest.transaction) {
        failLink(QStringLiteral("事务号不匹配"));
        return;
    }
    if (protocol != 0 || unit != 1 || pdu.isEmpty()) {
        failLink(QStringLiteral("响应头无效"));
        return;
    }

    m_hasActiveRequest = false;
    m_requestTimer->stop();

    const quint8 function = static_cast<quint8>(pdu.at(0));
    if (function & 0x80) {
        handleException(pdu);
        return;
    }

    if (m_activeRequest.kind == ReadAllRegisters) {
        if (function != 0x03 || pdu.size() != 2 + RegisterCount * 2
            || static_cast<quint8>(pdu.at(1)) != RegisterCount * 2) {
            failLink(QStringLiteral("读寄存器响应格式错误"));
            return;
        }

        m_registers.temperature = readU16(pdu, 2);
        m_registers.humidity = readU16(pdu, 4);
        m_registers.alarm = readU16(pdu, 6);
        m_registers.led = readU16(pdu, 8);
        m_registers.buzzer = readU16(pdu, 10);
        m_registers.temperatureThreshold = readU16(pdu, 12);
        m_registers.humidityThreshold = readU16(pdu, 14);
        m_registers.uptime = readU16(pdu, 16);
        m_registers.valid = true;
        m_registers.receivedAtMs = QDateTime::currentMSecsSinceEpoch();

        emit registersUpdated(m_registers);
    } else {
        if (function != 0x06 || pdu.size() != 5
            || readU16(pdu, 1) != m_activeRequest.address
            || readU16(pdu, 3) != m_activeRequest.value) {
            failLink(QStringLiteral("写寄存器响应格式错误"));
            return;
        }

        emit registerWriteConfirmed(m_activeRequest.address,
                                    m_activeRequest.value);
    }

    sendNextRequest();
}

void ModbusClient::handleException(const QByteArray &pdu)
{
    const quint8 code = pdu.size() >= 2
        ? static_cast<quint8>(pdu.at(1))
        : 0;
    const QString message = exceptionText(code);
    emit errorOccurred(message);
    sendNextRequest();
}

bool ModbusClient::writeRegister(quint16 address, quint16 value)
{
    const bool addressAllowed =
        address == RegLed || address == RegBuzzer
        || address == RegTemperatureThreshold
        || address == RegHumidityThreshold;

    if (!addressAllowed) {
        emit errorOccurred(QStringLiteral("不允许写该寄存器"));
        return false;
    }
    if (!isConnected()) {
        emit errorOccurred(QStringLiteral("设备未连接，控制命令未发送"));
        return false;
    }

    m_requestQueue.enqueue(makeWriteRequest(address, value));
    sendNextRequest();
    return true;
}

void ModbusClient::failLink(const QString &message)
{
    const QString detail = QStringLiteral("%1，正在重连").arg(message);
    m_requestTimer->stop();
    m_pollTimer->stop();
    m_receiveBuffer.clear();
    m_requestQueue.clear();
    m_hasActiveRequest = false;
    m_socket->abort();
    setConnected(false, detail);
    scheduleReconnect();
}

void ModbusClient::setConnected(bool connected, const QString &message)
{
    if (m_reportedConnected != connected)
        m_reportedConnected = connected;
    emit connectionChanged(connected, message);
}

void ModbusClient::scheduleReconnect()
{
    if (!m_reconnectTimer->isActive())
        m_reconnectTimer->start();
}

