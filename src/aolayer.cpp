#include "aolayer.h"

#include "aoapplication.h"
#include "file_functions.h"
#include "misc_functions.h"
#include "options.h"
#include "webcache.h"

#include <QDir>
#include <QFileInfo>
#include <QtConcurrent/QtConcurrentRun>

static QThreadPool *thread_pool;

namespace {

constexpr qint64 kBytesPerMegabyte = 1024 * 1024;

struct CachedAnimationEntry {
  SpriteAnimation animation;
  qint64 bytes = 0;
  quint64 lastUsed = 0;
  bool pinned = false;
};

// Shared by every CharLayer instance. Only character sprites use this cache;
// backgrounds, desks, effects and UI layers decode directly.
class DecodedAnimationCache {
public:
  bool contains(const QString &key) const { return entries.contains(key); }

  void store(const QString &key, const SpriteAnimation &animation,
             bool pinned)
  {
    if (!animation.isValid())
      return;

    qint64 bytes = 0;
    for (const QImage &frame : animation.frames)
      bytes += static_cast<qint64>(frame.sizeInBytes());

    auto it = entries.find(key);
    if (it != entries.end()) {
      totalBytes -= it->bytes;
      it->animation = animation;
      it->bytes = bytes;
      it->lastUsed = ++useCounter;
      it->pinned = it->pinned || pinned;
    }
    else {
      CachedAnimationEntry entry;
      entry.animation = animation;
      entry.bytes = bytes;
      entry.lastUsed = ++useCounter;
      entry.pinned = pinned;
      entries.insert(key, entry);
    }
    totalBytes += bytes;
    trim();
  }

  bool lookup(const QString &key, SpriteAnimation &animation)
  {
    auto it = entries.find(key);
    if (it == entries.end())
      return false;

    it->lastUsed = ++useCounter;
    // The pending message's prepared sprite has now been consumed.
    it->pinned = false;
    animation = it->animation;
    trim();
    return true;
  }

  void trim()
  {
    const qint64 budget =
        qMax(0, Options::getInstance().spriteCacheLimitMb()) *
        kBytesPerMegabyte;
    while (totalBytes > budget) {
      auto victim = entries.end();
      for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->pinned)
          continue;
        if (victim == entries.end() || it->lastUsed < victim->lastUsed)
          victim = it;
      }
      if (victim == entries.end())
        break;
      totalBytes -= victim->bytes;
      entries.erase(victim);
    }
  }

  void clear()
  {
    entries.clear();
    totalBytes = 0;
  }

private:
  QHash<QString, CachedAnimationEntry> entries;
  qint64 totalBytes = 0;
  quint64 useCounter = 0;
};

DecodedAnimationCache &characterAnimationCache()
{
  static DecodedAnimationCache cache;
  return cache;
}

QString animationCacheKey(const SpriteAnimationRequest &request)
{
  return QStringLiteral("%1|%2|%3|%4|%5|%6")
      .arg(request.filePath)
      .arg(request.width)
      .arg(request.height)
      .arg(request.stretch ? 1 : 0)
      .arg(request.flipped ? 1 : 0)
      .arg(static_cast<int>(request.transformationMode));
}

} // namespace

AOLayer::AOLayer(QWidget *p_parent, AOApplication *p_ao_app) : QLabel(p_parent)
{
  ao_app = p_ao_app;

  // used for culling images when their max_duration is exceeded
  shfx_timer = new QTimer(this);
  shfx_timer->setTimerType(Qt::PreciseTimer);
  shfx_timer->setSingleShot(true);
  connect(shfx_timer, &QTimer::timeout, this, &AOLayer::shfx_timer_done);

  ticker = new QTimer(this);
  ticker->setTimerType(Qt::PreciseTimer);
  ticker->setSingleShot(false);
  connect(ticker, &QTimer::timeout, this, &AOLayer::movie_ticker);

  preanim_timer = new QTimer(this);
  preanim_timer->setSingleShot(true);
  connect(preanim_timer, &QTimer::timeout, this, &AOLayer::preanim_done);

  if (!thread_pool) {
    thread_pool = new QThreadPool(p_ao_app);
    thread_pool->setMaxThreadCount(8);
  }
}

BackgroundLayer::BackgroundLayer(QWidget *p_parent, AOApplication *p_ao_app)
    : AOLayer(p_parent, p_ao_app)
{
  connect(ao_app->webcache(), &WebCache::fileDownloaded, this, &BackgroundLayer::on_webcache_file_downloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed, this, &BackgroundLayer::on_webcache_download_failed);
}
CharLayer::CharLayer(QWidget *p_parent, AOApplication *p_ao_app)
    : AOLayer(p_parent, p_ao_app)
{
  connect(ao_app->webcache(), &WebCache::fileDownloaded,
          this, &CharLayer::on_webcache_file_downloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed,
          this, &CharLayer::on_webcache_download_failed);
}
EffectLayer::EffectLayer(QWidget *p_parent, AOApplication *p_ao_app)
    : AOLayer(p_parent, p_ao_app)
{
}
SplashLayer::SplashLayer(QWidget *p_parent, AOApplication *p_ao_app)
    : AOLayer(p_parent, p_ao_app)
{
  connect(ao_app->webcache(), &WebCache::fileDownloaded, this, &SplashLayer::on_webcache_file_downloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed, this, &SplashLayer::on_webcache_download_failed);
}
InterfaceLayer::InterfaceLayer(QWidget *p_parent, AOApplication *p_ao_app)
    : AOLayer(p_parent, p_ao_app)
{
  connect(ao_app->webcache(), &WebCache::fileDownloaded,
          this, &InterfaceLayer::on_webcache_file_downloaded);
  connect(ao_app->webcache(), &WebCache::downloadFailed,
          this, &InterfaceLayer::on_webcache_download_failed);
}
StickerLayer::StickerLayer(QWidget *p_parent, AOApplication *p_ao_app)
    : AOLayer(p_parent, p_ao_app)
{
}

