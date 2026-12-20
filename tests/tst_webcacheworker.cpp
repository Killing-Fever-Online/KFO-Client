#include "webcacheworker.h"

#include <QFile>
#include <QHostAddress>
#include <QMetaObject>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QtTest>

#include <algorithm>
#include <memory>

class TestHttpServer
{
public:
  TestHttpServer()
  {
    QObject::connect(&m_server, &QTcpServer::newConnection, [this] {
      while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        socket->setParent(&m_server);
        QObject::connect(socket, &QTcpSocket::readyRead,
                         [this, socket] { readRequest(socket); });
        QObject::connect(socket, &QTcpSocket::disconnected,
                         socket, &QObject::deleteLater);
      }
    });
  }

  bool listen() { return m_server.listen(QHostAddress::LocalHost, 0); }

  void respond(const QString &path, int status, const QByteArray &body,
               int delayMs = 0)
  {
    m_statuses.insert(path, status);
    m_bodies.insert(path, body);
    m_delays.insert(path, delayMs);
  }

  QUrl url(const QString &path) const
  {
    return QUrl(QStringLiteral("http://127.0.0.1:%1%2")
                    .arg(m_server.serverPort())
                    .arg(path));
  }

  int maxActiveRequests() const { return m_maxActive; }

private:
  void readRequest(QTcpSocket *socket)
  {
    QByteArray &buffer = m_buffers[socket];
    buffer.append(socket->readAll());
    if (!buffer.contains("\r\n\r\n") || m_answered.contains(socket)) {
      return;
    }
    m_answered.insert(socket);

    const QByteArray requestLine = buffer.left(buffer.indexOf("\r\n"));
    const QList<QByteArray> parts = requestLine.split(' ');
    const QString path = parts.size() > 1
        ? QString::fromUtf8(parts.at(1))
        : QStringLiteral("/");
    const int status = m_statuses.value(path, 200);
    const QByteArray body = m_bodies.value(path, QByteArrayLiteral("ok"));
    const int delayMs = m_delays.value(path, 0);

    ++m_active;
    m_maxActive = (std::max)(m_maxActive, m_active);
    QTimer::singleShot(delayMs, socket, [this, socket, status, body] {
      --m_active;
      const QByteArray reason = status == 200 ? QByteArrayLiteral("OK")
                               : status == 404 ? QByteArrayLiteral("Not Found")
                                               : QByteArrayLiteral("Error");
      QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + " "
          + reason + "\r\nContent-Length: " + QByteArray::number(body.size())
          + "\r\nConnection: close\r\n\r\n" + body;
      socket->write(response);
      socket->disconnectFromHost();
    });
  }

  QTcpServer m_server;
  QHash<QTcpSocket *, QByteArray> m_buffers;
  QSet<QTcpSocket *> m_answered;
  QHash<QString, int> m_statuses;
  QHash<QString, QByteArray> m_bodies;
  QHash<QString, int> m_delays;
  int m_active = 0;
  int m_maxActive = 0;
};

class TestWebCacheWorker : public QObject
{
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();
  void assetDownloadRunsOnWorkerThread();
  void slowResponseIsNotFailedEarly();
  void timeoutIsReported();
  void http404DoesNotCreateFile();
  void directoryResponseReturnsData();
  void requestsRunConcurrently();

private:
  WebCacheRequest requestFor(const QString &path, const QString &localPath = {});
  bool startRequest(const WebCacheRequest &request);

  std::unique_ptr<TestHttpServer> m_server;
  QThread m_thread;
  WebCacheWorker *m_worker = nullptr;
  QTemporaryDir m_temp;
  QList<WebCacheResult> m_results;
};

void TestWebCacheWorker::initTestCase()
{
  qRegisterMetaType<WebCacheRequest>("WebCacheRequest");
  qRegisterMetaType<WebCacheResult>("WebCacheResult");
}

void TestWebCacheWorker::init()
{
  QVERIFY(m_temp.isValid());
  m_server = std::make_unique<TestHttpServer>();
  QVERIFY(m_server->listen());
  m_worker = new WebCacheWorker;
  m_worker->moveToThread(&m_thread);
  QObject::connect(&m_thread, &QThread::finished,
                   m_worker, &QObject::deleteLater);
  QObject::connect(m_worker, &WebCacheWorker::finished, this,
                   [this](const WebCacheResult &result) {
                     m_results.append(result);
                   });
  m_thread.start();
}

void TestWebCacheWorker::cleanup()
{
  m_thread.quit();
  QVERIFY(m_thread.wait(5000));
  m_worker = nullptr;
  m_results.clear();
  m_server.reset();
}

WebCacheRequest TestWebCacheWorker::requestFor(const QString &path,
                                                const QString &localPath)
{
  WebCacheRequest request;
  request.url = m_server->url(path);
  request.localPath = localPath;
  request.relativePath = path.mid(1);
  request.timeoutMs = 1000;
  return request;
}

