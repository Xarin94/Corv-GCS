#include "link/AndroidUsbSerial.h"

#include "core/DebugLog.h"

#include <QElapsedTimer>
#include <QHash>
#include <QJniEnvironment>
#include <QMutex>
#include <QThread>
#include <QtCore/qcoreapplication_platform.h>
#include <mutex>

using namespace Qt::StringLiterals;

namespace corv {

namespace {

constexpr char kClass[] = "com/corvsystems/gcs/UsbSerial";
constexpr int kPermissionWaitMs = 20000;

// The open ports by the handle the Java side carries: a callback for a port being closed finds
// nothing (the destructor takes it out first) instead of a dangling pointer
QMutex g_lock;
QHash<qint64, AndroidUsbSerial *> g_ports;
qint64 g_next = 1;

void JNICALL nativeData(JNIEnv *env, jclass, jlong handle, jbyteArray data, jint length)
{
    QByteArray bytes(length, Qt::Uninitialized);
    env->GetByteArrayRegion(data, 0, length, reinterpret_cast<jbyte *>(bytes.data()));
    QMutexLocker lock(&g_lock);
    if (AndroidUsbSerial *p = g_ports.value(qint64(handle)))
        QMetaObject::invokeMethod(p, [p, bytes] { emit p->received(bytes); }, Qt::QueuedConnection);
}

void JNICALL nativeClosed(JNIEnv *env, jclass, jlong handle, jstring reason)
{
    const char *utf = env->GetStringUTFChars(reason, nullptr);
    const QString text = QString::fromUtf8(utf);
    env->ReleaseStringUTFChars(reason, utf);
    QMutexLocker lock(&g_lock);
    if (AndroidUsbSerial *p = g_ports.value(qint64(handle)))
        QMetaObject::invokeMethod(p, [p, text] { emit p->closed(text); }, Qt::QueuedConnection);
}

void registerNatives()
{
    static std::once_flag once;
    std::call_once(once, [] {
        const JNINativeMethod methods[] = {
            {"nativeData", "(J[BI)V", reinterpret_cast<void *>(nativeData)},
            {"nativeClosed", "(JLjava/lang/String;)V", reinterpret_cast<void *>(nativeClosed)},
        };
        QJniEnvironment env;
        if (!env.registerNativeMethods(kClass, methods, 2)) LOG_W("usb") << "cannot register the USB serial callbacks";
    });
}

QJniObject context() { return QNativeInterface::QAndroidApplication::context(); }

bool hasPermission(const QJniObject &name)
{
    return QJniObject::callStaticMethod<jboolean>(kClass, "hasPermission", "(Landroid/content/Context;Ljava/lang/String;)Z",
                                                  context().object(), name.object());
}

} // namespace

AndroidUsbSerial::AndroidUsbSerial(QObject *parent) : QObject(parent) {}

AndroidUsbSerial::~AndroidUsbSerial() { close(); }

QList<SerialPortInfo> AndroidUsbSerial::list()
{
    QList<SerialPortInfo> out;
    const QJniObject arr = QJniObject::callStaticObjectMethod(kClass, "list", "(Landroid/content/Context;)[Ljava/lang/String;",
                                                              context().object());
    if (!arr.isValid()) return out;
    QJniEnvironment env;
    const auto items = arr.object<jobjectArray>();
    const jsize n = env->GetArrayLength(items);
    for (jsize i = 0; i < n; ++i) {
        const QStringList f = QJniObject::fromLocalRef(env->GetObjectArrayElement(items, i)).toString().split('\t'_L1);
        if (f.size() < 7) continue;
        SerialPortInfo p;
        p.path = f[0];
        p.vendorId = f[1];
        p.productId = f[2];
        p.manufacturer = f[4];
        p.serialNumber = f[5];
        const QString product = f[3].isEmpty() ? u"USB %1:%2"_s.arg(f[1], f[2]) : f[3];
        p.friendlyName = u"%1 (%2)"_s.arg(product, f[6]);
        out << p;
    }
    return out;
}

bool AndroidUsbSerial::open(const QString &device, int baud, QString *error)
{
    registerNatives();
    const QJniObject name = QJniObject::fromString(device);
    if (!hasPermission(name)) {
        LOG_I("usb") << "asking for" << device;
        QJniObject::callStaticMethod<void>(kClass, "requestPermission", "(Landroid/content/Context;Ljava/lang/String;)V",
                                           context().object(), name.object());
        // The answer comes from the operator: the link thread waits for it
        QElapsedTimer t;
        t.start();
        bool granted = false;
        while (!(granted = hasPermission(name)) && t.elapsed() < kPermissionWaitMs) QThread::msleep(250);
        if (!granted) {
            if (error) *error = u"Android did not give access to the USB device (allow CORV GCS when asked)"_s;
            return false;
        }
    }
    {
        QMutexLocker lock(&g_lock);
        m_handle = g_next++;
        g_ports.insert(m_handle, this);
    }
    m_port = QJniObject::callStaticObjectMethod(kClass, "open", "(Landroid/content/Context;Ljava/lang/String;IJ)Lcom/corvsystems/gcs/UsbSerial;",
                                                context().object(), name.object(), jint(baud), jlong(m_handle));
    if (!m_port.isValid()) {
        const QString why = QJniObject::getStaticObjectField(kClass, "lastError", "Ljava/lang/String;").toString();
        if (error) *error = why.isEmpty() ? u"cannot open the USB device"_s : why;
        QMutexLocker lock(&g_lock);
        g_ports.remove(m_handle);
        return false;
    }
    LOG_I("usb") << "opened" << device << "at" << baud << "baud";
    return true;
}

void AndroidUsbSerial::close()
{
    {
        QMutexLocker lock(&g_lock);
        g_ports.remove(m_handle);
    }
    if (m_port.isValid()) {
        m_port.callMethod<void>("close", "()V");
        m_port = QJniObject();
    }
}

qint64 AndroidUsbSerial::write(const QByteArray &bytes)
{
    if (!m_port.isValid()) return -1;
    QJniEnvironment env;
    jbyteArray arr = env->NewByteArray(jsize(bytes.size()));
    env->SetByteArrayRegion(arr, 0, jsize(bytes.size()), reinterpret_cast<const jbyte *>(bytes.constData()));
    const jint n = m_port.callMethod<jint>("write", "([B)I", arr);
    env->DeleteLocalRef(arr);
    return n;
}

} // namespace corv