QString AOLayer::find_image(QStringList p_list)
{
  QString image_path;
  for (const QString &path : p_list) {
#ifdef DEBUG_MOVIE
    qDebug() << "checking path " << path;
#endif
    if (file_exists(path)) {
      image_path = path;
#ifdef DEBUG_MOVIE
      qDebug() << "found    path " << path;
#endif
      break;
    }
  }
  return image_path;
}

QPixmap AOLayer::get_pixmap(const QImage &image) const
{
  return QPixmap::fromImage(image);
}

void AOLayer::set_frame(const QImage &image)
{
  const QPixmap pixmap = get_pixmap(image);
  this->setPixmap(pixmap);
  this->center_pixmap();
}

void AOLayer::center_pixmap() {
  this->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);

  QLabel::move(x, y);

  // The mask just needs to be the size of the viewport.
  // QLabel will automatically clip any parts of the image that overflow the widget.
  if (masked) {
    this->setMask(QRegion(0, 0, f_w, f_h));
  }
}

void AOLayer::combo_resize(int w, int h)
{
  QSize f_size(w, h);
  f_w = w;
  f_h = h;
  this->resize(f_size);
}

int AOLayer::get_frame_delay(int delay)
{
  return static_cast<int>(double(delay) * 100.0 / double(speed));
}

void AOLayer::move(int ax, int ay)
{
  x = ax;
  y = ay;
  QLabel::move(x, y);
}

void AOLayer::move_and_center(int ax, int ay)
{
  x = ax;
  y = ay;
  if (movie_frames.isEmpty()) // safeguard
    QLabel::move(x,y);
  else
    center_pixmap();
}

bool BackgroundLayer::ensure_positions_ini(const QString &p_position, bool p_desk,
                                           bool present)
{
  const VPath ini_path = ao_app->get_background_path("positions.ini");

  // Local or previously cached positions.ini is authoritative.
  if (!ao_app->get_real_path(ini_path).isEmpty())
  {
    return false;
  }

  const AssetTicket ticket = ao_app->webcache()->requestExact(
      ini_path.toQString(), FetchPriority::High);
  if (ticket.state != AssetAvailability::Pending)
  {
    return false;
  }

  m_pending_metadata_path.clear();
  m_pending.begin(p_position, p_desk, ticket.relativePath, present);
  return true;
}

QString BackgroundLayer::resolve_image(const VPath &path) const
{
  QString resolved = ao_app->get_real_path(path);
  if (resolved.isEmpty())
  {
    resolved = ao_app->get_image_suffix(path);
  }
  return resolved;
}

bool BackgroundLayer::request_position(const QString &p_position, bool p_desk,
                                       bool present)
{
  if (!ao_app->webcache()->remoteAssetsActive())
  {
    return false;
  }

  // Fetch positions.ini first when it isn't available locally or in cache.
  if (ensure_positions_ini(p_position, p_desk, present))
  {
    return true;
  }

  const QVector<VPath> pathlist = ao_app->get_pos_paths(p_position, p_desk);
  for (const VPath &vpath : pathlist)
  {
    const QString relative_path = vpath.toQString();
    if (relative_path.isEmpty())
    {
      continue;
    }
    if (!resolve_image(vpath).isEmpty())
    {
      return false;
    }

    const AssetTicket ticket = QFileInfo(relative_path).suffix().isEmpty()
        ? ao_app->webcache()->requestAsset(AssetClass::Background, relative_path,
                                           FetchPriority::High)
        : ao_app->webcache()->requestExact(relative_path, FetchPriority::High);
    if (ticket.state == AssetAvailability::Pending)
    {
      m_pending_metadata_path.clear();
      m_pending.begin(p_position, p_desk, ticket.relativePath, present);
      return true;
    }
    if (ticket.state == AssetAvailability::Cached)
    {
      return false;
    }
  }
  return false;
}

bool BackgroundLayer::download_image(QString p_position, bool p_desk)
{
  return request_position(p_position, p_desk, true);
}

bool BackgroundLayer::prefetch_image(const QString &p_position, bool p_desk)
{
  if (request_position(p_position, p_desk, false))
  {
    return true;
  }
  // The image is cached; keep the message back until the animation metadata
  // requested with it is local too so the first playback already reads it.
  return !m_pending_metadata_path.isEmpty();
}

