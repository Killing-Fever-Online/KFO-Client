#include "file_functions.h"

#include "aoimage.h"
#include "options.h"
#include "webcache.h"

#include <QBitmap>

AOImage::AOImage(QWidget *parent, AOApplication *p_ao_app, bool make_static) : QLabel(parent)
{
  m_parent = parent;
  ao_app = p_ao_app;
  is_static = make_static;
  if (!is_static) // Only create the QMovie if we're non-static
  {
    movie = new QMovie(this);
    connect(movie, &QMovie::frameChanged, [this]{
      QPixmap f_pixmap = movie->currentPixmap();
      f_pixmap =
          f_pixmap.scaled(this->size(), Qt::IgnoreAspectRatio);
      this->setPixmap(f_pixmap);
      if (masked) {
        this->setMask(f_pixmap.mask());
      }
    });
  }
  connect(ao_app->webcache(), &WebCache::fileDownloaded,
          this, &AOImage::retry_download);
  connect(ao_app->webcache(), &WebCache::downloadFailed,
          this, &AOImage::retry_download);
}

AOImage::~AOImage() {}

bool AOImage::set_image(QString p_image, QString p_misc)
{
  m_image = p_image;
  m_misc = p_misc;
  m_pending_path.clear();

  QString p_image_resolved = ao_app->get_image(p_image, Options::getInstance().theme(), Options::getInstance().subTheme(),
                                               ao_app->default_theme, p_misc, "", "", false);

  if (!file_exists(p_image_resolved)) {
    const AssetTicket ticket = download_image(p_image, p_misc);
    if (ticket.state == AssetAvailability::Pending)
    {
      m_pending_path = ticket.relativePath;
      return false;
    }
    if (ticket.state == AssetAvailability::Cached)
    {
      p_image_resolved = ao_app->get_image(p_image, Options::getInstance().theme(), Options::getInstance().subTheme(),
                                           ao_app->default_theme, p_misc, "", "", false);
    }
    if (!file_exists(p_image_resolved))
    {
      qWarning() << "could not find image" << p_image;
      return false;
    }
  }

  path = p_image_resolved;
  if (!is_static) {
    movie->stop();
    movie->setFileName(path);
    if (Options::getInstance().animatedThemeEnabled() && movie->frameCount() > 1) {
      movie->start();
    }
  }
  if (is_static || !Options::getInstance().animatedThemeEnabled() || movie->frameCount() <= 1) {
    QPixmap f_pixmap(path);

    f_pixmap =
        f_pixmap.scaled(this->size(), Qt::IgnoreAspectRatio);
    this->setPixmap(f_pixmap);
    if (masked) {
      this->setMask(f_pixmap.mask());
    }
  }
  return true;
}

AssetTicket AOImage::download_image(const QString &p_image, const QString &p_misc)
{
  if (!ao_app->webcache()->remoteAssetsActive())
  {
    return {};
  }

  const QVector<VPath> pathlist = ao_app->get_asset_paths(p_image,
      Options::getInstance().theme(), Options::getInstance().subTheme(),
      ao_app->default_theme, p_misc);
  for (const VPath &path : pathlist)
  {
    const AssetTicket ticket =
        ao_app->webcache()->requestAsset(AssetClass::Emote, path.toQString());
    if (ticket.isAvailable())
    {
      return ticket;
    }
  }
  return {};
}

void AOImage::retry_download(const QString &relativePath)
{
  if (m_pending_path.isEmpty() || relativePath != m_pending_path)
  {
    return;
  }
  m_pending_path.clear();
  set_image(m_image, m_misc);
}
