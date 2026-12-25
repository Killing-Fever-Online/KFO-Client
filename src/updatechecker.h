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

class UpdateChecker : public QObject {
  Q_OBJECT

public:
  enum class Result {
    UpToDate,
    UpdateAvailable,
    Failed,
  };

  explicit UpdateChecker(QObject *parent = nullptr);
  ~UpdateChecker() override;

  // A new call supersedes any request still in flight.
  void check(bool includePrereleases);
  bool isChecking() const { return m_reply != nullptr; }

signals:
  void finished(UpdateChecker::Result result, const AppRelease &release);

private:
  QNetworkAccessManager *m_network;
  QNetworkReply *m_reply = nullptr;
  bool m_includePrereleases = false;

  void abortCurrentRequest();
  void handleFinished();
  void finishWithResult(Result result, const AppRelease &release = {});
};

#endif // UPDATECHECKER_H