void BackgroundLayer::load_image(QString p_position, bool p_desk)
{
  play_once = false;
  cull_image = false;
  VPath design_path = ao_app->get_background_path("design.ini");
  transform_mode =
      ao_app->get_scaling(ao_app->read_design_ini("scaling", design_path));
  stretch = ao_app->read_design_ini("stretch", design_path).startsWith("true");
#ifdef DEBUG_MOVIE
  qDebug() << "[BackgroundLayer] BG loaded: " << p_position
           << " desk:" << p_desk;
#endif

  QString resolved;
  for (const VPath &path : ao_app->get_pos_paths(p_position, p_desk))
  {
    resolved = resolve_image(path);
    if (!resolved.isEmpty())
    {
      break;
    }
  }

  if (resolved.isEmpty())
  {
    if (download_image(p_position, p_desk))
    {
      // Keep the current image while the download runs.
      return;
    }

    for (const VPath &path : ao_app->get_pos_paths(p_position, p_desk))
    {
      resolved = resolve_image(path);
      if (!resolved.isEmpty())
      {
        break;
      }
    }
  }

  if (resolved == last_path) {
    // Don't restart background if background is unchanged
    return;
  }

  start_playback(resolved);
  play();
}

void BackgroundLayer::on_webcache_file_downloaded(const QString &relativePath)
{
  if (consume_animation_metadata(relativePath))
  {
    reload_if_presenting();
    return;
  }

  const QString design_path = QDir::cleanPath(
      ao_app->get_background_path("design.ini").toQString()).toLower();
  if (relativePath == design_path)
  {
    reload_if_presenting();
    return;
  }

  if (!m_pending.finish(relativePath))
  {
    return;
  }
  request_animation_metadata(relativePath);
  // A warm-up download only fills the cache; load_image() at message time
  // performs the visible swap.
  if (m_pending.isPresenting())
  {
    const BackgroundPending::Request request = m_pending.request();
    load_image(request.position, request.desk);
  }
}

void BackgroundLayer::on_webcache_download_failed(const QString &relativePath)
{
  if (consume_animation_metadata(relativePath))
  {
    m_pending.clearPresentation();
    return;
  }
  if (!m_pending.finish(relativePath))
  {
    return;
  }
  if (m_pending.isPresenting())
  {
    const BackgroundPending::Request request = m_pending.request();
    load_image(request.position, request.desk);
  }
}

void BackgroundLayer::reload_if_presenting()
{
  if (!m_pending.isPresenting() || m_pending.request().position.isEmpty())
  {
    return;
  }
  const BackgroundPending::Request request = m_pending.request();
  m_pending.clearPresentation();
  last_path.clear();
  load_image(request.position, request.desk);
}

AssetTicket CharLayer::request_sprite(const QString &p_filename,
                                      const QString &p_charname,
                                      bool p_is_preanim,
                                      FetchPriority priority)
{
  QString test_path = p_filename;
  // replace prefixes
  const QString prefix = p_filename.left(3);
  if (prefix == "(a)" || prefix == "(b)" || prefix == "(c)")
    test_path = test_path.mid(3, -1);
  if (test_path == "-")
    test_path = "";
  if (test_path.isEmpty())
    return {};
  if (!ao_app->webcache()->remoteAssetsActive()) {
    return {};
  }

  const QVector<VPath> pathlist =
      ao_app->get_emote_paths(p_filename, p_charname, p_is_preanim);
  // Any spelling that already resolves locally satisfies the animation.
  for (int i = 0; i < 4 && i < pathlist.size(); ++i) {
    const VPath &path = pathlist[i];
    if (!path.toQString().isEmpty() && !ao_app->get_image_suffix(path).isEmpty())
      return {};
  }
  for (int i = 0; i < 4 && i < pathlist.size(); ++i) {
    const VPath &path = pathlist[i];
    if (path.toQString().isEmpty())
      continue;
    const AssetTicket ticket = ao_app->webcache()->requestAsset(
        AssetClass::Emote, path.toQString(), priority);
    if (ticket.state == AssetAvailability::Pending)
      return ticket;
    if (ticket.state == AssetAvailability::Cached)
      return {};
  }
  return {};
}

bool CharLayer::download_image(QString p_filename, QString p_charname, bool p_is_preanim,
                               bool p_reload_on_finish, int p_duration)
{
  const AssetTicket ticket =
      request_sprite(p_filename, p_charname, p_is_preanim, FetchPriority::High);
  if (ticket.state != AssetAvailability::Pending)
    return false;

  PendingSpriteRequest request;
  request.filename = p_filename;
  request.charname = p_charname;
  request.preanim = p_is_preanim;
  request.reload_on_finish = p_reload_on_finish;
  request.duration = p_duration >= 0 ? p_duration : duration;
  // A warmed sprite is now owned by this playback request.
  m_prefetched_paths.remove(ticket.relativePath);
  // A prefetch may request several animations for the same message back to
  // back; keep all of them in flight instead of cancelling earlier ones.
  if (m_pending_requests.contains(ticket.relativePath)) {
    ao_app->webcache()->release(ticket);
  }
  m_pending_requests.insert(ticket.relativePath, request);
  return true;
}

bool CharLayer::prefetch_image(const QString &p_filename,
                               const QString &p_charname, bool p_is_preanim,
                               FetchPriority priority)
{
  const AssetTicket ticket =
      request_sprite(p_filename, p_charname, p_is_preanim, priority);
  if (ticket.state != AssetAvailability::Pending)
    return false;

  if (m_prefetched_paths.contains(ticket.relativePath)
      || m_pending_requests.contains(ticket.relativePath)) {
    ao_app->webcache()->release(ticket);
  }
  else {
    m_prefetched_paths.insert(ticket.relativePath);
  }
  return true;
}

