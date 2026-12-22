// This class represents a static theme-dependent image

#ifndef AOIMAGE_H
#define AOIMAGE_H

#include "aoapplication.h"
#include "webcache.h"

#include <QDebug>
#include <QLabel>
#include <QMovie>

class AOImage : public QLabel {
public:
  AOImage(QWidget *parent, AOApplication *p_ao_app, bool make_static = false);
  ~AOImage();

  QWidget *m_parent;
  AOApplication *ao_app;
  QMovie *movie;

  QString path;

  bool is_static = false;

  bool masked = false;

  bool set_image(QString p_image, QString p_misc = "");
  void set_size_and_pos(QString identifier);
  // Starts the first missing download for the image and returns its ticket
  // (Pending while a download runs, Cached when the file is already there).
  AssetTicket download_image(const QString &p_image, const QString &p_misc);
  // True while a download started by set_image is still in flight.
  bool isDownloadPending() const { return !m_pending_path.isEmpty(); }

private:
  void retry_download(const QString &relativePath);
  QString m_image;
  QString m_misc;
  QString m_pending_path;
};

#endif // AOIMAGE_H
