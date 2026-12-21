#include "webcache.h"

#include "assetpath.h"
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
constexpr int maxConcurrentTransfers = 24;

QString withTrailingSlash(QString path)
{
  if (!path.endsWith('/')) {
    path += '/';
  }
  return path;
}
} // namespace

WebCache::WebCache(const QString &cacheRoot, QObject *parent)
    : QObject(parent)
    , m_cacheRoot(withTrailingSlash(QDir::cleanPath(QDir(cacheRoot).absolutePath())))
    , m_network_thread(new QThread(this))
    , m_directory_thread(new QThread(this))
    , m_extensions_thread(new QThread(this))
    , m_network_worker(new WebCacheWorker)
    , m_directory_worker(new WebCacheWorker)
    , m_extensions_worker(new WebCacheWorker)
    , m_scheduler(maxConcurrentTransfers)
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

void WebCache::setRemoteBase(const QString &assetUrl)
{
  m_remoteBase = assetUrl;
  m_cacheSubdir.clear();

  const QUrl url(assetUrl);
  if (!url.isValid() || url.host().isEmpty()
      || (url.scheme() != "http" && url.scheme() != "https")
      || url.path().split('/').contains("..")) {
    return;
  }
  m_cacheSubdir = withTrailingSlash(url.host() + url.path());
}

bool WebCache::remoteAssetsActive() const
{
  return Options::getInstance().webcacheEnabled() && !m_remoteBase.isEmpty()
      && !m_cacheSubdir.isEmpty();
}

int WebCache::pendingDownloads(const QString &excludedPrefix) const
{
  return m_scheduler.pendingCount(excludedPrefix);
}

void WebCache::pumpTransfers()
{
  while (m_scheduler.hasCapacity()) {
    const WebCacheRequest next = m_scheduler.takeNextReady();
    if (next.attemptId == 0) {
      break;
    }
    dispatch(m_network_worker, next);
  }
}

void WebCache::cancelTransferAttempt(const WebCacheRequest &request)
{
  if (request.attemptId == 0) {
    return;
  }
  WebCacheWorker *worker = m_network_worker;
  const quint64 attemptId = request.attemptId;
  QMetaObject::invokeMethod(
      worker, [worker, attemptId] { worker->cancel(attemptId); },
      Qt::QueuedConnection);
}

void WebCache::cancelTransfersForOldGeneration()
{
  const QList<DownloadScheduler::RemovedTransfer> removed =
      m_scheduler.removeTransfers([](const WebCacheRequest &request) {
        return request.generation != independentGeneration;
      });
  for (const DownloadScheduler::RemovedTransfer &entry : removed) {
    if (entry.wasInFlight) {
      cancelTransferAttempt(entry.request);
    }
  }
}

AssetTicket WebCache::submit(const WebCacheRequest &request,
                             FetchPriority priority)
{
  m_failed_downloads.remove(request.relativePath);
  const DownloadScheduler::SubscribeResult result =
      m_scheduler.subscribe(request, priority);

  AssetTicket ticket;
  ticket.state = AssetAvailability::Pending;
  ticket.relativePath = request.relativePath;
  ticket.subscription = result.subscriptionId;
  pumpTransfers();
  return ticket;
}

void WebCache::release(const AssetTicket &ticket)
{
  if (ticket.subscription == 0 || ticket.relativePath.isEmpty()) {
    return;
  }
  const DownloadScheduler::ReleaseResult result =
      m_scheduler.release(ticket.relativePath, ticket.subscription);
  if (result.action == DownloadScheduler::ReleaseResult::Action::AbortRequested) {
    cancelTransferAttempt(result.request);
  }
  pumpTransfers();
}

void WebCache::onWorkerFinished(const WebCacheResult &result)
{
  switch (result.request.kind) {
  case WebCacheRequest::Kind::Asset:
    onAssetFinished(result);
    break;
  case WebCacheRequest::Kind::Directory:
    onDirectoryFinished(result);
    break;
  case WebCacheRequest::Kind::Extensions:
    onExtensionsFinished(result);
    break;
  }
}