bool CharLayer::prepare_image(const QString &p_filename,
                              const QString &p_charname, bool p_is_preanim,
                              bool p_flipped)
{
  if (p_filename.isEmpty())
    return false;

  const QVector<VPath> pathlist =
      ao_app->get_emote_paths(p_filename, p_charname, p_is_preanim);
  QString resolved = ao_app->get_image_path(pathlist);
  if (resolved.isEmpty() || resolved.contains("/placeholder")) {
    if (download_image(p_filename, p_charname, p_is_preanim, false))
      return true;
    resolved = ao_app->get_image_path(pathlist);
  }
  if (resolved.isEmpty())
    return false;

  Qt::TransformationMode mode = ao_app->get_scaling(
      ao_app->get_emote_property(p_charname, p_filename, "scaling"));
  const QString scaling_override =
      ao_app->read_design_ini("scaling", resolved + ".ini");
  if (!scaling_override.isEmpty())
    mode = ao_app->get_scaling(scaling_override);
  bool stretch = ao_app->get_emote_property(p_charname, p_filename, "stretch")
                     .startsWith("true");
  const QString stretch_override =
      ao_app->read_design_ini("stretch", resolved + ".ini");
  if (!stretch_override.isEmpty())
    stretch = stretch_override.startsWith("true");

  SpriteAnimationRequest request;
  request.filePath = resolved;
  request.width = f_w;
  request.height = f_h;
  request.stretch = stretch;
  request.flipped = p_flipped;
  request.transformationMode = mode;
  return prepare_animation(request);
}

void CharLayer::load_image(QString p_filename, QString p_charname,
                           int p_duration, bool p_is_preanim)
{
  duration = p_duration;
  cull_image = false;
  force_continuous = false;
  transform_mode = ao_app->get_scaling(
      ao_app->get_emote_property(p_charname, p_filename, "scaling"));
  stretch = ao_app->get_emote_property(p_charname, p_filename, "stretch")
                .startsWith("true");
  if ((p_charname == last_char) &&
      ((p_filename == last_emote) ||
       (p_filename.mid(3, -1) == last_emote.mid(3, -1))) &&
      (!is_preanim) && (!was_preanim)) {
    continuous = true;
    force_continuous = true;
  }
  else {
    continuous = false;
    force_continuous = true;
  }
  prefix = "";
  current_emote = p_filename;
  was_preanim = is_preanim;
  m_char = p_charname;
  m_emote = current_emote;
  last_char = p_charname;
  last_emote = current_emote;
  last_prefix = prefix;
  is_preanim = p_is_preanim;
  if ((p_filename.left(3) == "(a)") || (p_filename.left(3) == "(b)")) { // if we are playing an idle or talking animation
    prefix = p_filename.left(3); // separate the prefix from the emote name
    current_emote = p_filename.mid(3, -1);
  }
  else if ((duration > 0) || (p_filename.left(3) == "(c)")) { // else if we are playing a preanim or postanim
    if (p_filename.left(3) == "(c)") { // if we are playing a postanim
      prefix = "(c)"; // separate the prefix from the emote name
      current_emote = p_filename.mid(3, -1);
    }
    // pre/postanim specific flags
    is_preanim = true;
    play_once = true;
    preanim_timer->start(duration);
  }
#ifdef DEBUG_MOVIE
  qDebug() << "[CharLayer] anim loaded: prefix " << prefix << " filename "
           << current_emote << " from character: " << p_charname
           << " continuous: " << continuous;
#endif
  QVector<VPath> pathlist = ao_app->get_emote_paths(p_filename, p_charname, p_is_preanim);
  QString resolved = ao_app->get_image_path(pathlist);
  if ((resolved.isEmpty() || resolved.contains("/placeholder"))
      && download_image(p_filename, p_charname, p_is_preanim, true, duration))
  {
    preanim_timer->stop();
    ticker->stop();
    return;
  }
  if (resolved.isEmpty() || resolved.contains("/placeholder")) {
    // The asset may have become cached between the two resolutions.
    resolved = ao_app->get_image_path(pathlist);
  }

  start_playback(resolved);
  play();
}

void CharLayer::on_webcache_file_downloaded(const QString &relativePath)
{
  const bool was_prefetch = m_prefetched_paths.remove(relativePath);
  const bool was_request = m_pending_requests.contains(relativePath);
  if (!was_prefetch && !was_request)
  {
    return;
  }
  PendingSpriteRequest request;
  if (was_request)
    request = m_pending_requests.take(relativePath);
  if (relativePath.endsWith(".ini"))
  {
    last_path.clear();
  }
  else
  {
    const AssetTicket metadata = ao_app->webcache()->requestExact(
        relativePath + ".ini", FetchPriority::Low);
    if (metadata.state == AssetAvailability::Pending)
    {
      if (was_request)
        m_pending_requests.insert(metadata.relativePath, request);
      else
        m_prefetched_paths.insert(metadata.relativePath);
    }
  }
  if (was_request && request.reload_on_finish)
  {
    load_image(request.filename, request.charname, request.duration,
               request.preanim);
  }
}

void CharLayer::on_webcache_download_failed(const QString &relativePath)
{
  m_prefetched_paths.remove(relativePath);
  const auto it = m_pending_requests.find(relativePath);
  if (it == m_pending_requests.end())
  {
    return;
  }
  const PendingSpriteRequest request = it.value();
  m_pending_requests.erase(it);
  if (relativePath.endsWith(".ini"))
  {
    return;
  }
  if (request.reload_on_finish)
  {
    load_image(request.filename, request.charname, request.duration,
               request.preanim);
  }
}

