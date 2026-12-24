#ifndef TESTHTTPSERVER_H
#define TESTHTTPSERVER_H

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

#include <algorithm>

// Minimal HTTP/1.1 test server shared by the web cache tests. It records the
// request paths it receives and can delay or stream response bodies.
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

  // Sends the headers and first chunk immediately, then the second chunk after
  // gapMs so tests can observe in-progress state.
  void respondStreamed(const QString &path, const QByteArray &first,
                       const QByteArray &second, int gapMs)
  {
    m_streams.insert(path, {first, second, gapMs});
  }

  QUrl url(const QString &path) const
  {
    return QUrl(QStringLiteral("http://127.0.0.1:%1%2")
                    .arg(m_server.serverPort())
                    .arg(path));
  }

  QString baseUrl(const QString &path = QStringLiteral("/base/")) const
  {
    return url(path).toString();
  }

  int maxActiveRequests() const { return m_maxActive; }
  QStringList requestedPaths() const { return m_requests; }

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
    m_requests.append(path);

    if (m_streams.contains(path)) {
      const StreamedResponse stream = m_streams.value(path);
      ++m_active;
      m_maxActive = (std::max)(m_maxActive, m_active);
      const QByteArray headers = "HTTP/1.1 200 OK\r\nContent-Length: "
          + QByteArray::number(stream.first.size() + stream.second.size())
          + "\r\nConnection: close\r\n\r\n";
      socket->write(headers + stream.first);
      socket->flush();
      const QByteArray second = stream.second;
      QTimer::singleShot(stream.gapMs, socket, [this, socket, second] {
        --m_active;
        socket->write(second);
        socket->flush();
        socket->disconnectFromHost();
      });
      return;
    }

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

  struct StreamedResponse
  {
    QByteArray first;
    QByteArray second;
    int gapMs = 0;
  };

  QTcpServer m_server;
  QHash<QTcpSocket *, QByteArray> m_buffers;
  QSet<QTcpSocket *> m_answered;
  QHash<QString, int> m_statuses;
  QHash<QString, QByteArray> m_bodies;
  QHash<QString, int> m_delays;
  QHash<QString, StreamedResponse> m_streams;
  QStringList m_requests;
  int m_active = 0;
  int m_maxActive = 0;
};

#endif // TESTHTTPSERVER_H
