#include "updatechecker.h"

#include "appinfo.h"
#include "buildinfo.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace {
constexpr int kRequestTimeoutMs = 10'000;

QUrl releasesApiUrl()
{
  return QUrl(QStringLiteral("%1/releases?per_page=100")
                  .arg(QLatin1String(AppInfo::kRepositoryUrl)));
}

QDateTime buildCommitTime()
{
  if (BuildInfo::kCommitEpoch <= 0) {
    return {};
  }
  return QDateTime::fromSecsSinceEpoch(BuildInfo::kCommitEpoch).toUTC();
}

QVector<AppRelease> parseReleases(const QByteArray &json)
{
  QVector<AppRelease> releases;
  QJsonParseError error;
  const QJsonDocument document = QJsonDocument::fromJson(json, &error);
  if (error.error != QJsonParseError::NoError || !document.isArray()) {
    return releases;
  }

  const QJsonArray array = document.array();
  for (const QJsonValue &value : array) {
    if (!value.isObject()) {
      continue;
    }
    const QJsonObject object = value.toObject();
    if (object.value(QStringLiteral("draft")).toBool()) {
      continue;
    }

    AppRelease release;
    release.tagName = object.value(QStringLiteral("tag_name")).toString();
    release.title = object.value(QStringLiteral("name")).toString();
    release.publishedAt = QDateTime::fromString(
        object.value(QStringLiteral("published_at")).toString(),
        Qt::ISODateWithMs);
    release.prerelease = object.value(QStringLiteral("prerelease")).toBool();
    if (release.tagName.isEmpty() || !release.publishedAt.isValid()) {
      continue;
    }
    releases.append(release);
  }

  std::stable_sort(releases.begin(), releases.end(),
                   [](const AppRelease &a, const AppRelease &b) {
                     return a.publishedAt > b.publishedAt;
                   });
  return releases;
}

bool describeContainsTag(const QString &describe, const QString &tag)
{
  if (describe == tag) {
    return true;
  }
  if (tag.isEmpty()) {
    return false;
  }
  const QString escapedTag = QRegularExpression::escape(tag);
  const QRegularExpression pattern(
      QStringLiteral("^%1-\\d+-g[0-9a-f]+(-dirty)?$").arg(escapedTag));
  return pattern.match(describe).hasMatch();
}

bool isNewerRelease(const QVector<AppRelease> &eligibleReleases)
{
  if (eligibleReleases.isEmpty()) {
    return false;
  }

  const AppRelease &latest = eligibleReleases.constFirst();
  const QString buildTag = QString::fromLatin1(BuildInfo::kTag);
  const QString buildDescribe = QString::fromLatin1(BuildInfo::kDescribe);

  if (buildTag == latest.tagName ||
      describeContainsTag(buildDescribe, latest.tagName)) {
    return false;
  }

  for (int i = 1; i < eligibleReleases.size(); ++i) {
    if (!buildTag.isEmpty() && eligibleReleases.at(i).tagName == buildTag) {
      return true;
    }
  }

  const QDateTime commitTime = buildCommitTime();
  return commitTime.isValid() && latest.publishedAt > commitTime;
}

} // namespace

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this))
{
}

UpdateChecker::~UpdateChecker()
{
  abortCurrentRequest();
}

void UpdateChecker::abortCurrentRequest()
{
  if (m_reply == nullptr) {
    return;
  }
  QNetworkReply *reply = m_reply;
  m_reply = nullptr;
  disconnect(reply, nullptr, this, nullptr);
  reply->abort();
  reply->deleteLater();
}

void UpdateChecker::check(bool includePrereleases)
{
  abortCurrentRequest();
  m_includePrereleases = includePrereleases;

  QNetworkRequest request(releasesApiUrl());
  request.setTransferTimeout(kRequestTimeoutMs);
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
  request.setRawHeader("User-Agent", "KFO-Client-UpdateChecker");

  m_reply = m_network->get(request);
  connect(m_reply, &QNetworkReply::finished, this,
          &UpdateChecker::handleFinished);
}

void UpdateChecker::finishWithResult(Result result, const AppRelease &release)
{
  emit finished(result, release);
}

void UpdateChecker::handleFinished()
{
  QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
  if (reply == nullptr || reply != m_reply) {
    return;
  }
  m_reply = nullptr;

  const QByteArray body = reply->readAll();
  const int httpStatus =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QNetworkReply::NetworkError networkError = reply->error();
  const QString errorString = reply->errorString();
  reply->deleteLater();

  if (networkError != QNetworkReply::NoError || httpStatus != 200) {
    qWarning().noquote() << "Update check failed:" << errorString
                         << "HTTP status:" << httpStatus;
    finishWithResult(Result::Failed);
    return;
  }

  QVector<AppRelease> eligibleReleases;
  for (const AppRelease &release : parseReleases(body)) {
    if (m_includePrereleases || !release.prerelease) {
      eligibleReleases.append(release);
    }
  }

  if (eligibleReleases.isEmpty()) {
    finishWithResult(Result::UpToDate);
    return;
  }

  if (isNewerRelease(eligibleReleases)) {
    finishWithResult(Result::UpdateAvailable, eligibleReleases.constFirst());
  } else {
    finishWithResult(Result::UpToDate);
  }
}