bool SplashLayer::download_image(QString p_filename, QString p_charname,
                                 QString p_miscname, bool p_reload_on_finish)
{
  m_pending_path.clear();
  m_pending_filename = p_filename;
  m_pending_charname = p_charname;
  m_pending_miscname = p_miscname;
  m_reload_on_finish = p_reload_on_finish;

  if (!ao_app->webcache()->remoteAssetsActive())
  {
    return false;
  }

  const QVector<VPath> pathlist = ao_app->get_asset_paths(p_filename,
      Options::getInstance().theme(), Options::getInstance().subTheme(),
      ao_app->default_theme, p_miscname, p_charname, "placeholder");
  for (const VPath &path : pathlist)
  {
    if (path.toQString().contains("placeholder"))
    {
      continue;
    }
    if (!ao_app->get_image_suffix(path).isEmpty())
    {
      return false;
    }

    const AssetTicket ticket = ao_app->webcache()->requestAsset(
        AssetClass::Emote, path.toQString(), FetchPriority::High);
    if (ticket.state == AssetAvailability::Pending)
    {
      m_pending_metadata_path.clear();
      m_pending_path = ticket.relativePath;
      return true;
    }
    if (ticket.state == AssetAvailability::Cached)
    {
      return false;
    }
  }

  return false;
}

void SplashLayer::load_image(QString p_filename, QString p_charname,
                                   QString p_miscname)
{
  transform_mode = ao_app->get_misc_scaling(p_miscname);

  if (download_image(p_filename, p_charname, p_miscname))
  {
    return;
  }

  QString final_image = ao_app->get_image(p_filename, Options::getInstance().theme(), Options::getInstance().subTheme(), ao_app->default_theme, p_miscname, p_charname, "placeholder");
  start_playback(final_image);
  play();
}

void SplashLayer::on_webcache_file_downloaded(const QString &relativePath)
{
  if (consume_animation_metadata(relativePath))
  {
    if (m_reload_on_finish)
    {
      last_path.clear();
      load_image(m_pending_filename, m_pending_charname, m_pending_miscname);
    }
    return;
  }
  if (relativePath != m_pending_path || m_pending_path.isEmpty())
  {
    return;
  }
  m_pending_path.clear();
  request_animation_metadata(relativePath);
  if (!m_reload_on_finish)
  {
    return;
  }
  load_image(m_pending_filename, m_pending_charname, m_pending_miscname);
}

void SplashLayer::on_webcache_download_failed(const QString &relativePath)
{
  if (consume_animation_metadata(relativePath))
  {
    return;
  }
  if (relativePath != m_pending_path || m_pending_path.isEmpty())
  {
    return;
  }
  m_pending_path.clear();
  const bool retrying = download_image(m_pending_filename, m_pending_charname,
                                       m_pending_miscname, m_reload_on_finish);
  if (!retrying && m_reload_on_finish)
  {
    // Every candidate failed; fall back to whatever get_image() resolves to.
    load_image(m_pending_filename, m_pending_charname, m_pending_miscname);
  }
}

void EffectLayer::load_image(QString p_filename, bool p_looping)
{
  if (p_looping)
    play_once = false;
  else
    play_once = true;
  continuous = false;
  force_continuous = true;
  cull_image = false;

  start_playback(p_filename); // path resolution is handled by the caller for EffectLayer objects
  play();
}

void InterfaceLayer::load_image(QString p_filename, QString p_miscname)
{
  last_path = "";
  stretch = true;
  m_pending_path.clear();
  m_pending_filename = p_filename;
  m_pending_miscname = p_miscname;

  QString final_image = ao_app->get_image(p_filename, Options::getInstance().theme(), Options::getInstance().subTheme(), ao_app->default_theme, p_miscname);
  if (final_image.isEmpty() && ao_app->webcache()->remoteAssetsActive())
  {
    const QVector<VPath> pathlist = ao_app->get_asset_paths(p_filename,
        Options::getInstance().theme(), Options::getInstance().subTheme(),
        ao_app->default_theme, p_miscname);
    for (const VPath &path : pathlist)
    {
      const AssetTicket ticket =
          ao_app->webcache()->requestAsset(AssetClass::Emote, path.toQString());
      if (ticket.state == AssetAvailability::Pending)
      {
        m_pending_path = ticket.relativePath;
        return;
      }
      if (ticket.state == AssetAvailability::Cached)
      {
        final_image = ao_app->get_image(p_filename, Options::getInstance().theme(),
            Options::getInstance().subTheme(), ao_app->default_theme, p_miscname);
        break;
      }
    }
  }

  start_playback(final_image);
  play();
}

void InterfaceLayer::on_webcache_file_downloaded(const QString &relativePath)
{
  if (m_pending_path.isEmpty() || relativePath != m_pending_path)
  {
    return;
  }
  m_pending_path.clear();
  load_image(m_pending_filename, m_pending_miscname);
}

void InterfaceLayer::on_webcache_download_failed(const QString &relativePath)
{
  if (m_pending_path.isEmpty() || relativePath != m_pending_path)
  {
    return;
  }
  m_pending_path.clear();
  load_image(m_pending_filename, m_pending_miscname);
}

