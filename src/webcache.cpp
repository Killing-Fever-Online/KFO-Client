#include "webcache.h"

#include "aoapplication.h"
#include "directorylisting.h"
#include "file_functions.h"
#include "options.h"
#include "webcacheretry.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <limits>

namespace {
constexpr quint64 independentGeneration = (std::numeric_limits<quint64>::max)();
constexpr int transferTimeoutMs = 60000;

QString withTrailingSlash(QString path)
{
  if (!path.endsWith('/')) {
    path += '/';
  }
  return path;
}
}

WebCache::WebCache(AOApplication *parent)
    : QObject(parent)
    , ao_app(parent)
    , m_network_thread(new QThread(this))
    , m_directory_thread(new QThread(this))
    , m_extensions_thread(new QThread(this))
    , m_network_worker(new WebCacheWorker)
    , m_directory_worker(new WebCacheWorker)
    , m_extensions_worker(new WebCacheWorker)
{
  qRegisterMetaType<WebCacheResult>("WebCacheResult");
  const auto setupWorker = [this](QThread *thread, WebCacheWorker *worker) {
    worker->moveToThread(thread);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &WebCacheWorker::finished,
            this, &WebCache::onWorkerFinished);
    thread->start();
  };
  setupWorker(m_network_thread, m_network_worker);
  setupWorker(m_directory_thread, m_directory_worker);
  setupWorker(m_extensions_thread, m_extensions_worker);
  qDebug() << "WebCache: Cache directory" << cacheDir();
}

WebCache::~WebCache()
{
  for (QThread *thread : {m_network_thread, m_directory_thread,
                          m_extensions_thread}) {
    thread->quit();
    thread->wait();
  }
}

void WebCache::dispatch(WebCacheWorker *worker,
                        const WebCacheRequest &request)
{
  QMetaObject::invokeMethod(
      worker, [worker, request] { worker->start(request); },
      Qt::QueuedConnection);
}

QString WebCache::cacheDir() const
{
#ifdef Q_OS_LINUX
  return get_app_dir_path() + "/webcache/";
#else
  return QCoreApplication::applicationDirPath() + "/webcache/";
#endif
}

bool WebCache::remoteAssetsActive() const
{
  return Options::getInstance().webcacheEnabled() && !ao_app->asset_url.isEmpty();
}

int WebCache::pendingDownloads(const QString &excludedPrefix) const
{
  int count = 0;
  for (auto it = m_pending_downloads.constBegin();
       it != m_pending_downloads.constEnd(); ++it) {
    if (excludedPrefix.isEmpty() || !it.key().startsWith(excludedPrefix)) {
      ++count;
    }
  }
  return count;
}

bool WebCache::isCoolingDown(const QString &relativePath) const
{
  const auto it = m_failed_downloads.constFind(relativePath);
  return it != m_failed_downloads.constEnd()
      && it.value() > QDateTime::currentDateTimeUtc();
}

void WebCache::expireFailures()
{
  const QDateTime now = QDateTime::currentDateTimeUtc();
  for (auto it = m_failed_downloads.begin(); it != m_failed_downloads.end();) {
    if (it.value() <= now) {
      it = m_failed_downloads.erase(it);
    }
    else {
      ++it;
    }
  }
}

QString WebCache::cacheSubdir() const
{
  const QUrl url(ao_app->asset_url);
  if (!url.isValid() || url.host().isEmpty()
      || (url.scheme() != "http" && url.scheme() != "https")
      || url.path().split('/').contains("..")) {
    return {};
  }
  return withTrailingSlash(url.host() + url.path());
}

QString WebCache::normalizeRelativePath(const QString &relativePath) const
{
  if (relativePath.isEmpty() || relativePath.startsWith('/')
      || relativePath.contains("://") || relativePath.contains(":/")) {
    return {};
  }

  QString cleaned = relativePath;
  cleaned.replace('\\', '/');
  cleaned = QDir::cleanPath(cleaned);
  if (cleaned.isEmpty() || cleaned == "." || cleaned == ".."
      || cleaned.startsWith("../")) {
    return {};
  }
  return cleaned.toLower();
}