void WebCache::onAssetFinished(const WebCacheResult &result)
{
  const QString relativePath = result.request.relativePath;
  const quint64 attemptId = result.request.attemptId;

  if (result.cancelled) {
    m_scheduler.completeAttempt(attemptId);
    pumpTransfers();
    return;
  }

  const bool isUrlTransfer = relativePath.contains("://");
  if (!isUrlTransfer && result.request.generation != m_generation
      && result.request.generation != independentGeneration) {
    m_scheduler.completeAttempt(attemptId);
    pumpTransfers();
    return;
  }

  if (result.succeeded()) {
    m_scheduler.completeAttempt(attemptId);
    m_failed_downloads.remove(relativePath);
    emit fileDownloaded(relativePath);
    pumpTransfers();
    return;
  }

  const bool tracked = m_scheduler.isTracked(attemptId);
  const WebCacheRetryDecision decision = WebCacheRetryPolicy::decide(
      result.request.attempt, result.httpStatus, result.networkError,
      !result.fileError.isEmpty());

  if (tracked && decision.retry && m_scheduler.beginRetryWait(attemptId)) {
    const quint64 failedAttemptId = attemptId;
    QTimer::singleShot(decision.retryDelayMs, this,
                       [this, relativePath, failedAttemptId] {
      const WebCacheRequest ready =
          m_scheduler.makeReady(relativePath, failedAttemptId);
      if (ready.attemptId == 0) {
        return;
      }
      pumpTransfers();
    });
    pumpTransfers();
    return;
  }

  m_scheduler.completeAttempt(attemptId);
  if (!tracked) {
    pumpTransfers();
    return;
  }

  m_failed_downloads.insert(
      relativePath,
      QDateTime::currentDateTimeUtc().addMSecs(decision.failureCacheMs));
  qWarning() << "WebCache: Download failed for" << result.request.url
             << result.errorString << result.fileError
             << "status" << result.httpStatus;
  emit downloadFailed(relativePath);
  pumpTransfers();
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
        retry.attemptId = ++m_extensions_attempt_id;
        dispatch(m_extensions_worker, retry);
      });
      return;
    }

    qWarning() << "WebCache: extensions.json failed:" << result.errorString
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

QString WebCache::localPathFor(const QString &relativePath) const
{
  return m_cacheRoot + m_cacheSubdir + relativePath;
}

QString WebCache::remoteUrlFor(const QString &relativePath) const
{
  return withTrailingSlash(m_remoteBase) + AssetPath::encodeUrlPath(relativePath);
}

bool WebCache::fetchExtensions()
{
  if (m_remoteBase.isEmpty() || m_cacheSubdir.isEmpty()) {
    return false;
  }
  const QUrl url(withTrailingSlash(m_remoteBase) + "extensions.json");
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
  cancelTransfersForOldGeneration();
  m_failed_downloads.clear();
  m_pending_directories.clear();
  if (!remoteAssetsActive()) {
    m_formats.clearManifest();
    return false;
  }
  m_formats.beginFetch();

  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Extensions;
  request.url = url;
  request.relativePath = urlString;
  request.generation = m_generation;
  request.attemptId = ++m_extensions_attempt_id;
  request.timeoutMs = transferTimeoutMs;
  m_extensions_attempt_id = request.attemptId;

  dispatch(m_extensions_worker, request);
  return true;
}

AssetTicket WebCache::requestAsset(AssetClass assetClass,
                                   const QString &relativePath,
                                   FetchPriority priority)
{
  if (!remoteAssetsActive()) {
    return {};
  }
  expireFailures();

  const QString basePath = AssetPath::normalizeRelative(relativePath);
  if (basePath.isEmpty()) {
    return {};
  }

  const QStringList candidates = m_formats.candidates(basePath, assetClass);
  for (const QString &candidate : candidates) {
    const QString lowerPath = AssetPath::normalizeRelative(candidate);
    if (lowerPath.isEmpty() || isCoolingDown(lowerPath)) {
      continue;
    }
    const QString localPath = localPathFor(lowerPath);
    if (file_exists(localPath) && !isExpired(localPath)) {
      return {AssetAvailability::Cached, lowerPath, 0};
    }

    WebCacheRequest request;
    request.kind = WebCacheRequest::Kind::Asset;
    request.url = QUrl(remoteUrlFor(lowerPath));
    request.localPath = localPath;
    request.relativePath = lowerPath;
    request.generation = m_generation;
    request.timeoutMs = transferTimeoutMs;
    return submit(request, priority);
  }
  return {};
}

