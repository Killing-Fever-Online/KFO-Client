#ifndef AOEVIDENCEDISPLAY_H
#define AOEVIDENCEDISPLAY_H

#include "aoapplication.h"
#include "aolayer.h"
#include "aosfxplayer.h"

#include <QDebug>
#include <QLabel>
#include <QPushButton>

class AOEvidenceDisplay : public QLabel {
  Q_OBJECT

public:
  AOEvidenceDisplay(QWidget *p_parent, AOApplication *p_ao_app);

  void show_evidence(int p_index, QString p_evidence_image, bool is_left_side, int p_volume);
  void reset();
  void combo_resize(int w, int h);

  int last_evidence_index = -1;
signals:
  void show_evidence_details(int index);

private:
  AOApplication *ao_app;
  InterfaceLayer *evidence_movie;
  QPushButton *evidence_icon;
  AOSfxPlayer *sfx_player;
  QString m_download_path;
  QSize m_icon_size;
  QPoint m_icon_position;
  bool m_movie_finished = false;
  bool m_has_image = false;

  void set_evidence_icon(const QString &imagePath);
  void on_file_downloaded(const QString &relativePath);
  void on_file_failed(const QString &relativePath);

private slots:
  void show_done();
  void icon_clicked();
};

#endif // AOEVIDENCEDISPLAY_H
