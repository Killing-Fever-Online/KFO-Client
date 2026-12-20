#include "aocharbutton.h"

#include "webcache.h"

#include <QFileInfo>
#include <QPixmap>
#include <QPixmapCache>
#include <QtConcurrent/QtConcurrentRun>

namespace {
QString char_icon_cache_key(const QString &path, const QSize &size)
{
  return path + QLatin1Char('#') + QString::number(size.width()) +
         QLatin1Char('x') + QString::number(size.height()) +
         QLatin1Char('#') +
         QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
}
} // namespace

AOCharButton::AOCharButton(QWidget *parent, AOApplication *p_ao_app, int x_pos,
                           int y_pos, bool is_taken)
    : QPushButton(parent)
{
  m_parent = parent;

  ao_app = p_ao_app;

  taken = is_taken;

  int size = static_cast<int>(60 * Options::getInstance().themeScalingFactor());
  int selector_size = static_cast<int>(62 * Options::getInstance().themeScalingFactor());

  this->resize(size, size);
  this->move(x_pos, y_pos);

  // Set once; set_image() must not replace the widget style sheet on every
  // page turn (that forces a CSS parse and style re-polish per button).
  this->setStyleSheet(
      "QPushButton { border: none; background: transparent; padding: 0px; }"
      "QToolTip { background-image: url(); color: #000000; "
      "background-color: #ffffff; border: 0px; }");

  ui_icon = new QLabel(this);
  ui_icon->resize(size, size);
  ui_icon->move(0, 0);
  ui_icon->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_icon->hide();

  ui_taken = new AOImage(this, ao_app, true);
  ui_taken->resize(size, size);
  ui_taken->set_image("char_taken");
  ui_taken->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_taken->hide();

  ui_passworded = new AOImage(this, ao_app, true);
  ui_passworded->resize(size, size);
  ui_passworded->set_image("char_passworded");
  ui_passworded->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_passworded->hide();

  ui_selector = new AOImage(parent, ao_app, true);
  ui_selector->resize(selector_size, selector_size);
  int offset = static_cast<int>(Options::getInstance().themeScalingFactor());
  ui_selector->move(x_pos - offset, y_pos - offset);
  ui_selector->set_image("char_selector");
  ui_selector->setAttribute(Qt::WA_TransparentForMouseEvents);
  ui_selector->hide();

  connect(ao_app->webcache(), &WebCache::fileDownloaded, this, &AOCharButton::set_webpath);
  connect(ao_app->webcache(), &WebCache::downloadFailed, this,
          [this](const QString &relativePath) {
            if (relativePath == download_path) {
              download_path.clear();
              set_image(character);
            }
          });
}

void AOCharButton::reset()
{
  ui_taken->hide();
  ui_passworded->hide();
  ui_selector->hide();
}

void AOCharButton::set_taken(bool is_taken) { taken = is_taken; }

void AOCharButton::apply_taken_image()
{
  if (taken) {
    ui_taken->move(0, 0);
    ui_taken->show();
  }
  else {
    ui_taken->hide();
  }
}

void AOCharButton::set_passworded() { ui_passworded->show(); }

void AOCharButton::set_image(QString p_character)
{
  character = p_character;
  const VPath char_path = ao_app->get_character_path(p_character, "char_icon");
  const QStringList local_extensions = {".png", ".webp"};
  const QString image_path = ao_app->get_real_path(char_path, local_extensions);
  if (image_path.isEmpty()) {
    const QString lowerPath =
        ao_app->webcache()->requestAsset(AssetClass::CharIcon, char_path.toQString());
    if (!lowerPath.isEmpty()) {
      ++m_icon_generation;
      m_icon_watcher = nullptr;
      m_loading_path.clear();
      m_loading_size = QSize();
      download_path = lowerPath;
      return;
    }
  }
  set_image_path(image_path);
}

void AOCharButton::set_webpath(const QString &relativePath)
{
  if (relativePath != download_path)
  {
    return;
  }
  const QString image_path = ao_app->get_real_path(VPath(relativePath));
  qDebug() << "WebCache: character path set to" << image_path;
  set_image_path(image_path);
}

void AOCharButton::set_image_path(const QString &image_path)
{
  download_path.clear();
  const QSize targetSize = ui_icon->size();
  if (m_icon_watcher && m_loading_path == image_path
      && m_loading_size == targetSize) {
    return;
  }

  ++m_icon_generation;
  m_icon_watcher = nullptr;
  m_loading_path.clear();
  m_loading_size = QSize();
  if (image_path.isEmpty()) {
    apply_icon(QPixmap());
    return;
  }

  const QString cacheKey = char_icon_cache_key(image_path, targetSize);
  QPixmap cached;
  if (QPixmapCache::find(cacheKey, &cached)) {
    apply_icon(cached);
    return;
  }

  SpriteAnimationRequest request;
  request.filePath = image_path;
  request.width = targetSize.width();
  request.height = targetSize.height();
  request.stretch = true;
  request.transformationMode = Qt::SmoothTransformation;

  m_loading_path = image_path;
  m_loading_size = targetSize;
  auto *watcher = new QFutureWatcher<SpriteAnimation>(this);
  m_icon_watcher = watcher;
  const quint64 generation = m_icon_generation;
  connect(watcher, &QFutureWatcher<SpriteAnimation>::finished, this,
          [this, watcher, generation, cacheKey] {
            finish_icon_load(watcher, generation, cacheKey);
          });
  watcher->setFuture(QtConcurrent::run(&loadSpriteAnimation, request));
}

void AOCharButton::finish_icon_load(QFutureWatcher<SpriteAnimation> *watcher,
                                    quint64 generation, const QString &cacheKey)
{
  if (generation != m_icon_generation || watcher != m_icon_watcher) {
    watcher->deleteLater();
    return;
  }

  m_icon_watcher = nullptr;
  m_loading_path.clear();
  m_loading_size = QSize();
  const SpriteAnimation animation = watcher->result();
  watcher->deleteLater();
  if (!animation.isValid()) {
    qWarning() << "AOCharButton: Unable to load icon" << animation.errorString;
    apply_icon(QPixmap());
    return;
  }

  const QPixmap pixmap = QPixmap::fromImage(animation.frames.first());
  QPixmapCache::insert(cacheKey, pixmap);
  apply_icon(pixmap);
}

void AOCharButton::apply_icon(const QPixmap &pixmap)
{
  if (!pixmap.isNull()) {
    ui_icon->setPixmap(pixmap);
    ui_icon->show();
    this->setText("");
  }
  else {
    ui_icon->hide();
    this->setText(character);
  }
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
void AOCharButton::enterEvent(QEvent *e)
#else
void AOCharButton::enterEvent(QEnterEvent *e)
#endif
{
  int offset = static_cast<int>(Options::getInstance().themeScalingFactor());
  ui_selector->move(this->x() - offset, this->y() - offset);
  ui_selector->raise();
  ui_selector->show();

  setFlat(false);
  QPushButton::enterEvent(e);
}

void AOCharButton::leaveEvent(QEvent *e)
{
  ui_selector->hide();
  QPushButton::leaveEvent(e);
}
