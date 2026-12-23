// GimbalItem.h - where the camera gimbal points, beside ROTOR LOAD
//
// The camera from the side on its mount, the nose to the right, in the middle of
// a ring: what it sees is a cone that turns with the tilt. Ticks on the ring mark
// the ends of the travel where they are known. Underneath, the tilt and the pan in
// figures and nothing else. The drawing and the figures turn red when the gimbal is
// at an end (VehicleState::gimbalTiltAtLimit, gimbalPanAtLimit).
//
// It only shows: the gimbal is not commanded from here. Visible while the
// vehicle sends its gimbal's attitude.
#pragma once

#include <QQuickPaintedItem>
#include <optional>
#include <utility>

namespace corv {

class GimbalItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)
public:
    explicit GimbalItem(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;

    bool shown() const { return m_shown; }
    /// What is drawn now (tests): tilt, pan, degrees, and whether each is at an end.
    Q_INVOKABLE QVariantMap readings() const;

signals:
    void shownChanged();

protected:
    void componentComplete() override;

private:
    struct Axis {
        double deg = 0;      // tilt + up, pan + to the right of the nose
        double fov = 0;      // of the picture along it (the tilt's alone is drawn)
        bool atEnd = false;
        std::optional<std::pair<double, double>> ends;
        bool operator==(const Axis &o) const;
    };

    void refresh();
    void draw(QPainter *p, double w, double h, bool shadow);

    bool m_shown = false;
    Axis m_tilt, m_pan;
};

} // namespace corv
