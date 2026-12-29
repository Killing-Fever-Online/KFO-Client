#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;

struct AppRelease {
  QString tagName;
  QString title;
  QDateTime publishedAt;
  bool prerelease = false;
};

// Identity of the running build; releases newer than it are offered.
struct BuildIdentity {
  QString tag;
  QString describe;
  QDateTime commitTime;
};

// GitHub REST feed listing the published releases of the client repository.
QUrl updateReleasesUrl();

class UpdateChecker : public QObject {
  Q_OBJECT

public:
  enum class Result {
    UpToDate,
    UpdateAvailable,
    Failed,
  };

  UpdateChecker(const QUrl &feedUrl, const BuildIdentity &build,
                QObject *parent = nullptr);
  ~UpdateChecker() override;

  // A new call supersedes any request still in flight.
  void check();

signals:
  void finished(UpdateChecker::Result result, const AppRelease &release);

private:
  QNetworkAccessManager *m_network;
  QNetworkReply *m_reply = nullptr;
  QUrl m_feedUrl;
  BuildIdentity m_build;

  void abortCurrentRequest();
  void handleFinished();
  void finishWithResult(Result result, const AppRelease &release = {});
};

#endif // UPDATECHECKER_H
