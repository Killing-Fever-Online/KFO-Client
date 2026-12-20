#include "webcache.h"

#include "aoapplication.h"
#include "file_functions.h"
#include "options.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>

#include <limits>

namespace {
constexpr quint64 independentGeneration = (std::numeric_limits<quint64>::max)();
const auto localPathAttribute =
    static_cast<QNetworkRequest::Attribute>(QNetworkRequest::User);
const auto relativePathAttribute =
    static_cast<QNetworkRequest::Attribute>(QNetworkRequest::User + 1);
const auto generationAttribute =
    static_cast<QNetworkRequest::Attribute>(QNetworkRequest::User + 2);
const auto directoryLimitAttribute =
    static_cast<QNetworkRequest::Attribute>(QNetworkRequest::User + 3);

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
    , m_network_manager(new QNetworkAccessManager(this))
    , m_directory_manager(new QNetworkAccessManager(this))
    , m_extensions_manager(new QNetworkAccessManager(this))
{
  connect(m_network_manager, &QNetworkAccessManager::finished,
          this, &WebCache::onDownloadFinished);
  connect(m_directory_manager, &QNetworkAccessManager::finished,
          this, &WebCache::onDirectoryFinished);
  qDebug() << "WebCache: Cache directory" << cacheDir();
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
  for (const QString &path : m_pending_downloads)
  {
    if (excludedPrefix.isEmpty() || !path.startsWith(excludedPrefix))
    {
      ++count;
    }
  }
  return count;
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

  QNetworkRequest request{url};
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setAttribute(generationAttribute, m_generation);

  qDebug() << "WebCache: Fetching extensions from" << url;
  QNetworkReply *reply = m_extensions_manager->get(request);
  connect(reply, &QNetworkReply::finished, this,
          [this, reply] { onExtensionsFinished(reply); });
  QTimer::singleShot(5000, reply, [reply] {
    if (reply->isRunning()) {
      reply->abort();
    }
  });
  return true;
}

void WebCache::onExtensionsFinished(QNetworkReply *reply)
{
  if (reply->request().attribute(generationAttribute).toULongLong()
      != m_generation) {
    reply->deleteLater();
    return;
  }

  const auto fail = [this, reply] {
    m_formats.clearManifest();
    emit extensionsFailed();
    reply->deleteLater();
  };

  if (reply->error() != QNetworkReply::NoError) {
    qDebug() << "WebCache: extensions.json failed:" << reply->errorString();
    fail();
    return;
  }
  if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
    qDebug() << "WebCache: extensions.json returned status"
             << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    fail();
    return;
  }
  if (!m_formats.loadManifest(reply->readAll())) {
    qWarning() << "WebCache: Invalid extensions.json";
    fail();
    return;
  }

  emit extensionsLoaded();
  reply->deleteLater();
}

QString WebCache::requestAsset(AssetClass assetClass, const QString &relativePath)
{
  if (!remoteAssetsActive()) {
    return {};
  }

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

  QNetworkRequest request{url};
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setAttribute(relativePathAttribute, basePath);
  request.setAttribute(generationAttribute, m_generation);
  request.setAttribute(directoryLimitAttribute, maxFiles);

  m_pending_directories.insert(basePath);
  qDebug() << "WebCache: Fetching directory" << remoteUrl;
  QNetworkReply *reply = m_directory_manager->get(request);
  QTimer::singleShot(10000, reply, [reply] {
    if (reply->isRunning()) {
      reply->abort();
    }
  });
  return true;
}

