// HgtDownloader.h - elevation tiles from the AWS open data buckets (the
// autoDownloadSRTM of TerrainManager.js and the SRTM half of OfflineDownloader.js).
//
// Copernicus DEM GLO-30 first (Glo30.h, ~40 MB a tile), converted to an SRTM1 .hgt
// in <data root>/terrain/glo30. Where Copernicus has no tile (open sea, the few
// areas left out of GLO-30) and no folder has an SRTM one, SRTM1 from the terrain
// tiles bucket, gunzipped and saved to <data root>/terrain:
//
//   https://elevation-tiles-prod.s3.amazonaws.com/skadi/N47/N47E011.hgt.gz
//
// A tile already on disk as SRTM is fetched again from GLO-30 (ensure), and the
// store reads it again when it arrives. A tile neither bucket has is remembered as
// failed until resetFailures().
#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QQueue>
#include <QSet>

namespace corv {

class HgtDownloader : public QObject
{
    Q_OBJECT
public:
    enum Result { Downloaded, Skipped, NotFound, Error };

    static HgtDownloader &instance();

    /// Fetch the GLO-30 tile if it is not on disk and did not fail before (SRTM when GLO-30 has
    /// none and no folder has one). GUI thread.
    void ensure(int latBase, int lonBase);
    void resetFailures()
    {
        m_failed.clear();
        m_retryAfter.clear();
        m_noGlo30.clear();
    }
    bool busy(int latBase, int lonBase) const { return m_active.contains(key(latBase, lonBase)) || m_queued.contains(key(latBase, lonBase)); }

    // Bulk download (OFFLINE DATA DOWNLOAD): tiles of a lat/lon rectangle, 4 at a time
    void downloadArea(double latSouth, double latNorth, double lonWest, double lonEast);
    void cancelArea();
    static int tileCount(double latSouth, double latNorth, double lonWest, double lonEast);

signals:
    void tileDone(int latBase, int lonBase, int result);
    /// Progress of downloadArea(): counts so far and the total.
    void areaProgress(int downloaded, int skipped, int notFound, int errors, int total);
    void areaFinished(int downloaded, int skipped, int notFound, int errors, int total, bool cancelled);

private:
    HgtDownloader();
    static int key(int latBase, int lonBase) { return (latBase + 90) * 1000 + (lonBase + 180); }
    void pump();
    void start(int latBase, int lonBase);
    void startSrtm(int latBase, int lonBase);
    void finishOne(int latBase, int lonBase, Result r);

    QNetworkAccessManager m_net;
    QQueue<QPair<int, int>> m_queue;
    QSet<int> m_queued, m_active, m_failed;
    QHash<int, qint64> m_retryAfter;   // transient network errors: wait before asking again
    QSet<int> m_noGlo30;   // not in the Copernicus bucket (or not readable): SRTM is the fallback
    // Area run
    QSet<int> m_area;
    int m_areaTotal = 0, m_dl = 0, m_skip = 0, m_nf = 0, m_err = 0;
    bool m_areaRunning = false;
};

} // namespace corv
