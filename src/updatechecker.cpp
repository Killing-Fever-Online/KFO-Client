#include "updatechecker.h"

#include "appinfo.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <optional>

namespace {
constexpr int kRequestTimeoutMs = 10'000;

std::optional<QVector<AppRelease>> parseReleases(const QByteArray &json)
{
  QJsonParseError error;
  const QJsonDocument document = QJsonDocument::fromJson(json, &error);
  if (error.error != QJsonParseError::NoError || !document.isArray()) {
    return std::nullopt;
  }

  QVector<AppRelease> releases;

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

// Builds made from a release GitHub flags as prerelease follow prereleases;
// every other build only hears about full releases.
bool isPrereleaseBuild(const QVector<AppRelease> &releases,
                       const BuildIdentity &build)
{
  for (const AppRelease &release : releases) {
    if (!build.tag.isEmpty() && release.tagName == build.tag) {
      return release.prerelease;
    }
  }
  return false;
}

bool isNewerRelease(const QVector<AppRelease> &releases,
                    const BuildIdentity &build)
{
  if (releases.isEmpty()) {
    return false;
  }

  const AppRelease &latest = releases.constFirst();

  if (build.tag == latest.tagName ||
      describeContainsTag(build.describe, latest.tagName)) {
    return false;
  }

  for (int i = 1; i < releases.size(); ++i) {
    if (!build.tag.isEmpty() && releases.at(i).tagName == build.tag) {
      return true;
    }
  }

  return build.commitTime.isValid() && latest.publishedAt > build.commitTime;
}

std::optional<AppRelease> selectNewerRelease(const QVector<AppRelease> &releases,
                                             const BuildIdentity &build)
{
  const bool includePrereleases = isPrereleaseBuild(releases, build);
  QVector<AppRelease> eligibleReleases;
  for (const AppRelease &release : releases) {
    if (includePrereleases || !release.prerelease) {
      eligibleReleases.append(release);
    }
  }

  if (!isNewerRelease(eligibleReleases, build)) {
    return std::nullopt;
  }
  return eligibleReleases.constFirst();
}

} // namespace

QUrl updateReleasesUrl()
{
  return QUrl(QStringLiteral("%1/releases?per_page=100")
                  .arg(QLatin1String(AppInfo::kApiRepositoryUrl)));
}

UpdateChecker::UpdateChecker(const QUrl &feedUrl, const BuildIdentity &build,
                             QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)),
      m_feedUrl(feedUrl), m_build(build)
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

void UpdateChecker::check()
{
  abortCurrentRequest();

  QNetworkRequest request(m_feedUrl);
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

  const std::optional<QVector<AppRelease>> releases = parseReleases(body);
  if (!releases.has_value()) {
    qWarning().noquote() << "Update check failed: unexpected response from"
                         << m_feedUrl.toString();
    finishWithResult(Result::Failed);
    return;
  }

  const std::optional<AppRelease> update =
      selectNewerRelease(*releases, m_build);
  if (update.has_value()) {
    finishWithResult(Result::UpdateAvailable, *update);
  } else {
    finishWithResult(Result::UpToDate);
  }
}
