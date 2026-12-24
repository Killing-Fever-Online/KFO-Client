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
  // Characters without a char_icon show their raw name in the cell. The label
  // is a themed QLabel so the theme's text colour applies to it.
  ui_icon->setAlignment(Qt::AlignCenter);
  ui_icon->setWordWrap(true);
  ui_icon->setTextFormat(Qt::PlainText);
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
            if (m_download.subscription == 0
                || relativePath != m_download.relativePath) {
              return;
            }
            m_download = {};
            m_display.showText();
            apply_icon(QPixmap());
            // Try the next advertised candidate, if any.
            resolve_icon();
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
  if (m_download.subscription != 0) {
    ao_app->webcache()->release(m_download);
    m_download = {};
  }

  character = p_character;
  // Switch to text immediately so an icon from an earlier page never stays
  // visible while this character's icon resolves.
  m_display.beginCharacter(p_character);
  m_icon_watcher = nullptr;
  m_loading_path.clear();
  m_loading_size = QSize();
  apply_icon(QPixmap());
  resolve_icon();
}

void AOCharButton::resolve_icon()
{
  const VPath char_path = ao_app->get_character_path(character, "char_icon");
  const QStringList local_extensions = {".png", ".webp"};
  const QString image_path = ao_app->get_real_path(char_path, local_extensions);
  if (!image_path.isEmpty()) {
    start_icon_load(image_path);
    return;
  }

  const AssetTicket ticket = ao_app->webcache()->requestAsset(
      AssetClass::CharIcon, char_path.toQString(), FetchPriority::High);
  if (ticket.state == AssetAvailability::Pending) {
    m_download = ticket;
    return;
  }
  if (ticket.state == AssetAvailability::Cached) {
    const QString cachedPath =
        ao_app->get_real_path(char_path, local_extensions);
    if (!cachedPath.isEmpty()) {
      start_icon_load(cachedPath);
      return;
    }
  }
  m_download = {};
  m_display.showText();
  apply_icon(QPixmap());
}

void AOCharButton::set_webpath(const QString &relativePath)
{
  if (m_download.subscription == 0 || relativePath != m_download.relativePath) {
    return;
  }
  m_download = {};
  const QString image_path = ao_app->get_real_path(VPath(relativePath));
  start_icon_load(image_path);
}

void AOCharButton::start_icon_load(const QString &image_path)
{
  const QSize targetSize = ui_icon->size();
  if (image_path.isEmpty()) {
    m_display.showText();
    apply_icon(QPixmap());
    return;
  }
  if (m_icon_watcher && m_loading_path == image_path
      && m_loading_size == targetSize) {
    return;
  }

  const quint64 generation = m_display.generation();
  m_icon_watcher = nullptr;
  m_loading_path.clear();
  m_loading_size = QSize();

  const QString cacheKey = char_icon_cache_key(image_path, targetSize);
  QPixmap cached;
  if (QPixmapCache::find(cacheKey, &cached)) {
    m_display.showImage(image_path);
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
  connect(watcher, &QFutureWatcher<SpriteAnimation>::finished, this,
          [this, watcher, generation, cacheKey, image_path] {
            finish_icon_load(watcher, generation, cacheKey, image_path);
          });
  watcher->setFuture(QtConcurrent::run(&loadSpriteAnimation, request));
}

void AOCharButton::finish_icon_load(QFutureWatcher<SpriteAnimation> *watcher,
                                    quint64 generation, const QString &cacheKey,
                                    const QString &image_path)
{
  if (generation != m_display.generation() || watcher != m_icon_watcher) {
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
    m_display.showText();
    apply_icon(QPixmap());
    return;
  }

  const QPixmap pixmap = QPixmap::fromImage(animation.frames.first());
  QPixmapCache::insert(cacheKey, pixmap);
  m_display.showImage(image_path);
  apply_icon(pixmap);
}

void AOCharButton::apply_icon(const QPixmap &pixmap)
{
  if (!pixmap.isNull()) {
    ui_icon->setText(QString());
    ui_icon->setPixmap(pixmap);
  }
  else {
    // No char_icon in the asset pack: show the raw character name so the cell
    // reads as a named placeholder instead of a blank box.
    ui_icon->setPixmap(QPixmap());
    ui_icon->setText(character);
  }
  ui_icon->show();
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
