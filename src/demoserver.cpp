#include "demoserver.h"

#include <QFileDialog>

DemoServer::DemoServer(QObject *parent) : QObject(parent)
{
  m_player = new DemoPlayer(this);
  connect(m_player, &DemoPlayer::packetReady, this,
          [this](const QString &packet) { send_packet(packet); });
  connect(m_player, &DemoPlayer::skipTimers, this,
          [this](qint64 msecs) { emit skip_timers(msecs); });
  connect(m_player, &DemoPlayer::resetClientRequested, this,
          [this]() { reset_state(); });
  connect(m_player, &DemoPlayer::finished, this, [this]() {
    send_demo_message(
        tr("Reached the end of the demo file. Press Play to replay, or Load to "
           "open a new file."));
  });

  tcp_server = new QTcpServer(this);
  connect(tcp_server, &QTcpServer::newConnection, this,
          &DemoServer::accept_connection);
}

DemoServer::~DemoServer() = default;

void DemoServer::set_demo_file(const QString &filepath)
{
  filename = filepath;
  if (m_player)
    m_player->stop();
}

bool DemoServer::open_file()
{
  const QString path = QFileDialog::getOpenFileName(
      nullptr, tr("Load Demo"), "logs/", tr("Demo Files (*.demo)"));
  if (path.isEmpty())
    return false;
  set_demo_file(path);
  return true;
}

bool DemoServer::start_server()
{
  if (server_started)
    return true;
  if (!tcp_server->listen(QHostAddress::LocalHost, 0)) {
    qCritical() << "Could not start demo playback server...";
    qDebug() << tcp_server->errorString();
    return false;
  }
  port = tcp_server->serverPort();
  qInfo() << "Demo server started at port" << port;
  server_started = true;
  return true;
}

void DemoServer::accept_connection()
{
  while (tcp_server->hasPendingConnections()) {
    QTcpSocket *socket = tcp_server->nextPendingConnection();
    if (!socket)
      continue;

    if (client_sock) {
      QTcpSocket *old = client_sock;
      client_sock = nullptr;
      disconnect(old, nullptr, this, nullptr);
      old->abort();
      old->deleteLater();
    }

    if (filename.isEmpty() || !load_demo(filename)) {
      connect(socket, &QAbstractSocket::disconnected, socket,
              &QObject::deleteLater);
      socket->disconnectFromHost();
      continue;
    }

    client_sock = socket;
    connect(client_sock, &QAbstractSocket::disconnected, this,
            &DemoServer::client_disconnect);
    connect(client_sock, &QAbstractSocket::readyRead, this,
            &DemoServer::recv_data);
    client_sock->write("decryptor#NOENCRYPT#%");
  }
}

void DemoServer::recv_data()
{
  if (!client_sock)
    return;

  const QString in_data = QString::fromUtf8(client_sock->readAll());
  const QStringList packet_list =
      in_data.split(QStringLiteral("%"), Qt::SkipEmptyParts);

  for (const QString &packet : packet_list) {
    QStringList f_contents;
    if (packet.endsWith(QLatin1Char('#')))
      f_contents = packet.chopped(1).split(QLatin1Char('#'));
    else
      f_contents = packet.split(QLatin1Char('#'));

    if (f_contents.isEmpty()) {
      qWarning() << "WARNING: Empty packet received from server, skipping...";
      continue;
    }

    const QString command = f_contents.takeFirst();
    AOPacket *f_packet = new AOPacket(command, f_contents);
    handle_packet(f_packet);
  }
}

