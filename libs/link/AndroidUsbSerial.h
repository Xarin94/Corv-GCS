// AndroidUsbSerial.h - a USB serial device on Android (telemetry radio, flight controller),
// through com.corvsystems.gcs.UsbSerial (packaging/android/src): Android gives an application
// no /dev/tty for a USB device, only the USB host API. SerialTransport uses it in place of
// QSerialPort on Android; the Java side runs the drivers (CDC-ACM, FTDI, CP210x, CH34x).
//
// open() asks the operator for the device (a system dialog) when the application may not use
// it yet, and waits for the answer. The bytes read arrive on a Java thread and are handed to
// this object's thread. Android only.
#pragma once

#include "link/SerialTransport.h"

#include <QJniObject>
#include <QObject>

namespace corv {

class AndroidUsbSerial : public QObject
{
    Q_OBJECT
public:
    explicit AndroidUsbSerial(QObject *parent = nullptr);
    ~AndroidUsbSerial() override;

    /// The USB devices with a serial interface; path is the Android device name (/dev/bus/usb/...).
    static QList<SerialPortInfo> list();

    /// 8N1 at baud; blocks until the operator answers the permission dialog (20 s at most).
    bool open(const QString &device, int baud, QString *error);
    void close();
    qint64 write(const QByteArray &bytes);
    bool isOpen() const { return m_port.isValid(); }

signals:
    void received(const QByteArray &bytes);
    /// Unplugged, or the device failed.
    void closed(const QString &reason);

private:
    QJniObject m_port;
    qint64 m_handle = 0;
};

} // namespace corv