void StickerLayer::load_image(QString p_charname)
{
  QString p_miscname;
  if (Options::getInstance().customChatboxEnabled())
    p_miscname = ao_app->get_chat(p_charname);
  transform_mode = ao_app->get_misc_scaling(p_miscname);
  // Stickers are local theme art: nothing is fetched for them with asset
  // streaming, and a theme without a sticker is not worth a warning.
  const QString final_image = ao_app->get_image_path(ao_app->get_asset_paths(
      "sticker/" + p_charname, Options::getInstance().theme(),
      Options::getInstance().subTheme(), ao_app->default_theme, p_miscname));
  start_playback(final_image);
  play();
}

void CharLayer::start_playback(QString p_image)
{
  movie_effects.clear();
  AOLayer::start_playback(p_image);
  play();
}

void CharLayer::on_animation_ready()
{
  if (network_strings.size() > 0) // our FX overwritten by networked ones
    load_network_effects();
  else // Use default ini FX
    load_effects();
}

void CharLayer::on_playback_failed()
{
  emit done();
}

void AOLayer::request_animation_metadata(const QString &relativePath)
{
  m_pending_metadata_path.clear();
  if (!relativePath.endsWith(".ini"))
  {
    const AssetTicket ticket = ao_app->webcache()->requestExact(
        relativePath + ".ini", FetchPriority::Low);
    m_pending_metadata_path =
        ticket.state == AssetAvailability::Pending ? ticket.relativePath : QString();
  }
}

bool AOLayer::consume_animation_metadata(const QString &relativePath)
{
  if (m_pending_metadata_path.isEmpty()
      || m_pending_metadata_path != relativePath)
  {
    return false;
  }
  m_pending_metadata_path.clear();
  return true;
}

bool AOLayer::lookup_cached_animation(const QString &key,
                                       SpriteAnimation &animation)
{
  Q_UNUSED(key);
  Q_UNUSED(animation);
  return false;
}

void AOLayer::cache_decoded_animation(const QString &key,
                                      const SpriteAnimation &animation)
{
  Q_UNUSED(key);
  Q_UNUSED(animation);
}

bool CharLayer::lookup_cached_animation(const QString &key,
                                        SpriteAnimation &animation)
{
  return characterAnimationCache().lookup(key, animation);
}

void CharLayer::cache_decoded_animation(const QString &key,
                                        const SpriteAnimation &animation)
{
  characterAnimationCache().store(key, animation, false);
}

bool CharLayer::prepare_animation(const SpriteAnimationRequest &request)
{
  if (request.filePath.isEmpty())
    return false;

  const QString key = animationCacheKey(request);
  if (characterAnimationCache().contains(key))
    return false;
  if (m_prepare_watchers.value(key))
    return true;

  auto *watcher = new QFutureWatcher<SpriteAnimation>(this);
  m_prepare_watchers.insert(key, watcher);
  connect(watcher, &QFutureWatcher<SpriteAnimation>::finished, this,
          [this, watcher, key] {
            if (m_prepare_watchers.value(key) != watcher) {
              watcher->deleteLater();
              return;
            }
            m_prepare_watchers.remove(key);
            const SpriteAnimation animation = watcher->result();
            watcher->deleteLater();
            if (animation.isValid())
              characterAnimationCache().store(key, animation, true);
            emit animationPrepared();
          });
  watcher->setFuture(QtConcurrent::run(thread_pool, &loadSpriteAnimation, request));
  return true;
}

void CharLayer::clear_animation_cache()
{
  characterAnimationCache().clear();
}

void CharLayer::trim_animation_cache()
{
  characterAnimationCache().trim();
}

void AOLayer::schedule_playback_failed()
{
  const quint64 failed_generation = m_playback_generation;
  QTimer::singleShot(0, this, [this, failed_generation] {
    if (failed_generation == m_playback_generation)
      on_playback_failed();
  });
}

void AOLayer::start_playback(QString p_image)
{
  if (p_image == "") {
    this->kill();
    schedule_playback_failed();
    return;
  }

  this->show();
  m_show_when_ready = true;
  if (!Options::getInstance().continuousPlaybackEnabled()) {
    continuous = false;
    force_continuous = true;
  }

  if ((last_path == p_image && !force_continuous) || p_image.isEmpty()) {
    return;
  }

#ifdef DEBUG_MOVIE
  actual_time.restart();
#endif
  ++m_playback_generation;
  m_loading = true;
  m_play_when_ready = false;
  this->freeze();
  movie_frames.clear();
  movie_delays.clear();
  QString scaling_override =
      ao_app->read_design_ini("scaling", p_image + ".ini");
  if (scaling_override != "")
    transform_mode = ao_app->get_scaling(scaling_override);
  QString stretch_override =
      ao_app->read_design_ini("stretch", p_image + ".ini");
  if (stretch_override != "")
    stretch = stretch_override.startsWith("true");

  m_load_continuous = continuous;
  m_load_frame = frame;
  last_path = p_image;

  SpriteAnimationRequest request;
  request.filePath = p_image;
  request.width = f_w;
  request.height = f_h;
  request.stretch = stretch;
  request.flipped = m_flipped;
  request.transformationMode = transform_mode;
  m_loading_key = animationCacheKey(request);

  SpriteAnimation cached;
  if (lookup_cached_animation(m_loading_key, cached)) {
    apply_loaded_animation(cached);
    return;
  }

  auto *watcher = new QFutureWatcher<SpriteAnimation>(this);
  m_frame_watcher = watcher;
  const quint64 generation = m_playback_generation;
  connect(watcher, &QFutureWatcher<SpriteAnimation>::finished, this,
          [this, watcher, generation] {
            finish_frame_load(watcher, generation);
          });
  watcher->setFuture(QtConcurrent::run(thread_pool, &loadSpriteAnimation, request));
}

