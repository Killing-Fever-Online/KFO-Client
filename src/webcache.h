#ifndef WEBCACHE_H
#define WEBCACHE_H

#include "assetformats.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

class AOApplication;
class QNetworkReply;

class WebCache : public QObject
{
  Q_OBJECT

public:
  explicit WebCache(AOApplication *parent);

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
  void onDownloadFinished(QNetworkReply *reply);
  void onDirectoryFinished(QNetworkReply *reply);
  void onExtensionsFinished(QNetworkReply *reply);

private:
  bool isExpired(const QString &localPath) const;
  QString cacheDir() const;
  QString cacheSubdir() const;
  QString resolveCandidates(const QStringList &candidates) const;
  void download(const QString &relativePath);
  void startDownload(const QString &remoteUrl, const QString &localPath,
                     const QString &relativePath, quint64 generation);
  QString normalizeRelativePath(const QString &relativePath) const;
  QString urlCachePath(const QString &remoteUrl) const;

  AOApplication *ao_app;
  QNetworkAccessManager *m_network_manager;
  QNetworkAccessManager *m_directory_manager;
  QNetworkAccessManager *m_extensions_manager;
  AssetFormats m_formats;
  QString m_extensions_url;
  quint64 m_generation = 0;
  QSet<QString> m_pending_downloads;
  QSet<QString> m_failed_downloads;
  QSet<QString> m_pending_directories;
};

#endif // WEBCACHE_H
