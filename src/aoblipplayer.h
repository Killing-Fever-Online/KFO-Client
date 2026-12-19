#ifndef AOBLIPPLAYER_H
#define AOBLIPPLAYER_H

#include "bass.h"
#include "bassopus.h"

#include "aoapplication.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QWidget>
#include <string.h>

class AOBlipPlayer : public QObject {
  Q_OBJECT
public:
  AOBlipPlayer(QWidget *parent, AOApplication *p_ao_app);
  ~AOBlipPlayer() override;

  void set_blips(QString p_char);
  void blip_tick();
  void set_volume(int p_volume);
  void set_muted(bool toggle);

  int m_cycle = 0;

private:
  QWidget *m_parent;
  AOApplication *ao_app;
  qreal m_volume = 0;

  bool m_muted = false;

  void set_volume_internal(qreal p_volume);
  void clearStreams();

  HSTREAM m_stream_list[5] = {};
  QString m_current_char;
  QString m_current_path;
  QString m_pending_char;
  QString m_pending_path;

private slots:
  void on_webcache_file_downloaded(const QString &relativePath);
  void on_webcache_download_failed(const QString &relativePath);
};

#endif // AOBLIPPLAYER_H
