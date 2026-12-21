#ifndef WEBCACHE_H
#define WEBCACHE_H

#include "assetformats.h"
#include "downloadscheduler.h"
#include "webcacheworker.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

class QThread;

enum class AssetAvailability { Missing, Cached, Pending };

struct AssetTicket
{
  AssetAvailability state = AssetAvailability::Missing;
  QString relativePath;     // canonical cache-relative path when not Missing
  quint64 subscription = 0; // non-zero while a download is pending

  bool isPending() const { return state == AssetAvailability::Pending; }
  bool isAvailable() const { return state != AssetAvailability::Missing; }
};

// Result of probing several alternative base paths for the same logical asset.
// While Pending, probe identifies the race for probeFinished(); relativePath is
// only filled in for Cached results.
struct AssetProbeTicket
{
  AssetAvailability state = AssetAvailability::Missing;
  QString relativePath;
  quint64 probe = 0;

  bool isPending() const { return state == AssetAvailability::Pending; }
};

class WebCache : public QObject
{
  Q_OBJECT

public:
  explicit WebCache(const QString &cacheRoot, QObject *parent = nullptr);
  ~WebCache() override;

  // Sets the remote content root advertised by the server's ASS packet and
  // derives the per-server cache subdirectory.
  void setRemoteBase(const QString &assetUrl);
  QString remoteBase() const { return m_remoteBase; }
  bool remoteAssetsActive() const;

  // Resolves the first advertised candidate for relativePath and either
  // reports it cached or starts a prioritized download.
  AssetTicket requestAsset(AssetClass assetClass, const QString &relativePath,
                           FetchPriority priority = FetchPriority::Normal);
  AssetTicket requestExact(const QString &relativePath,
                           FetchPriority priority = FetchPriority::Normal);
  // Resolves the first available candidate across alternative base paths (each
  // expanded through the advertised extensions for assetClass). Candidates are
  // probed concurrently and the window grows as they fail; the first cached or
  // downloaded file wins and the remaining probes are released. Completion is
  // always reported through probeFinished(), with an empty path when every
  // candidate failed or the probe was aborted.
  AssetProbeTicket requestFirstAvailable(
      AssetClass assetClass, const QStringList &basePaths,
      FetchPriority priority = FetchPriority::Normal);
  // Drops one waiter for a pending ticket. When the last waiter leaves, queued
  // work is removed and an in-flight transfer is aborted.
  void release(const AssetTicket &ticket);

  QString cachedPath(const QString &relativePath,
                     const QStringList &suffixes = {""}) const;
  // maxFiles <= 0 disables the entry cap for large asset directories.
  // Returns true when the request is started or already pending.
  bool requestDirectory(const QString &relativePath, int maxFiles = 256);

  AssetTicket requestUrl(const QString &remoteUrl,
                         FetchPriority priority = FetchPriority::Normal);
  QString cachedUrlPath(const QString &remoteUrl) const;

  void clearCache();
  qint64 getCacheSize() const;
  int pendingDownloads(const QString &excludedPrefix = {}) const;
  bool fetchExtensions();
  QString cacheRoot() const { return m_cacheRoot; }

signals:
  void fileDownloaded(const QString &relativePath);
  void downloadFailed(const QString &relativePath);
  // relativePath is the winning candidate, or empty when the probe found no
  // candidate at all.
  void probeFinished(quint64 probe, const QString &relativePath);
  void directoryDownloaded(const QString &relativePath, const QStringList &files);
  // Includes immediate subdirectory names for recursive asset pickers.
  void directoryListingDownloaded(const QString &relativePath,
                                  const QStringList &files,
                                  const QStringList &folders);
  void directoryDownloadFailed(const QString &relativePath);
  void extensionsLoaded();
  void extensionsFailed();
  void cacheCleared();

private slots:
  void onWorkerFinished(const WebCacheResult &result);

private:
  struct ActiveProbe
  {
    QString name;
    QStringList candidates;
    int nextIndex = 0;
    int inFlight = 0;
    int window = 0;
    FetchPriority priority = FetchPriority::Normal;
    QHash<QString, AssetTicket> active;
  };

  struct ProbeFailureResult
  {
    bool wasCandidate = false;
    QList<quint64> finished;
  };

  AssetTicket submit(const WebCacheRequest &request, FetchPriority priority);
  void pumpTransfers();
  void dispatchTransfer(const WebCacheRequest &request);
  void cancelTransferAttempt(const WebCacheRequest &request);
  void cancelTransfersForOldGeneration();
  void onAssetFinished(const WebCacheResult &result);
  void onDirectoryFinished(const WebCacheResult &result);
  void onExtensionsFinished(const WebCacheResult &result);
  void dispatch(WebCacheWorker *worker, const WebCacheRequest &request);
  void startProbeCandidates(quint64 probe);
  QList<quint64> onProbeCandidateSucceeded(const QString &relativePath);
  ProbeFailureResult onProbeCandidateFailed(const QString &relativePath);
  void abortAllProbes();
  bool isExpired(const QString &localPath) const;
  bool isCoolingDown(const QString &relativePath) const;
  void expireFailures();
  QString localPathFor(const QString &relativePath) const;
  QString remoteUrlFor(const QString &relativePath) const;
  QString urlCachePath(const QString &remoteUrl) const;

  QString m_cacheRoot;
  QString m_remoteBase;
  QString m_cacheSubdir;
  QThread *m_network_thread;
  QThread *m_directory_thread;
  QThread *m_extensions_thread;
  WebCacheWorker *m_network_worker;
  WebCacheWorker *m_directory_worker;
  WebCacheWorker *m_extensions_worker;
  AssetFormats m_formats;
  DownloadScheduler m_scheduler;
  QString m_extensions_url;
  quint64 m_generation = 0;
  quint64 m_extensions_attempt_id = 0;
  quint64 m_next_directory_attempt_id = 0;
  QHash<QString, QDateTime> m_failed_downloads;
  // Paths the server answered with a permanent client error (e.g. 404). They
  // stay missing for the rest of the session instead of being requested again
  // every time the short retry cooldown expires; forgotten when the cache is
  // cleared or the server changes.
  QSet<QString> m_known_missing;
  QHash<QString, quint64> m_pending_directories;
  QHash<quint64, ActiveProbe> m_probes;
  quint64 m_next_probe_id = 0;
};

#endif // WEBCACHE_H