void WebCache::onDirectoryFinished(QNetworkReply *reply)
{
  if (reply->request().attribute(generationAttribute).toULongLong()
      != m_generation) {
    reply->deleteLater();
    return;
  }

  const QString relativePath =
      reply->request().attribute(relativePathAttribute).toString();
  m_pending_directories.remove(relativePath);

  const auto fail = [this, reply, relativePath] {
    emit directoryDownloadFailed(relativePath);
    reply->deleteLater();
  };

  if (reply->error() != QNetworkReply::NoError) {
    qDebug() << "WebCache: Directory failed for" << reply->url()
             << reply->errorString();
    fail();
    return;
  }
  if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
    qDebug() << "WebCache: Directory returned status"
             << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
             << "for" << reply->url();
    fail();
    return;
  }

  const QString html = QString::fromUtf8(reply->readAll());
  const QRegularExpression expression(
      "<a\\s+[^>]*href\\s*=\\s*[\"']([^\"']+)[\"']",
      QRegularExpression::CaseInsensitiveOption);
  QRegularExpressionMatchIterator matches = expression.globalMatch(html);
  const int maxFiles =
      reply->request().attribute(directoryLimitAttribute).toInt();
  QStringList files;
  QSet<QString> seen;
  while (matches.hasNext() && (maxFiles <= 0 || files.size() < maxFiles)) {
    const QRegularExpressionMatch match = matches.next();
    QString filename =
        QUrl::fromPercentEncoding(match.captured(1).toUtf8()).trimmed();
    filename.replace("&amp;", "&", Qt::CaseInsensitive);
    if (filename.isEmpty() || filename.size() > 1024 || filename == "."
        || filename == ".." || filename.contains('/')
        || filename.contains('\\') || filename.contains('?')
        || filename.contains('#') || filename.contains("://")) {
      continue;
    }

    const QString key = filename.toLower();
    if (!seen.contains(key)) {
      seen.insert(key);
      files.append(filename);
    }
  }

  qDebug() << "WebCache: Directory" << relativePath << "contains"
           << files.size() << "files";
  emit directoryDownloaded(relativePath, files);
  reply->deleteLater();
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

  const QUrl url(remoteUrl);
  const QString key = url.toString();
  const QString localPath = urlCachePath(key);
  if (localPath.isEmpty() || m_failed_downloads.contains(key)) {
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
    if (lowerPath.isEmpty() || m_failed_downloads.contains(lowerPath)) {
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
      || m_failed_downloads.contains(lowerPath)) {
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
  QNetworkRequest request{QUrl(remoteUrl)};
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setAttribute(localPathAttribute, localPath);
  request.setAttribute(relativePathAttribute, relativePath);
  request.setAttribute(generationAttribute, generation);

  m_pending_downloads.insert(relativePath);
  qDebug() << "WebCache: Downloading" << remoteUrl;
  m_network_manager->get(request);
}

void WebCache::onDownloadFinished(QNetworkReply *reply)
{
  const quint64 generation =
      reply->request().attribute(generationAttribute).toULongLong();
  if (generation != m_generation && generation != independentGeneration) {
    reply->deleteLater();
    return;
  }

  const QString localPath = reply->request().attribute(localPathAttribute).toString();
  const QString relativePath =
      reply->request().attribute(relativePathAttribute).toString();
  m_pending_downloads.remove(relativePath);

  const auto fail = [this, reply, &relativePath] {
    m_failed_downloads.insert(relativePath);
    emit downloadFailed(relativePath);
    reply->deleteLater();
  };

  if (reply->error() != QNetworkReply::NoError) {
    qDebug() << "WebCache: Download failed for" << reply->url()
             << reply->errorString();
    fail();
    return;
  }
  if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
    qDebug() << "WebCache: Download returned status"
             << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
             << "for" << reply->url();
    fail();
    return;
  }

  QDir directory = QFileInfo(localPath).absoluteDir();
  if (!directory.exists() && !directory.mkpath(".")) {
    qWarning() << "WebCache: Failed to create directory" << directory.absolutePath();
    fail();
    return;
  }

  QSaveFile file(localPath);
  if (!file.open(QIODevice::WriteOnly)) {
    qWarning() << "WebCache: Failed to open file for writing:" << localPath;
    fail();
    return;
  }

  const QByteArray data = reply->readAll();
  if (file.write(data) != data.size() || !file.commit()) {
    qWarning() << "WebCache: Failed to write file:" << localPath;
    fail();
    return;
  }

  qDebug() << "WebCache: Cached" << localPath;
  emit fileDownloaded(relativePath);
  reply->deleteLater();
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