void AOLayer::finish_frame_load(QFutureWatcher<SpriteAnimation> *watcher,
                                quint64 generation)
{
  if (generation != m_playback_generation || watcher != m_frame_watcher) {
    watcher->deleteLater();
    return;
  }

  m_frame_watcher = nullptr;
  const SpriteAnimation animation = watcher->result();
  watcher->deleteLater();
  if (animation.isValid() && !m_loading_key.isEmpty())
    cache_decoded_animation(m_loading_key, animation);
  apply_loaded_animation(animation);
}

void AOLayer::apply_loaded_animation(const SpriteAnimation &animation)
{
  m_loading = false;
  if (!animation.isValid()) {
    qWarning() << "AOLayer: Unable to load" << last_path
               << animation.errorString;
    kill();
    schedule_playback_failed();
    return;
  }

  movie_frames = animation.frames;
  movie_delays = animation.delays;
  last_max_frames = max_frames;
  max_frames = movie_frames.size();
  if (animation.loopCount == 0 && max_frames > 1) {
    play_once = true;
  }

  continuous = m_load_continuous;
  if (!continuous || max_frames != last_max_frames || m_load_frame < 0
      || m_load_frame >= max_frames) {
    frame = 0;
    continuous = false;
  }
  else {
    frame = m_load_frame;
  }

  on_animation_ready();
  if (m_show_when_ready) {
    this->show();
    set_frame(movie_frames.at(frame));
    if (max_frames <= 1) {
      duration = static_duration;
    }
    if (duration > 0 && cull_image) {
      shfx_timer->start(duration);
    }
  }

  if (m_play_when_ready && m_show_when_ready) {
    m_play_when_ready = false;
    play();
  }
  else if (!m_show_when_ready) {
    m_play_when_ready = false;
  }

#ifdef DEBUG_MOVIE
  qDebug() << "[AOLayer::start_playback] Max frames:" << max_frames
           << "Setting image to" << last_path
           << "Time taken to process image:" << actual_time.elapsed();
  actual_time.restart();
#endif
}

void AOLayer::on_animation_ready()
{
}

void AOLayer::on_playback_failed()
{
}

void CharLayer::play()
{
  if (isLoading()) {
    AOLayer::play();
    return;
  }
  if (max_frames <= 1) {
    if (play_once) {
      preanim_timer->start(qMax(0, duration));
    }
    return;
  }
  play_frame_effect(frame);
  AOLayer::play();
}

void AOLayer::play()
{
  if (m_loading) {
    m_play_when_ready = true;
    return;
  }
  if (max_frames <= 1) {
    if (play_once) {
      if (duration > 0)
        ticker->start(duration);
      else
        preanim_done();
    }
    else
      this->freeze();
  }
  else {
    if (frame < 0 || frame >= movie_delays.size()) {
      freeze();
      return;
    }
    ticker->start(this->get_frame_delay(movie_delays[frame]));
  }
}

void AOLayer::set_play_once(bool p_play_once) { play_once = p_play_once; }
void AOLayer::set_cull_image(bool p_cull_image) { cull_image = p_cull_image; }
void AOLayer::set_static_duration(int p_static_duration)
{
  static_duration = p_static_duration;
}
void AOLayer::set_max_duration(int p_max_duration)
{
  max_duration = p_max_duration;
}

void CharLayer::load_effects()
{
  movie_effects.clear();
  if (max_frames <= 1)
    return;
  movie_effects.resize(max_frames);
  for (int e_frame = 0; e_frame < max_frames; ++e_frame) {
    QString effect = ao_app->get_screenshake_frame(m_char, m_emote, e_frame);
    if (effect != "") {
      movie_effects[e_frame].append("shake");
    }

    effect = ao_app->get_flash_frame(m_char, m_emote, e_frame);
    if (effect != "") {
      movie_effects[e_frame].append("flash");
    }

    effect = ao_app->get_sfx_frame(m_char, m_emote, e_frame);
    if (effect != "") {
      movie_effects[e_frame].append("sfx^" + effect);
    }
  }
}

void CharLayer::load_network_effects()
{
  movie_effects.clear();
  if (max_frames <= 1)
    return;
  movie_effects.resize(max_frames);
  // Order is important!!!
  QStringList effects_list = {"shake", "flash", "sfx^"};

  // Determines which list is smaller - effects_list or network_strings - and
  // uses it as basis for the loop. This way, incomplete network_strings would
  // still be parsed, and excess/unaccounted for networked information is
  // omitted.
  int effects_size = qMin(effects_list.size(), network_strings.size());

  for (int i = 0; i < effects_size; ++i) {
    QString netstring = network_strings.at(i);
    QStringList emote_splits = netstring.split("^");
    for (const QString &emote : emote_splits) {
      QStringList parsed = emote.split("|");
      if (parsed.size() <= 0 || parsed.at(0) != m_emote)
        continue;
      foreach (QString frame_data, parsed) {
        QStringList frame_split = frame_data.split("=");
        if (frame_split.size() <=
            1) // We might still be hanging at the emote itself (entry 0).
          continue;
        int f_frame = frame_split.at(0).toInt();
        if (f_frame >= max_frames || f_frame < 0) {
          qWarning() << "out of bounds" << effects_list[i] << "frame"
                   << f_frame << "out of" << max_frames << "for" << m_emote;
          continue;
        }
        QString f_data = frame_split.at(1);
        if (f_data != "") {
          QString effect = effects_list[i];
          if (effect == "sfx^") // Currently the only frame result that feeds us
                                // data, let's yank it in.
            effect += f_data;
#ifdef DEBUG_MOVIE
          qDebug() << "[CharLayer::load_network_effects]" << effect << f_data << "frame" << f_frame << "for"
                   << m_emote;
#endif
          movie_effects[f_frame].append(effect);
        }
      }
    }
  }
}

