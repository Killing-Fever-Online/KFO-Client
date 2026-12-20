#include "webcacheworker.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QThread>

WebCacheWorker::WebCacheWorker(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
  connect(m_network, &QNetworkAccessManager::sslErrors,
          this, &WebCacheWorker::onSslErrors);
}

void WebCacheWorker::onSslErrors(QNetworkReply *reply,
                                 const QList<QSslError> &errors)
{
  Q_UNUSED(reply);
  for (const QSslError &error : errors) {
    qWarning() << "WebCache: SSL error:" << error.errorString();
  }
}

void WebCacheWorker::start(const WebCacheRequest &request)
{
  Q_ASSERT(thread() == QThread::currentThread());

  QNetworkRequest networkRequest = QNetworkRequest(request.url);
  networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                              QNetworkRequest::NoLessSafeRedirectPolicy);
  networkRequest.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                              QNetworkRequest::AlwaysNetwork);
  networkRequest.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
  networkRequest.setTransferTimeout(request.timeoutMs);

  QNetworkReply *reply = m_network->get(networkRequest);
  connect(reply, &QNetworkReply::finished, this, [this, reply, request] {
    WebCacheResult result;
    result.request = request;
    result.httpStatus =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    result.networkError = static_cast<int>(reply->error());
    result.errorString = reply->errorString();

    const bool responseOk = reply->error() == QNetworkReply::NoError
        && result.httpStatus == 200;
    const QByteArray data = responseOk ? reply->readAll() : QByteArray();
    reply->deleteLater();

    if (responseOk) {
      if (request.kind != WebCacheRequest::Kind::Asset) {
        result.data = data;
      }
      else {
        QDir directory = QFileInfo(request.localPath).absoluteDir();
        if (!directory.exists() && !directory.mkpath(QStringLiteral("."))) {
          result.fileError = QStringLiteral("Failed to create directory: %1")
                                 .arg(directory.absolutePath());
        }
        else {
          QSaveFile file(request.localPath);
          if (!file.open(QIODevice::WriteOnly)) {
            result.fileError = QStringLiteral("Failed to open file: %1")
                                   .arg(request.localPath);
          }
          else if (file.write(data) != data.size() || !file.commit()) {
            result.fileError = QStringLiteral("Failed to write file: %1")
                                   .arg(request.localPath);
          }
        }
      }
    }

    if (!result.fileError.isEmpty()) {
      qWarning() << "WebCache:" << result.fileError;
    }
    emit finished(result);
  });
}