bool TestWebCacheWorker::startRequest(const WebCacheRequest &request)
{
  WebCacheWorker *worker = m_worker;
  return QMetaObject::invokeMethod(
      worker, [worker, request] { worker->start(request); },
      Qt::QueuedConnection);
}

void TestWebCacheWorker::assetDownloadRunsOnWorkerThread()
{
  m_server->respond(QStringLiteral("/asset.png"), 200,
                   QByteArrayLiteral("png-data"));
  QThread *emissionThread = nullptr;
  QObject::connect(m_worker, &WebCacheWorker::finished,
                   [&emissionThread](const WebCacheResult &) {
                     emissionThread = QThread::currentThread();
                   });

  const QString localPath = m_temp.filePath(QStringLiteral("asset.png"));
  WebCacheRequest request = requestFor(QStringLiteral("/asset.png"), localPath);
  QVERIFY(startRequest(request));
  QTRY_VERIFY_WITH_TIMEOUT(m_results.size() == 1, 5000);

  QCOMPARE(emissionThread, &m_thread);
  QVERIFY(emissionThread != QThread::currentThread());
  QVERIFY2(m_results.first().succeeded(),
           qPrintable(m_results.first().errorString));
  QFile file(localPath);
  QVERIFY(file.open(QIODevice::ReadOnly));
  QCOMPARE(file.readAll(), QByteArrayLiteral("png-data"));
}

void TestWebCacheWorker::slowResponseIsNotFailedEarly()
{
  m_server->respond(QStringLiteral("/slow.png"), 200,
                   QByteArrayLiteral("slow-data"), 150);
  const QString localPath = m_temp.filePath(QStringLiteral("slow.png"));
  WebCacheRequest request = requestFor(QStringLiteral("/slow.png"), localPath);
  request.timeoutMs = 1000;
  QVERIFY(startRequest(request));
  QTRY_VERIFY_WITH_TIMEOUT(m_results.size() == 1, 5000);

  QVERIFY2(m_results.first().succeeded(),
           qPrintable(m_results.first().errorString));
  QVERIFY(QFile::exists(localPath));
}

void TestWebCacheWorker::timeoutIsReported()
{
  m_server->respond(QStringLiteral("/timeout.png"), 200,
                   QByteArrayLiteral("late-data"), 250);
  const QString localPath = m_temp.filePath(QStringLiteral("timeout.png"));
  WebCacheRequest request = requestFor(QStringLiteral("/timeout.png"), localPath);
  request.timeoutMs = 30;
  QVERIFY(startRequest(request));
  QTRY_VERIFY_WITH_TIMEOUT(m_results.size() == 1, 5000);

  QVERIFY(!m_results.first().succeeded());
  QVERIFY(m_results.first().networkError != QNetworkReply::NoError);
  QVERIFY(!QFile::exists(localPath));
}

void TestWebCacheWorker::http404DoesNotCreateFile()
{
  m_server->respond(QStringLiteral("/missing.png"), 404,
                   QByteArrayLiteral("missing"));
  const QString localPath = m_temp.filePath(QStringLiteral("missing.png"));
  QVERIFY(startRequest(requestFor(QStringLiteral("/missing.png"), localPath)));
  QTRY_VERIFY_WITH_TIMEOUT(m_results.size() == 1, 5000);

  QCOMPARE(m_results.first().httpStatus, 404);
  QVERIFY(!m_results.first().succeeded());
  QVERIFY(!QFile::exists(localPath));
}

void TestWebCacheWorker::directoryResponseReturnsData()
{
  const QByteArray listing = QByteArrayLiteral("<a href=\"a.png\">a.png</a>");
  m_server->respond(QStringLiteral("/evidence/"), 200, listing);
  WebCacheRequest request = requestFor(QStringLiteral("/evidence/"));
  request.kind = WebCacheRequest::Kind::Directory;
  QVERIFY(startRequest(request));
  QTRY_VERIFY_WITH_TIMEOUT(m_results.size() == 1, 5000);

  QVERIFY(m_results.first().succeeded());
  QCOMPARE(m_results.first().data, listing);
}

void TestWebCacheWorker::requestsRunConcurrently()
{
  m_server->respond(QStringLiteral("/one.png"), 200,
                   QByteArrayLiteral("one"), 150);
  m_server->respond(QStringLiteral("/two.png"), 200,
                   QByteArrayLiteral("two"), 150);
  QVERIFY(startRequest(requestFor(
      QStringLiteral("/one.png"), m_temp.filePath(QStringLiteral("one.png")))));
  QVERIFY(startRequest(requestFor(
      QStringLiteral("/two.png"), m_temp.filePath(QStringLiteral("two.png")))));
  QTRY_VERIFY_WITH_TIMEOUT(m_results.size() == 2, 5000);

  QVERIFY(m_server->maxActiveRequests() >= 2);
  for (const WebCacheResult &result : std::as_const(m_results)) {
    QVERIFY2(result.succeeded(), qPrintable(result.errorString));
  }
}

QTEST_GUILESS_MAIN(TestWebCacheWorker)
#include "tst_webcacheworker.moc"
