#include "aoevidencedisplay.h"

#include "datatypes.h"
#include "file_functions.h"
#include "misc_functions.h"
#include "webcache.h"

AOEvidenceDisplay::AOEvidenceDisplay(QWidget *p_parent, AOApplication *p_ao_app)
    : QLabel(p_parent)
{
  ao_app = p_ao_app;
  evidence_icon = new QPushButton(this);
  evidence_icon->hide();
  sfx_player = new AOSfxPlayer(this, ao_app);

  evidence_movie = new InterfaceLayer(this, ao_app);

  connect(evidence_movie, &InterfaceLayer::done, this, &AOEvidenceDisplay::show_done);
  connect(evidence_icon, &QPushButton::clicked, this, &AOEvidenceDisplay::icon_clicked);
  connect(ao_app->webcache(), &WebCache::fileDownloaded,
          this, &AOEvidenceDisplay::on_file_downloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed,
          this, &AOEvidenceDisplay::on_file_failed);
}

void AOEvidenceDisplay::show_evidence(int p_index, QString p_evidence_image,
                                      bool is_left_side, int p_volume)
{
  this->reset();

  last_evidence_index = p_index;
  sfx_player->set_volume(p_volume);

  QString gif_name;
  QString icon_identifier;
  if (is_left_side) {
    icon_identifier = "left_evidence_icon";
    gif_name = "evidence_appear_left";
  }
  else {
    icon_identifier = "right_evidence_icon";
    gif_name = "evidence_appear_right";
  }

  const pos_size_type icon_dimensions =
      ao_app->get_element_dimensions(icon_identifier, "courtroom_design.ini");
  m_icon_size = QSize(icon_dimensions.width, icon_dimensions.height);
  m_icon_position = QPoint(icon_dimensions.x, icon_dimensions.y);

  evidence_movie->static_duration = 320;
  evidence_movie->max_duration = 1000;
  evidence_movie->set_play_once(true);
  evidence_movie->load_image(gif_name, "");
  sfx_player->play(ao_app->get_court_sfx("evidence_present"));

  QString pending_path;
  const QString image_path =
      ao_app->get_evidence_image_path(p_evidence_image, &pending_path);
  if (image_path.isEmpty() && !pending_path.isEmpty())
  {
    m_download_path = pending_path;
    return;
  }
  set_evidence_icon(image_path);
}

void AOEvidenceDisplay::set_evidence_icon(const QString &imagePath)
{
  m_has_image = false;
  evidence_icon->setIcon(QIcon());
  evidence_icon->hide();
  if (imagePath.isEmpty() || m_icon_size.isEmpty())
  {
    return;
  }

  QPixmap pixmap(imagePath);
  if (pixmap.isNull())
  {
    return;
  }
  pixmap = pixmap.scaled(m_icon_size, Qt::IgnoreAspectRatio,
                         Qt::SmoothTransformation);
  evidence_icon->setIcon(QIcon(pixmap));
  evidence_icon->setIconSize(pixmap.size());
  evidence_icon->resize(pixmap.size());
  evidence_icon->move(m_icon_position);
  m_has_image = true;
  if (m_movie_finished)
  {
    evidence_icon->show();
  }
}

void AOEvidenceDisplay::on_file_downloaded(const QString &relativePath)
{
  if (relativePath != m_download_path)
  {
    return;
  }
  m_download_path.clear();
  set_evidence_icon(ao_app->get_real_path(VPath(relativePath)));
}

void AOEvidenceDisplay::on_file_failed(const QString &relativePath)
{
  if (relativePath != m_download_path)
  {
    return;
  }
  m_download_path.clear();
  set_evidence_icon({});
}

void AOEvidenceDisplay::reset()
{
  sfx_player->stop();
  evidence_movie->kill();
  m_download_path.clear();
  m_movie_finished = false;
  m_has_image = false;
  evidence_icon->setIcon(QIcon());
  evidence_icon->hide();
  this->clear();
  last_evidence_index = -1;
}

void AOEvidenceDisplay::show_done()
{
  m_movie_finished = true;
  if (m_has_image)
  {
    evidence_icon->show();
  }
}

void AOEvidenceDisplay::icon_clicked() {
  if (last_evidence_index != -1) {
    emit show_evidence_details(last_evidence_index - 1); // i dont know why i have to subtract 1 here
  }
}

void AOEvidenceDisplay::combo_resize(int w, int h)
{
  QSize f_size(w, h);
  this->resize(f_size);
  evidence_movie->combo_resize(w, h);
}