bool WebCache::fetchExtensions()
{
  const QUrl url(withTrailingSlash(ao_app->asset_url) + "extensions.json");
  if (!url.isValid() || url.host().isEmpty()
      || (url.scheme() != "http" && url.scheme() != "https")) {
    return false;
  }

  const QString urlString = url.toString();
  if (m_extensions_url == urlString
      && m_formats.manifestState() != AssetFormats::ManifestState::NoManifest) {
    return false;
  }

  m_extensions_url = urlString;
  ++m_generation;
  m_pending_downloads.clear();
  m_failed_downloads.clear();
  m_pending_directories.clear();
  if (!remoteAssetsActive()) {
    qDebug() << "WebCache: ASS downloads are disabled";
    m_formats.clearManifest();
    return false;
  }
  m_formats.beginFetch();

  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Extensions;
  request.url = url;
  request.relativePath = urlString;
  request.generation = m_generation;
  request.attemptId = ++m_next_attempt_id;
  request.timeoutMs = transferTimeoutMs;
  m_extensions_attempt_id = request.attemptId;

  qDebug() << "WebCache: Fetching extensions from" << url;
  dispatch(m_extensions_worker, request);
  return true;
}

void WebCache::onWorkerFinished(const WebCacheResult &result)
{
  switch (result.request.kind) {
  case WebCacheRequest::Kind::Asset:
    onDownloadFinished(result);
    break;
  case WebCacheRequest::Kind::Directory:
    onDirectoryFinished(result);
    break;
  case WebCacheRequest::Kind::Extensions:
    onExtensionsFinished(result);
    break;
  }
}

void WebCache::onExtensionsFinished(const WebCacheResult &result)
{
  if (result.request.generation != m_generation
      || result.request.attemptId != m_extensions_attempt_id) {
    return;
  }

  if (!result.succeeded()) {
    const WebCacheRetryDecision decision = WebCacheRetryPolicy::decide(
        result.request.attempt, result.httpStatus, result.networkError,
        !result.fileError.isEmpty());
    if (decision.retry) {
      WebCacheRequest retry = result.request;
      const quint64 generation = m_generation;
      QTimer::singleShot(decision.retryDelayMs, this,
                         [this, retry, generation]() mutable {
        if (generation != m_generation
            || m_formats.manifestState() != AssetFormats::ManifestState::Pending) {
          return;
        }
        ++retry.attempt;
        retry.attemptId = ++m_next_attempt_id;
        m_extensions_attempt_id = retry.attemptId;
        dispatch(m_extensions_worker, retry);
      });
      return;
    }

    qDebug() << "WebCache: extensions.json failed:" << result.errorString
             << "status" << result.httpStatus;
    m_formats.clearManifest();
    emit extensionsFailed();
    return;
  }

  if (!m_formats.loadManifest(result.data)) {
    qWarning() << "WebCache: Invalid extensions.json";
    m_formats.clearManifest();
    emit extensionsFailed();
    return;
  }

  emit extensionsLoaded();
}

QString WebCache::requestAsset(AssetClass assetClass, const QString &relativePath)
{
  if (!remoteAssetsActive()) {
    return {};
  }
  expireFailures();

  const QString basePath = normalizeRelativePath(relativePath);
  if (basePath.isEmpty()) {
    return {};
  }

  const QString lowerPath =
      resolveCandidates(m_formats.candidates(basePath, assetClass));
  if (!lowerPath.isEmpty()) {
    download(lowerPath);
  }
  return lowerPath;
}

QString WebCache::requestExact(const QString &relativePath)
{
  if (!remoteAssetsActive()) {
    return {};
  }
  expireFailures();

  const QString basePath = normalizeRelativePath(relativePath);
  if (basePath.isEmpty()) {
    return {};
  }

  const QString lowerPath = resolveCandidates({basePath});
  if (!lowerPath.isEmpty()) {
    download(lowerPath);
  }
  return lowerPath;
}

bool WebCache::requestDirectory(const QString &relativePath, int maxFiles)
{
  const QString basePath = normalizeRelativePath(relativePath);
  if (!remoteAssetsActive() || basePath.isEmpty() || cacheSubdir().isEmpty()) {
    return false;
  }
  if (m_pending_directories.contains(basePath)) {
    return true;
  }

  const QString remoteUrl = withTrailingSlash(ao_app->asset_url)
      + ao_app->urlEncodePath(basePath) + "/";
  const QUrl url(remoteUrl);
  if (!url.isValid() || url.host().isEmpty()
      || (url.scheme() != "http" && url.scheme() != "https")) {
    return false;
  }

  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Directory;
  request.url = url;
  request.relativePath = basePath;
  request.generation = m_generation;
  request.attemptId = ++m_next_attempt_id;
  request.directoryLimit = maxFiles;
  request.timeoutMs = transferTimeoutMs;
  m_pending_directories.insert(basePath, request.attemptId);

  qDebug() << "WebCache: Fetching directory" << remoteUrl;
  dispatch(m_directory_worker, request);
  return true;
}

