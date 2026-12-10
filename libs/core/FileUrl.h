// FileUrl.h - what QFile opens for the URL a file dialog gave: the local path on a desktop,
// the URL itself for an Android document (content://, which QFile reads and writes there
// through the content resolver, though it cannot memory-map or rename into it).
#pragma once

#include <QFileInfo>
#include <QUrl>

namespace corv {

inline QString filePathOf(const QUrl &url) { return url.isLocalFile() ? url.toLocalFile() : url.toString(); }

/// The name the operator sees: the file's, or an Android document's display name.
inline QString fileNameOf(const QUrl &url)
{
    if (url.isLocalFile()) return QFileInfo(url.toLocalFile()).fileName();
    const QString shown = QFileInfo(url.toString()).fileName();
    return shown.isEmpty() || shown.contains(u':') ? url.fileName() : shown;
}

} // namespace corv
