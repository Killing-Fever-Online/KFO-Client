#ifndef WEBCACHE_H
#define WEBCACHE_H

#include "assetformats.h"
#include "webcacheworker.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

class AOApplication;
class QThread;
class WebCacheWorker;

class WebCache : public QObject
{
  Q_OBJECT

public:
  explicit WebCache(AOApplication *parent);
  ~WebCache() override;

  QString getCachedPath(const QString &relativePath,
                        const QStringList &suffixes = {""}) const;
  QString requestAsset(AssetClass assetClass, const QString &relativePath);
  QString requestExact(const QString &relativePath);
  // maxFiles <= 0 disables the entry cap for large asset directories.
  // Returns true when the request is started or already pending.
  bool requestDirectory(const QString &relativePath, int maxFiles = 256);
  QString requestUrl(const QString &remoteUrl);
  QString cachedUrlPath(const QString &remoteUrl) const;

  bool remoteAssetsActive() const;
  void clearCache();
  qint64 getCacheSize() const;
  int pendingDownloads(const QString &excludedPrefix = {}) const;
  bool fetchExtensions();

signals:
  void fileDownloaded(const QString &relativePath);
  void downloadFailed(const QString &relativePath);
  void directoryDownloaded(const QString &relativePath, const QStringList &files);
  // Includes immediate subdirectory names for recursive asset pickers.
  void directoryListingDownloaded(const QString &relativePath,
                                  const QStringList &files,
                                  const QStringList &folders);
  void directoryDownloadFailed(const QString &relativePath);
  void extensionsLoaded();
  void extensionsFailed();

private slots:
  void onWorkerFinished(const WebCacheResult &result);

private:
  bool isExpired(const QString &localPath) const;
  bool isCoolingDown(const QString &relativePath) const;
  void expireFailures();
  QString cacheDir() const;
  QString cacheSubdir() const;
  QString resolveCandidates(const QStringList &candidates) const;
  void download(const QString &relativePath);
  void startDownload(const QString &remoteUrl, const QString &localPath,
                     const QString &relativePath, quint64 generation);
  void sendDownload(WebCacheRequest request);
  void dispatch(WebCacheWorker *worker, const WebCacheRequest &request);
  void onDownloadFinished(const WebCacheResult &result);
  void onDirectoryFinished(const WebCacheResult &result);
  void onExtensionsFinished(const WebCacheResult &result);
  QString normalizeRelativePath(const QString &relativePath) const;
  QString urlCachePath(const QString &remoteUrl) const;

  AOApplication *ao_app;
  QThread *m_network_thread;
  QThread *m_directory_thread;
  QThread *m_extensions_thread;
  WebCacheWorker *m_network_worker;
  WebCacheWorker *m_directory_worker;
  WebCacheWorker *m_extensions_worker;
  AssetFormats m_formats;
  QString m_extensions_url;
  quint64 m_generation = 0;
  quint64 m_next_attempt_id = 0;
  quint64 m_extensions_attempt_id = 0;
  QHash<QString, WebCacheRequest> m_pending_downloads;
  QHash<QString, QDateTime> m_failed_downloads;
  QHash<QString, quint64> m_pending_directories;
};

#endif // WEBCACHE_H