void WebCache::onDirectoryFinished(const WebCacheResult &result)
{
  const QString relativePath = result.request.relativePath;
  const auto pending = m_pending_directories.constFind(relativePath);
  if (result.request.generation != m_generation
      || pending == m_pending_directories.constEnd()
      || pending.value() != result.request.attemptId) {
    return;
  }

  if (!result.succeeded()) {
    const WebCacheRetryDecision decision = WebCacheRetryPolicy::decide(
        result.request.attempt, result.httpStatus, result.networkError,
        !result.fileError.isEmpty());
    if (decision.retry) {
      WebCacheRequest retry = result.request;
      QTimer::singleShot(decision.retryDelayMs, this,
                         [this, retry, relativePath]() mutable {
        auto it = m_pending_directories.find(relativePath);
        if (it == m_pending_directories.end()
            || it.value() != retry.attemptId
            || retry.generation != m_generation) {
          return;
        }
        ++retry.attempt;
        retry.attemptId = ++m_next_attempt_id;
        it.value() = retry.attemptId;
        dispatch(m_directory_worker, retry);
      });
      return;
    }

    m_pending_directories.remove(relativePath);
    qDebug() << "WebCache: Directory failed for" << result.request.url
             << result.errorString << "status" << result.httpStatus;
    emit directoryDownloadFailed(relativePath);
    return;
  }

  m_pending_directories.remove(relativePath);
  const QString html = QString::fromUtf8(result.data);
  const DirectoryListing::Result listing =
      DirectoryListing::parse(html, result.request.directoryLimit);

  qDebug() << "WebCache: Directory" << relativePath << "contains"
           << listing.files.size() << "files and" << listing.folders.size()
           << "folders";
  emit directoryDownloaded(relativePath, listing.files);
  emit directoryListingDownloaded(relativePath, listing.files, listing.folders);
}

QString WebCache::urlCachePath(const QString &remoteUrl) const
{
  const QUrl url(remoteUrl);
  if (!url.isValid() || url.host().isEmpty()
      || (url.scheme() != "http" && url.scheme() != "https")) {
    return {};
  }

  const QString hash = QCryptographicHash::hash(url.toString().toUtf8(),
                                                 QCryptographicHash::Sha256)
                           .toHex()
                           .left(20);
  QString fileName = QFileInfo(url.path()).fileName().toLower();
  if (fileName.isEmpty()) {
    fileName = "asset";
  }
  return cacheDir() + "urls/" + hash + "-" + fileName;
}

QString WebCache::cachedUrlPath(const QString &remoteUrl) const
{
  if (!Options::getInstance().assetStreaming()) {
    return {};
  }

  const QString localPath = urlCachePath(remoteUrl);
  if (!localPath.isEmpty() && file_exists(localPath) && !isExpired(localPath)) {
    return localPath;
  }
  return {};
}

QString WebCache::requestUrl(const QString &remoteUrl)
{
  if (!Options::getInstance().assetStreaming()) {
    return {};
  }
  expireFailures();

  const QUrl url(remoteUrl);
  const QString key = url.toString();
  const QString localPath = urlCachePath(key);
  if (localPath.isEmpty() || isCoolingDown(key)) {
    return {};
  }
  if (file_exists(localPath) && !isExpired(localPath)) {
    return {};
  }
  if (m_pending_downloads.contains(key)) {
    return key;
  }

  startDownload(key, localPath, key, independentGeneration);
  return key;
}

QString WebCache::resolveCandidates(const QStringList &candidates) const
{
  const QString subdir = cacheSubdir();
  if (subdir.isEmpty()) {
    return {};
  }

  for (const QString &candidate : candidates) {
    const QString lowerPath = normalizeRelativePath(candidate);
    if (lowerPath.isEmpty() || isCoolingDown(lowerPath)) {
      continue;
    }

    const QString localPath = cacheDir() + subdir + lowerPath;
    if (file_exists(localPath) && !isExpired(localPath)) {
      return {};
    }
    return lowerPath;
  }
  return {};
}


void WebCache::download(const QString &relativePath)
{
  const QString lowerPath = normalizeRelativePath(relativePath);
  const QString subdir = cacheSubdir();
  if (!remoteAssetsActive() || lowerPath.isEmpty() || subdir.isEmpty()
      || m_pending_downloads.contains(lowerPath)
      || isCoolingDown(lowerPath)) {
    return;
  }

  const QString localPath = cacheDir() + subdir + lowerPath;
  if (file_exists(localPath) && !isExpired(localPath)) {
    return;
  }

  const QString remoteUrl = withTrailingSlash(ao_app->asset_url)
      + ao_app->urlEncodePath(lowerPath);
  startDownload(remoteUrl, localPath, lowerPath, m_generation);
}

