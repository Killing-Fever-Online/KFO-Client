#ifndef AOCHARBUTTON_H
#define AOCHARBUTTON_H

#include "aoapplication.h"
#include "aoimage.h"
#include "charicondisplay.h"
#include "spriteanimation.h"
#include "webcache.h"

#include <QFile>
#include <QFutureWatcher>
#include <QPointer>
#include <QPixmap>
#include <QPushButton>
#include <QEnterEvent>
#include <QString>
#include <QWidget>

class AOCharButton : public QPushButton {
  Q_OBJECT

public:
  AOCharButton(QWidget *parent, AOApplication *p_ao_app, int x_pos, int y_pos,
               bool is_taken);

  AOApplication *ao_app;

  QString character;
  int char_id = -1;

  void refresh();
  void reset();
  void set_taken(bool is_taken);
  void set_passworded();

  void apply_taken_image();

  void set_image(QString p_character);

private:
  bool taken;

  QWidget *m_parent;

  QLabel *ui_icon;
  AOImage *ui_taken;
  AOImage *ui_passworded;
  AOImage *ui_selector;

  CharIconDisplay m_display;
  AssetTicket m_download;
  QPointer<QFutureWatcher<SpriteAnimation>> m_icon_watcher;
  QString m_loading_path;
  QSize m_loading_size;

  void resolve_icon();
  void start_icon_load(const QString &image_path);
  void set_webpath(const QString &relativePath);
  void finish_icon_load(QFutureWatcher<SpriteAnimation> *watcher,
                        quint64 generation, const QString &cacheKey,
                        const QString &image_path);
  void apply_icon(const QPixmap &pixmap);

protected:
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  void enterEvent(QEvent *e) override;
#else
  void enterEvent(QEnterEvent *e) override;
#endif
  void leaveEvent(QEvent *e) override;
};

#endif // AOCHARBUTTON_H
