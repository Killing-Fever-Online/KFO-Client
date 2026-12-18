#ifndef DEMOSERVER_H
#define DEMOSERVER_H

#include "aopacket.h"
#include "demoplayer.h"

#include <QDebug>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

class DemoServer : public QObject {
  Q_OBJECT
public:
  explicit DemoServer(QObject *parent = nullptr);
  ~DemoServer() override;

  bool server_started = false;
  int port = 27088;

  DemoPlayer *player() const { return m_player; }

  void set_demo_file(const QString &filepath);
  bool open_file();

public slots:
  void start_server();

private slots:
  void accept_connection();
  void destroy_connection();
  void recv_data();
  void client_disconnect();

signals:
  void skip_timers(qint64 msecs);
  void show_controls_requested();
  void session_ended();

private:
  void handle_packet(AOPacket *packet);
  bool load_demo(const QString &filename);
  void reset_state();
  void send_demo_message(const QString &message);
  void send_packet(const QString &packet);

  QTcpServer *tcp_server;
  QTcpSocket *client_sock = nullptr;
  DemoPlayer *m_player = nullptr;
  QString filename;
};

#endif // DEMOSERVER_H