void CharLayer::play_frame_effect(int p_frame)
{
  if (p_frame < 0 || p_frame >= movie_effects.size()) {
    qWarning() << "Attempted to play a frame effect outside movie_effects";
    return;
  }
  if (p_frame < max_frames) {
    foreach (QString effect, movie_effects[p_frame]) {
      if (effect == "shake") {
        emit shake();
#ifdef DEBUG_MOVIE
        qDebug() << "[CharLayer::play_frame_effect] Attempting to play shake on frame" << frame;
#endif
      }

      if (effect == "flash") {
        emit flash();
#ifdef DEBUG_MOVIE
        qDebug() << "[CharLayer::play_frame_effect] Attempting to play flash on frame" << frame;
#endif
      }

      if (effect.startsWith("sfx^")) {
        QString sfx = effect.section("^", 1);
        emit play_sfx(sfx);
#ifdef DEBUG_MOVIE
        qDebug() << "[CharLayer::play_frame_effect] Attempting to play sfx" << sfx << "on frame" << frame;
#endif
      }
    }
  }
}

void AOLayer::stop()
{
  // for all intents and purposes, stopping is the same as hiding. at no point
  // do we want a frozen gif to display
  m_play_when_ready = false;
  m_show_when_ready = false;
  this->freeze();
  this->hide();
  this->clear();
  shfx_timer->stop();
}

void AOLayer::stop_animation()
{
  m_play_when_ready = false;
  m_show_when_ready = false;
  this->freeze();
  shfx_timer->stop();
}

void AOLayer::freeze()
{
  // aT nO pOiNt Do We WaNt A fRoZeN gIf To DiSpLaY
  ticker->stop();
  preanim_timer->stop();
}

void AOLayer::kill()
{
  // used for when we want to ensure a file is loaded anew
  ++m_playback_generation;
  m_loading = false;
  m_frame_watcher = nullptr;
  this->stop();
  this->clear();
  movie_frames.clear();
  movie_delays.clear();
  last_max_frames = max_frames;
  max_frames = 0;
  last_path = "";
}

void CharLayer::movie_ticker()
{
  AOLayer::movie_ticker();
  if (frame >= 0 && frame < movie_effects.size()) {
    play_frame_effect(frame);
  }
}

void AOLayer::movie_ticker()
{
  if (max_frames <= 0 || movie_frames.isEmpty()) {
    freeze();
    return;
  }

  ++frame;
  if (frame >= max_frames) {
    if (play_once) {
      if (cull_image)
        this->stop();
      else
        this->freeze();
      preanim_done();
      return;
    }
    else
      frame = 0;
  }
  if (frame >= movie_frames.size() || frame >= movie_delays.size()) {
    freeze();
    return;
  }
#ifdef DEBUG_MOVIE
  qDebug() << "[AOLayer::movie_ticker] Frame:" << frame << "Delay:" << movie_delays[frame]
           << "Actual time taken from last frame:" << actual_time.restart()
           << "Animation name:" << last_path;
#endif
  this->set_frame(movie_frames.at(frame));
  ticker->setInterval(this->get_frame_delay(movie_delays.at(frame)));
}

void CharLayer::preanim_done()
{
  if (is_preanim)
    AOLayer::preanim_done();
  else
    return;
}

void AOLayer::preanim_done()
{
  ticker->stop();
  preanim_timer->stop();
  emit done();
}

void AOLayer::shfx_timer_done()
{
  this->stop();
#ifdef DEBUG_MOVIE
  qDebug() << "shfx timer signaled done";
#endif
  // signal connected to courtroom object, let it figure out what to do
  emit done();
}

void AOLayer::invert() {
  QImage image = this->pixmap().toImage();
  image.invertPixels(QImage::InvertRgb);
  this->setPixmap(QPixmap::fromImage(image));
}

void AOLayer::fade(bool in, int duration)
{
    QEasingCurve easing = in ? QEasingCurve::OutQuad : QEasingCurve::InQuad;
  
    QGraphicsOpacityEffect* fade = new QGraphicsOpacityEffect(this);
    this->setGraphicsEffect(fade);
    QPropertyAnimation* fade_anim = new QPropertyAnimation(fade, "opacity");
    fade_anim->setDuration(duration);
    fade_anim->setStartValue(in ? 0 : 1);
    fade_anim->setEndValue(in ? 1 : 0);
    fade_anim->setEasingCurve(easing);
    fade_anim->start(QPropertyAnimation::DeleteWhenStopped);
    if (in) {
      connect(fade_anim, SIGNAL(finished()), this, SLOT(fadein_finished()));
    }
    else {
      connect(fade_anim, SIGNAL(finished()), this, SLOT(fadeout_finished()));
    }
}

void AOLayer::fadeout_finished() {}

void AOLayer::fadein_finished() {}

void BackgroundLayer::fadein_finished() {emit hide_void();}