void WebCache::startDownload(const QString &remoteUrl, const QString &localPath,
                             const QString &relativePath, quint64 generation)
{
  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Asset;
  request.url = QUrl(remoteUrl);
  request.localPath = localPath;
  request.relativePath = relativePath;
  request.generation = generation;
  request.timeoutMs = transferTimeoutMs;
  sendDownload(request);
}

void WebCache::sendDownload(WebCacheRequest request)
{
  request.attemptId = ++m_next_attempt_id;
  if (request.attempt == 1) {
    m_failed_downloads.remove(request.relativePath);
  }
  m_pending_downloads.insert(request.relativePath, request);
  qDebug() << "WebCache: Downloading" << request.url
           << "attempt" << request.attempt;
  dispatch(m_network_worker, request);
}

void WebCache::onDownloadFinished(const WebCacheResult &result)
{
  const QString relativePath = result.request.relativePath;
  auto pending = m_pending_downloads.find(relativePath);
  if (pending == m_pending_downloads.end()
      || pending.value().attemptId != result.request.attemptId) {
    return;
  }
  if (result.request.generation != m_generation
      && result.request.generation != independentGeneration) {
    m_pending_downloads.erase(pending);
    return;
  }

  if (result.succeeded()) {
    m_pending_downloads.erase(pending);
    m_failed_downloads.remove(relativePath);
    qDebug() << "WebCache: Cached" << result.request.localPath;
    emit fileDownloaded(relativePath);
    return;
  }

  const WebCacheRetryDecision decision = WebCacheRetryPolicy::decide(
      result.request.attempt, result.httpStatus, result.networkError,
      !result.fileError.isEmpty());
  if (decision.retry) {
    WebCacheRequest retry = result.request;
    QTimer::singleShot(decision.retryDelayMs, this,
                       [this, retry, relativePath]() mutable {
      auto it = m_pending_downloads.find(relativePath);
      if (it == m_pending_downloads.end()
          || it.value().attemptId != retry.attemptId
          || (retry.generation != m_generation
              && retry.generation != independentGeneration)) {
        return;
      }
      ++retry.attempt;
      sendDownload(retry);
    });
    return;
  }

  m_pending_downloads.erase(pending);
  m_failed_downloads.insert(
      relativePath,
      QDateTime::currentDateTimeUtc().addMSecs(decision.failureCacheMs));
  qDebug() << "WebCache: Download failed for" << result.request.url
           << result.errorString << result.fileError
           << "status" << result.httpStatus;
  emit downloadFailed(relativePath);
}

QString WebCache::getCachedPath(const QString &relativePath,
                                const QStringList &suffixes) const
{
  if (!remoteAssetsActive()) {
    return {};
  }

  const QString basePath = normalizeRelativePath(relativePath);
  const QString subdir = cacheSubdir();
  if (basePath.isEmpty() || subdir.isEmpty()) {
    return {};
  }

  const QStringList effectiveSuffixes = suffixes.isEmpty() ? QStringList{""} : suffixes;
  for (const QString &suffix : effectiveSuffixes) {
    const QString lowerPath = normalizeRelativePath(basePath + suffix);
    if (lowerPath.isEmpty()) {
      continue;
    }

    const QString localPath = cacheDir() + subdir + lowerPath;
    if (file_exists(localPath) && !isExpired(localPath)) {
      return localPath;
    }
  }
  return {};
}

bool WebCache::isExpired(const QString &localPath) const
{
  const QFileInfo fileInfo(localPath);
  if (!fileInfo.exists()) {
    return true;
  }

  const int expiryHours = Options::getInstance().webcacheExpiryHours();
  if (expiryHours <= 0) {
    return false;
  }
  return QDateTime::currentDateTime()
      > fileInfo.lastModified().addSecs(expiryHours * 3600);
}


void WebCache::clearCache()
{
  QDir directory(cacheDir());
  if (directory.exists() && !directory.removeRecursively()) {
    qWarning() << "WebCache: Failed to clear cache directory";
  }
  m_failed_downloads.clear();
  ao_app->invalidate_lookup_cache();
}

qint64 WebCache::getCacheSize() const
{
  qint64 size = 0;
  QDirIterator iterator(cacheDir(), QDir::Files | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
  while (iterator.hasNext()) {
    size += iterator.nextFileInfo().size();
  }
  return size;
}
