#include "aoevidencebutton.h"

#include "file_functions.h"
#include "webcache.h"

#include <QMenu>

AOEvidenceButton::AOEvidenceButton(QWidget *p_parent, AOApplication *p_ao_app,
                                   int p_x, int p_y, int p_w, int p_h)
    : QPushButton(p_parent)
{
  ao_app = p_ao_app;
  m_parent = p_parent;

  ui_selected = new AOImage(this, ao_app, true);
  ui_selected->resize(p_w, p_h);
  //  ui_selected->move(p_x, p_y);
  ui_selected->set_image("evidence_selected");
  ui_selected->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_selected->hide();

  ui_selector = new AOImage(this, ao_app, true);
  ui_selector->resize(p_w, p_h);
  //  ui_selector->move(p_x - 1, p_y - 1);
  ui_selector->set_image("evidence_selector");
  ui_selector->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_selector->hide();

  this->move(p_x, p_y);
  this->resize(p_w, p_h);
  this->setContextMenuPolicy(Qt::CustomContextMenu);
  //  this->setAcceptDrops(true);

  connect(this, &AOEvidenceButton::clicked, this, &AOEvidenceButton::on_clicked);
  connect(this, &QPushButton::customContextMenuRequested,
          this, &AOEvidenceButton::showContextMenu);
  connect(ao_app->webcache(), &WebCache::fileDownloaded,
          this, &AOEvidenceButton::set_webpath);
  connect(ao_app->webcache(), &WebCache::downloadFailed, this,
          [this](const QString &relativePath) {
            if (relativePath == m_download_path)
            {
              m_download_path.clear();
              set_image_path({});
            }
          });
}

void AOEvidenceButton::set_image(QString p_image)
{
  m_image = p_image;
  m_download_path.clear();

  QString pending_path;
  const QString image_path =
      ao_app->get_evidence_image_path(p_image, &pending_path);
  if (image_path.isEmpty() && !pending_path.isEmpty())
  {
    m_download_path = pending_path;
    set_image_path({});
    return;
  }
  set_image_path(image_path);
}

void AOEvidenceButton::set_webpath(const QString &relativePath)
{
  if (relativePath != m_download_path)
  {
    return;
  }
  m_download_path.clear();
  set_image_path(ao_app->get_real_path(VPath(relativePath)));
}

void AOEvidenceButton::set_image_path(const QString &imagePath)
{
  if (file_exists(imagePath))
  {
    this->setText("");
    this->setStyleSheet(
        "QPushButton { border-image: url(\"" + imagePath +
        "\") 0 0 0 0 stretch stretch; }"
        "QToolTip { color: #000000; background-color: #ffffff; border: 0px; }");
    return;
  }

  this->setText(m_image);
  this->setStyleSheet("QPushButton { border-image: url(); }"
                      "QToolTip { background-image: url(); color: #000000; "
                      "background-color: #ffffff; border: 0px; }");
}

void AOEvidenceButton::showContextMenu(const QPoint &pos)
{
  const QString absolutePath = ao_app->get_local_evidence_path(m_image);
  if (absolutePath.isEmpty())
  {
    return;
  }

  QMenu menu(this);
  QAction *openAction = menu.addAction(tr("Open file location"));
  connect(openAction, &QAction::triggered, this,
          [absolutePath]() { openFileLocation(absolutePath); });
  menu.exec(mapToGlobal(pos));
}

void AOEvidenceButton::set_theme_image(QString p_image)
{
  QString theme_image_path = ao_app->get_real_path(
        ao_app->get_theme_path(p_image));
  QString default_image_path = ao_app->get_real_path(
        ao_app->get_theme_path(p_image, ao_app->default_theme));

  QString final_image_path;

  if (file_exists(theme_image_path))
    final_image_path = theme_image_path;
  else
    final_image_path = default_image_path;

  this->set_image(final_image_path);
}

void AOEvidenceButton::set_selected(bool p_selected)
{
  if (p_selected)
    ui_selected->show();
  else
    ui_selected->hide();
}

void AOEvidenceButton::on_clicked() { emit evidence_clicked(m_id); }

void AOEvidenceButton::mouseDoubleClickEvent(QMouseEvent *e)
{
  QPushButton::mouseDoubleClickEvent(e);
  emit evidence_double_clicked(m_id);
}

/*
void AOEvidenceButton::dragLeaveEvent(QMouseEvent *e)
{
  //QWidget::dragLeaveEvent(e);

  qDebug() << "drag leave event";
}

void AOEvidenceButton::dragEnterEvent(QMouseEvent *e)
{
  //QWidget::dragEnterEvent(e);

  qDebug() << "drag enter event";
}
*/

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
void AOEvidenceButton::enterEvent(QEvent *e)
#else
void AOEvidenceButton::enterEvent(QEnterEvent *e)
#endif
{
  ui_selector->show();

  emit on_hover(m_id, true);

  setFlat(false);
  QPushButton::enterEvent(e);
}

void AOEvidenceButton::leaveEvent(QEvent *e)
{
  ui_selector->hide();

  emit on_hover(m_id, false);
  QPushButton::leaveEvent(e);
}
