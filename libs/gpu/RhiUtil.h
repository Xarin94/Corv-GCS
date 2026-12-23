// RhiUtil.h - small QRhi helpers shared across the 3D renderers.
#pragma once

#include "core/DebugLog.h"

#include <QFile>
#include <QString>
#include <memory>
#include <rhi/qrhi.h>

namespace corv::rhi {

inline QShader loadShader(const QString &name)
{
    QFile f(name);
    if (!f.open(QIODevice::ReadOnly)) {
        LOG_E("gpu") << "shader missing:" << name;
        return {};
    }
    return QShader::fromSerialized(f.readAll());
}

inline QRhiGraphicsPipeline::TargetBlend premulBlend()
{
    QRhiGraphicsPipeline::TargetBlend b;
    b.enable = true;
    b.srcColor = QRhiGraphicsPipeline::One;
    b.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
    b.srcAlpha = QRhiGraphicsPipeline::One;
    b.dstAlpha = QRhiGraphicsPipeline::OneMinusSrcAlpha;
    return b;
}

/// A resource the frame's commands may still use: destroyed at the end of the frame.
template <class T>
inline void retire(std::unique_ptr<T> &p)
{
    if (p) p.release()->deleteLater();
}

} // namespace corv::rhi
