#include "link/SerialTransport.h"

#include <QSerialPortInfo>
#ifdef Q_OS_ANDROID
#include "link/AndroidUsbSerial.h"
#endif

using namespace Qt::StringLiterals;

namespace corv {

SerialTransport::SerialTransport(QString port, int baud, QString label, QObject *parent)
    : Transport(parent), m_name(std::move(port)), m_baud(baud), m_label(std::move(label))
{
}

SerialTransport::~SerialTransport() { close(); }

bool SerialTransport::open(QString *error)
{
#ifdef Q_OS_ANDROID
    m_usb = new AndroidUsbSerial(this);
    if (!m_usb->open(m_name, m_baud, error)) {
        delete m_usb;
        m_usb = nullptr;
        return false;
    }
    connect(m_usb, &AndroidUsbSerial::received, this, &Transport::received);
    connect(m_usb, &AndroidUsbSerial::closed, this, [this](const QString &reason) {
        if (!m_closing) emit closed(reason);
    });
    return true;
#endif
    m_port = new QSerialPort(this);
    m_port->setPortName(m_name);
    m_port->setBaudRate(m_baud);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);
    // QSerialPort::close() puts back the settings the port had before open(): on
    // Windows that is DTR_CONTROL_ENABLE, so DTR went high just before the handle
    // closed, the very thing that silences the esp32s31corv USB until it is
    // replugged (the next connection then saw no data). Electron (node-serialport,
    // hupcl false) opened with DTR and RTS disabled and restored nothing.
    m_port->setSettingsRestoredOnClose(false);
    if (!m_port->open(QIODevice::ReadWrite)) {
        if (error) *error = m_port->errorString();
        delete m_port;
        m_port = nullptr;
        return false;
    }
    m_port->setDataTerminalReady(false);
    m_port->setRequestToSend(false);
    // Bytes the driver held from before the connection are not this link's
    m_port->clear(QSerialPort::AllDirections);
    connect(m_port, &QSerialPort::readyRead, this, [this] { emit received(m_port->readAll()); });
    connect(m_port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
        if (e == QSerialPort::NoError || m_closing) return;
        if (e == QSerialPort::ResourceError) emit closed(u"device unplugged"_s);
        else if (e != QSerialPort::TimeoutError) emit closed(u"serial error: %1"_s.arg(m_port->errorString()));
    });
    return true;
}

void SerialTransport::close()
{
    if (m_usb) {
#ifdef Q_OS_ANDROID
        m_closing = true;
        m_usb->close();
        m_usb->deleteLater();
#endif
        m_usb = nullptr;
        return;
    }
    if (!m_port) return;
    m_closing = true;
    if (m_port->isOpen()) {
        // DTR low to the end (settings are not restored on close, see open())
        m_port->setDataTerminalReady(false);
        m_port->setRequestToSend(false);
        m_port->close();
    }
    m_port->deleteLater();
    m_port = nullptr;
}

qint64 SerialTransport::write(const QByteArray &bytes)
{
#ifdef Q_OS_ANDROID
    if (m_usb) return m_usb->write(bytes);
#endif
    return m_port && m_port->isOpen() ? m_port->write(bytes) : -1;
}

QString SerialTransport::describe() const
{
    return u"%1 serial %2 @ %3"_s.arg(m_label == "SERIAL"_L1 ? u"MAVLink"_s : m_label, m_name).arg(m_baud);
}

QList<SerialPortInfo> SerialTransport::listPorts()
{
#ifdef Q_OS_ANDROID
    return AndroidUsbSerial::list();
#endif
    QList<SerialPortInfo> out;
    for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts()) {
        SerialPortInfo i;
        i.path = p.portName();
        i.manufacturer = p.manufacturer();
        i.friendlyName = p.description();
        i.vendorId = p.hasVendorIdentifier() ? QString::number(p.vendorIdentifier(), 16).rightJustified(4, '0'_L1) : QString();
        i.productId = p.hasProductIdentifier() ? QString::number(p.productIdentifier(), 16).rightJustified(4, '0'_L1) : QString();
        i.serialNumber = p.serialNumber();
        out << i;
    }
    return out;
}

} // namespace corv