void DemoServer::handle_packet(AOPacket *p_packet)
{
  p_packet->net_decode();

  const QString header = p_packet->get_header();
  QStringList contents = p_packet->get_contents();

  if (header == QStringLiteral("HI")) {
    send_packet(QStringLiteral("ID#0#DEMOINTERNAL#0#%"));
  } else if (header == QStringLiteral("ID")) {
    const QStringList feature_list = {
        "noencryption", "yellowtext",      "prezoom",
        "flipping",     "customobjections", "fastloading",
        "deskmod",      "evidence",        "cccc_ic_support",
        "arup",         "casing_alerts",   "modcall_reason",
        "looping_sfx",  "additive",        "effects",
        "y_offset",     "expanded_desk_mods"};
    send_packet(QStringLiteral("PN#0#1#%"));
    send_packet(QStringLiteral("FL#"));
    send_packet(feature_list.join(QLatin1Char('#')));
    send_packet(QStringLiteral("#%"));
  } else if (header == QStringLiteral("askchaa")) {
    send_packet(QStringLiteral("SI#"));
    send_packet(QString::number(m_player->characterCount()) +
                QStringLiteral("#0#1#%"));
  } else if (header == QStringLiteral("RC")) {
    send_packet(m_player->authPacket());
  } else if (header == QStringLiteral("RM")) {
    send_packet(QStringLiteral("SM#%"));
  } else if (header == QStringLiteral("RD")) {
    send_packet(QStringLiteral("DONE#%"));
    send_demo_message(
        tr("Demo file loaded. Use the Demo Controls window or send /play in "
           "OOC to begin playback."));
  } else if (header == QStringLiteral("CC")) {
    // Demo playback never uses character selection. Ignore late CC packets
    // instead of replying with a PV that would re-enter the courtroom.
  } else if (header == QStringLiteral("CT") && contents.size() > 1) {
    const QString command = contents.at(1).trimmed();
    const QStringList args = command.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const QString cmd = args.value(0);

    if (cmd == QStringLiteral("/load")) {
      if (!open_file())
        return;
      load_demo(filename);
      send_demo_message(
          tr("Demo file loaded. Use the Demo Controls window or send /play in "
             "OOC to begin playback."));
    } else if (cmd == QStringLiteral("/play") || cmd == QStringLiteral(">")) {
      m_player->play();
      send_demo_message(tr("Resuming playback."));
    } else if (cmd == QStringLiteral("/pause") || cmd == QStringLiteral("|")) {
      m_player->pause();
      send_demo_message(tr("Pausing playback."));
    } else if (cmd == QStringLiteral("/stop")) {
      m_player->stop();
      send_demo_message(tr("Playback stopped."));
    } else if (cmd == QStringLiteral("/restart")) {
      m_player->restart();
      send_demo_message(tr("Restarting playback."));
    } else if (cmd == QStringLiteral("/max_wait")) {
      if (args.size() > 1) {
        bool ok = false;
        const int value = args.at(1).toInt(&ok);
        if (!ok) {
          send_demo_message(tr("Not a valid integer!"));
        } else {
          m_player->setMaxWaitMs(value < 0 ? -1 : value);
          send_demo_message(
              tr("Current max_wait is %1 milliseconds.")
                  .arg(m_player->maxWaitMs()));
        }
      } else {
        send_demo_message(
            tr("Current max_wait is %1 milliseconds.")
                .arg(m_player->maxWaitMs()));
      }
    } else if (cmd == QStringLiteral("/speed")) {
      if (args.size() > 1) {
        bool ok = false;
        const double value = args.at(1).toDouble(&ok);
        if (!ok || value <= 0.0) {
          send_demo_message(tr("Not a valid speed!"));
        } else {
          m_player->setSpeed(value);
          send_demo_message(
              tr("Playback speed set to %1x.").arg(m_player->speed()));
        }
      } else {
        send_demo_message(
            tr("Current playback speed is %1x.").arg(m_player->speed()));
      }
    } else if (cmd == QStringLiteral("/reload")) {
      m_player->reload();
      send_demo_message(
          tr("Current demo file reloaded. Use the Demo Controls window or "
             "send /play in OOC to begin playback."));
    } else if (cmd == QStringLiteral("/min_wait")) {
      if (args.size() > 1) {
        bool ok = false;
        const int value = args.at(1).toInt(&ok);
        if (!ok) {
          send_demo_message(tr("Not a valid integer!"));
        } else {
          m_player->setMinWaitMs(value < 0 ? -1 : value);
          send_demo_message(
              tr("Current min_wait is %1 milliseconds.")
                  .arg(m_player->minWaitMs()));
        }
      } else {
        send_demo_message(
            tr("Current min_wait is %1 milliseconds.")
                .arg(m_player->minWaitMs()));
      }
    } else if (cmd == QStringLiteral("/demo")) {
      emit show_controls_requested();
    } else if (cmd == QStringLiteral("/help")) {
      send_demo_message(
          tr("Available commands: load, reload, play, pause, stop, restart, "
             "speed, max_wait, demo, help"));
    }
  }

  delete p_packet;
}

bool DemoServer::load_demo(const QString &path)
{
  return m_player->loadFile(path);
}

void DemoServer::reset_state()
{
  if (!client_sock)
    return;

  send_packet(QStringLiteral("LE##%"));
  for (int i = 0; i < 5; ++i) {
    send_packet(QStringLiteral("TI#%1#1#0#%").arg(i));
    send_packet(QStringLiteral("TI#%1#3#0#%").arg(i));
  }
  send_packet(QStringLiteral("BN#default#wit#%"));
}

void DemoServer::send_demo_message(const QString &message)
{
  send_packet(QStringLiteral("CT#DEMO#") + message + QStringLiteral("#1#%"));
}

void DemoServer::send_packet(const QString &packet)
{
  if (client_sock)
    client_sock->write(packet.toUtf8());
}

void DemoServer::client_disconnect()
{
  auto *socket = qobject_cast<QTcpSocket *>(sender());
  if (!socket)
    return;
  if (client_sock == socket) {
    client_sock = nullptr;
    if (m_player)
      m_player->stop();
    emit session_ended();
  }
  socket->deleteLater();
}
