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
  networkRequest.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
  networkRequest.setTransferTimeout(request.timeoutMs);

  QNetworkReply *reply = m_network->get(networkRequest);
  const quint64 transferId = ++m_nextTransferId;

  ActiveTransfer transfer;
  transfer.request = request;
  transfer.reply = reply;
  m_active.insert(transferId, transfer);

  connect(reply, &QNetworkReply::readyRead, this,
          [this, transferId] { onReadyRead(transferId); });
  connect(reply, &QNetworkReply::finished, this,
          [this, transferId] { onReplyFinished(transferId); });
}

void WebCacheWorker::cancel(quint64 attemptId)
{
  Q_ASSERT(thread() == QThread::currentThread());
  if (attemptId == 0) {
    return;
  }
  for (auto it = m_active.begin(); it != m_active.end(); ++it) {
    ActiveTransfer &transfer = it.value();
    if (transfer.request.attemptId != attemptId || transfer.cancelled) {
      continue;
    }
    transfer.cancelled = true;
    if (transfer.reply != nullptr) {
      transfer.reply->abort();
    }
  }
}

bool WebCacheWorker::ensureFileOpen(ActiveTransfer &transfer)
{
  if (transfer.file != nullptr) {
    return true;
  }
  if (transfer.writeFailed) {
    return false;
  }

  const QString localPath = transfer.request.localPath;
  const QDir directory = QFileInfo(localPath).absoluteDir();
  if (directory.exists()) {
    m_createdDirs.insert(directory.absolutePath());
  }
  else if (!m_createdDirs.contains(directory.absolutePath())) {
    if (!directory.mkpath(QStringLiteral("."))) {
      transfer.writeFailed = true;
      return false;
    }
    m_createdDirs.insert(directory.absolutePath());
  }

  QSaveFile *file = new QSaveFile(localPath);
  if (!file->open(QIODevice::WriteOnly)) {
    delete file;
    transfer.writeFailed = true;
    return false;
  }
  transfer.file = file;
  return true;
}

void WebCacheWorker::discardFile(ActiveTransfer &transfer)
{
  if (transfer.file == nullptr) {
    return;
  }
  transfer.file->cancelWriting();
  delete transfer.file;
  transfer.file = nullptr;
}

void WebCacheWorker::onReadyRead(quint64 transferId)
{
  auto it = m_active.find(transferId);
  if (it == m_active.end()) {
    return;
  }
  ActiveTransfer &transfer = it.value();
  if (transfer.request.kind != WebCacheRequest::Kind::Asset
      || transfer.reply == nullptr) {
    return;
  }
  const int status =
      transfer.reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (status != 200) {
    return;
  }
  if (!ensureFileOpen(transfer)) {
    return;
  }
  const QByteArray chunk = transfer.reply->readAll();
  if (!chunk.isEmpty()) {
    if (transfer.file->write(chunk) != chunk.size()) {
      transfer.writeFailed = true;
    }
    else if (!transfer.file->flush()) {
      transfer.writeFailed = true;
    }
  }
}

void WebCacheWorker::onReplyFinished(quint64 transferId)
{
  const auto it = m_active.find(transferId);
  if (it == m_active.end()) {
    return;
  }
  ActiveTransfer transfer = it.value();
  m_active.erase(it);

  QNetworkReply *reply = transfer.reply;
  WebCacheResult result;
  result.request = transfer.request;
  result.cancelled = transfer.cancelled;
  result.httpStatus =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  result.networkError = static_cast<int>(reply->error());
  result.errorString = reply->errorString();

  const bool responseOk = !result.cancelled
      && reply->error() == QNetworkReply::NoError && result.httpStatus == 200;

  if (transfer.request.kind != WebCacheRequest::Kind::Asset) {
    if (responseOk) {
      result.data = reply->readAll();
    }
  }
  else if (responseOk) {
    if (ensureFileOpen(transfer)) {
      const QByteArray remainder = reply->readAll();
      if (!remainder.isEmpty()
          && transfer.file->write(remainder) != remainder.size()) {
        transfer.writeFailed = true;
      }
    }
    if (transfer.writeFailed) {
      discardFile(transfer);
      result.fileError = QStringLiteral("Failed to write file: %1")
                             .arg(transfer.request.localPath);
    }
    else if (transfer.file == nullptr || !transfer.file->commit()) {
      discardFile(transfer);
      result.fileError = QStringLiteral("Failed to write file: %1")
                             .arg(transfer.request.localPath);
    }
    else {
      delete transfer.file;
      transfer.file = nullptr;
    }
  }
  else {
    discardFile(transfer);
  }

  reply->deleteLater();

  if (!result.fileError.isEmpty()) {
    qWarning() << "WebCache:" << result.fileError;
  }
  emit finished(result);
}
