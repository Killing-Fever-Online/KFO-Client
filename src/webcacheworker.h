#ifndef WEBCACHEWORKER_H
#define WEBCACHEWORKER_H

#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QSslError>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

struct WebCacheRequest
{
  enum class Kind { Asset, Directory, Extensions };

  Kind kind = Kind::Asset;
  QUrl url;
  QString localPath;
  QString relativePath;
  quint64 generation = 0;
  quint64 attemptId = 0;
  int attempt = 1;
  int directoryLimit = 256;
  int timeoutMs = 60000;
};

struct WebCacheResult
{
  WebCacheRequest request;
  QByteArray data;
  int httpStatus = 0;
  int networkError = 0;
  QString errorString;
  QString fileError;

  bool succeeded() const
  {
    return httpStatus == 200 && networkError == 0 && fileError.isEmpty();
  }
};

Q_DECLARE_METATYPE(WebCacheRequest)
Q_DECLARE_METATYPE(WebCacheResult)

class WebCacheWorker : public QObject
{
  Q_OBJECT

public:
  explicit WebCacheWorker(QObject *parent = nullptr);

public slots:
  void start(const WebCacheRequest &request);

signals:
  void finished(const WebCacheResult &result);

private slots:
  void onSslErrors(QNetworkReply *reply, const QList<QSslError> &errors);

private:
  QNetworkAccessManager *m_network;
};

#endif // WEBCACHEWORKER_H