AssetTicket WebCache::requestExact(const QString &relativePath,
                                   FetchPriority priority)
{
  if (!remoteAssetsActive()) {
    return {};
  }
  expireFailures();

  const QString lowerPath = AssetPath::normalizeRelative(relativePath);
  if (lowerPath.isEmpty() || isCoolingDown(lowerPath)) {
    return {};
  }

  const QString localPath = localPathFor(lowerPath);
  if (file_exists(localPath) && !isExpired(localPath)) {
    return {AssetAvailability::Cached, lowerPath, 0};
  }

  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Asset;
  request.url = QUrl(remoteUrlFor(lowerPath));
  request.localPath = localPath;
  request.relativePath = lowerPath;
  request.generation = m_generation;
  request.timeoutMs = transferTimeoutMs;
  return submit(request, priority);
}

bool WebCache::requestDirectory(const QString &relativePath, int maxFiles)
{
  const QString basePath = AssetPath::normalizeRelative(relativePath);
  if (!remoteAssetsActive() || basePath.isEmpty() || m_cacheSubdir.isEmpty()) {
    return false;
  }
  if (m_pending_directories.contains(basePath)) {
    return true;
  }

  const QString remoteUrl =
      withTrailingSlash(m_remoteBase) + AssetPath::encodeUrlPath(basePath) + "/";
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
  request.attemptId = ++m_next_directory_attempt_id;
  request.directoryLimit = maxFiles;
  request.timeoutMs = transferTimeoutMs;
  m_pending_directories.insert(basePath, request.attemptId);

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
        retry.attemptId = ++m_next_directory_attempt_id;
        it.value() = retry.attemptId;
        dispatch(m_directory_worker, retry);
      });
      return;
    }

    m_pending_directories.remove(relativePath);
    qWarning() << "WebCache: Directory failed for" << result.request.url
               << result.errorString << "status" << result.httpStatus;
    emit directoryDownloadFailed(relativePath);
    return;
  }

  m_pending_directories.remove(relativePath);
  const QString html = QString::fromUtf8(result.data);
  const DirectoryListing::Result listing =
      DirectoryListing::parse(html, result.request.directoryLimit);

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
  return m_cacheRoot + "urls/" + hash + "-" + fileName;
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

AssetTicket WebCache::requestUrl(const QString &remoteUrl,
                                 FetchPriority priority)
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
    return {AssetAvailability::Cached, key, 0};
  }

  WebCacheRequest request;
  request.kind = WebCacheRequest::Kind::Asset;
  request.url = url;
  request.localPath = localPath;
  request.relativePath = key;
  request.generation = independentGeneration;
  request.timeoutMs = transferTimeoutMs;
  return submit(request, priority);
}

QString WebCache::cachedPath(const QString &relativePath,
                             const QStringList &suffixes) const
{
  if (!remoteAssetsActive()) {
    return {};
  }

  const QString basePath = AssetPath::normalizeRelative(relativePath);
  if (basePath.isEmpty() || m_cacheSubdir.isEmpty()) {
    return {};
  }

  const QStringList effectiveSuffixes =
      suffixes.isEmpty() ? QStringList{QString()} : suffixes;
  for (const QString &suffix : effectiveSuffixes) {
    const QString lowerPath = AssetPath::normalizeRelative(basePath + suffix);
    if (lowerPath.isEmpty()) {
      continue;
    }
    const QString localPath = localPathFor(lowerPath);
    if (file_exists(localPath) && !isExpired(localPath)) {
      return localPath;
    }
  }
  return {};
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
  const QDateTime expiresAt =
      fileInfo.lastModified().addSecs(expiryHours * 3600);
  return QDateTime::currentDateTimeUtc() > expiresAt.toUTC();
}

void WebCache::clearCache()
{
  // Drop pending work before removing the directory so aborted replies cannot
  // recreate files inside it.
  const QList<DownloadScheduler::RemovedTransfer> removed =
      m_scheduler.removeAllTransfers();
  for (const DownloadScheduler::RemovedTransfer &entry : removed) {
    if (entry.wasInFlight) {
      cancelTransferAttempt(entry.request);
    }
  }
  QDir directory(m_cacheRoot);
  if (directory.exists() && !directory.removeRecursively()) {
    qWarning() << "WebCache: Failed to clear cache directory";
  }
  m_failed_downloads.clear();
  emit cacheCleared();
}

qint64 WebCache::getCacheSize() const
{
  qint64 size = 0;
  QDirIterator iterator(m_cacheRoot, QDir::Files | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
  while (iterator.hasNext()) {
    size += iterator.nextFileInfo().size();
  }
  return size;
}
