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
  bool cancelled = false;

  bool succeeded() const
  {
    return httpStatus == 200 && networkError == 0 && fileError.isEmpty()
        && !cancelled;
  }
};

Q_DECLARE_METATYPE(WebCacheRequest)
Q_DECLARE_METATYPE(WebCacheResult)

class QSaveFile;

class WebCacheWorker : public QObject
{
  Q_OBJECT

public:
  explicit WebCacheWorker(QObject *parent = nullptr);

public slots:
  void start(const WebCacheRequest &request);
  // Aborts the active transfer carrying this attemptId, discarding any
  // partially written file. The reply still reports a cancelled result.
  void cancel(quint64 attemptId);

signals:
  void finished(const WebCacheResult &result);

private slots:
  void onSslErrors(QNetworkReply *reply, const QList<QSslError> &errors);

private:
  struct ActiveTransfer
  {
    WebCacheRequest request;
    QNetworkReply *reply = nullptr;
    QSaveFile *file = nullptr;
    bool cancelled = false;
    bool writeFailed = false;
  };

  void onReadyRead(quint64 transferId);
  void onReplyFinished(quint64 transferId);
  bool ensureFileOpen(ActiveTransfer &transfer);
  void discardFile(ActiveTransfer &transfer);

  QNetworkAccessManager *m_network;
  QHash<quint64, ActiveTransfer> m_active;
  QSet<QString> m_createdDirs;
  quint64 m_nextTransferId = 0;
};

#endif // WEBCACHEWORKER_H
