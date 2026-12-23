// AltReference.h - what the altitude on the flight screen is measured from (QML singleton "AltRef").
//
// The button at the left of the command bar goes round the references: mean sea level, the WGS84
// ellipsoid, home, the terrain under the vehicle. It changes the altitude tape and the altitude
// cell, nothing that is sent, planned or compared with the terrain: those stay in MSL.
//
// The ellipsoid is reached with the separation the receiver itself used (alt_ellipsoid - alt of
// GPS_RAW_INT): that undoes its own geoid, coarse as it may be. The EGM96 model stands in when the
// receiver does not give it, or gives one that cannot be (0 where the geoid is 47 m up).
//
// ArduPilot can fly on ellipsoid heights (GPS_DRV_OPTIONS bit 4): its altitude is then taken for
// what it is, and a warning says that the rest of the GCS and the mission take it for MSL.
// GUI thread.
#pragma once

#include "vehicle/AltRef.h"

#include <QObject>
#include <QQmlEngine>
#include <QTimer>

namespace corv {

class CommandSender;
class VehicleHub;

class AltReference : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(AltRef)
    QML_SINGLETON
    /// The one chosen, and the one shown: MSL while the chosen one is not known
    Q_PROPERTY(int chosen READ chosen WRITE setChosen NOTIFY changed)
    Q_PROPERTY(int mode READ mode NOTIFY changed)
    Q_PROPERTY(QString tag READ tag NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString tip READ tip NOTIFY changed)
    Q_PROPERTY(bool onEllipsoid READ onEllipsoid NOTIFY changed)
    /// The altitude in the reference shown, m
    Q_PROPERTY(double value READ value NOTIFY valueChanged)
public:
    AltReference(VehicleHub *hub, CommandSender *cmd, QObject *parent);
    static AltReference *s_instance;
    static AltReference *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    int chosen() const { return m_chosen; }
    void setChosen(int mode);
    int mode() const { return m_mode; }
    QString tag() const { return altref::tag(m_mode); }
    QString name() const;
    QString tip() const { return m_tip; }
    bool onEllipsoid() const { return m_onEllipsoid; }
    double value() const { return m_value; }

    /// The next reference there is something to show for.
    Q_INVOKABLE void next();

signals:
    void changed();
    void valueChanged();
    void hudMessage(const QString &text, const QString &level);

private:
    void update();
    void readOption(const VehicleState &s);

    VehicleHub *m_hub;
    CommandSender *m_cmd;
    QTimer m_timer;
    altref::Mode m_chosen = altref::Msl, m_mode = altref::Msl;
    QString m_tip;
    bool m_onEllipsoid = false;
    double m_value = 0;
    int m_sysId = -1, m_asks = 0;
    qint64 m_askedAt = 0;
};

} // namespace corv
