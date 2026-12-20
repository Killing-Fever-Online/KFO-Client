#include "aoapplication.h"
#include "courtroom.h"
#include "file_functions.h"
#include "mount_manager.h"
#include "options.h"
#include "webcache.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStringBuilder>

#ifdef BASE_OVERRIDE
#include "base_override.h"
#endif

// this is a quite broad generalization
// the most common OSes(mac and windows) are _usually_ case insensitive
// however, there do exist mac installations with case sensitive filesystems
// in that case, define CASE_SENSITIVE_FILESYSTEM and compile on a mac
#if (defined(LINUX) || defined(__linux__))
#define CASE_SENSITIVE_FILESYSTEM
#endif

static bool is_power_2(unsigned int n) {
  unsigned int r = 0;
  while (n) {
    r += n & 1;
    n >>= 1;
  }
  return r == 1;
}

namespace {
// Separates the VPath from its requested suffix list (and each suffix from the
// next) inside the lookup cache key. Chosen because it cannot appear in a
// normal path.
const QChar kPathCacheSeparator(0x1f);

QString make_lookup_cache_key(const VPath &vpath, const QStringList &suffixes)
{
  return vpath.toQString() + kPathCacheSeparator +
         suffixes.join(kPathCacheSeparator);
}
} // namespace

VPath AOApplication::get_theme_path(QString p_file, QString p_theme)
{
  if (p_theme == "")
      p_theme = Options::getInstance().theme();
  return VPath("themes/" + p_theme + "/" + p_file);
}

VPath AOApplication::get_character_path(QString p_char, QString p_file)
{
  return VPath("characters/" + p_char + "/" + p_file);
}

QVector<VPath> AOApplication::get_emote_paths(QString p_filename, QString p_charname, bool p_is_preanim)
{
  QString p_prefix = "";
  if (p_filename.left(3) == "(a)" || p_filename.left(3) == "(b)") { // if we are playing an idle or talking animation
    p_prefix = p_filename.left(3); // separate the prefix from the emote name
    p_filename = p_filename.mid(3, -1);
  }
  else if (p_is_preanim || p_filename.left(3) == "(c)") { // else if we are playing a preanim or postanim
    if (p_filename.left(3) == "(c)") { // if we are playing a postanim
      p_prefix = "(c)"; // separate the prefix from the emote name
      p_filename = p_filename.mid(3, -1);
    }
  }
  QVector<VPath> pathlist = { // cursed character path resolution vector
    get_character_path(
        p_charname, p_prefix + p_filename), // Default path
    get_character_path(
        p_charname,
        p_prefix + "/" + p_filename), // Path check if it's categorized
                                      // into a folder
    get_character_path(
        p_charname,
        p_filename), // Just use the non-prefixed image, animated or not
    VPath(p_filename), // The path by itself after the above fail
    get_theme_path("placeholder"), // Theme placeholder path
    get_theme_path(
        "placeholder", default_theme)};

  return pathlist;
}

VPath AOApplication::get_misc_path(QString p_misc, QString p_file)
{
  return VPath("misc/" + p_misc + "/" + p_file);
}

VPath AOApplication::get_sounds_path(QString p_file)
{
  return VPath("sounds/general/" + p_file);
}

VPath AOApplication::get_music_path(QString p_song)
{
  if (p_song.startsWith("http")) {
    return VPath(p_song); // url
  }
  return VPath("sounds/music/" + p_song);
}

VPath AOApplication::get_background_path(QString p_file)
{
  if (courtroom_constructed) {
    if (p_file.startsWith("overlays/")){
      return VPath(p_file);
    }else{
      return VPath("background/" + w_courtroom->get_current_background() + "/" + p_file);
    }
  }
  return get_default_background_path(p_file);
}

VPath AOApplication::get_default_background_path(QString p_file)
{
  return VPath("background/default/" + p_file);
}

QString AOApplication::get_pos_path(const QString& pos, const bool desk)
{
  // DRO-style positions.ini declares exact filenames. When the requested key
  // exists, use it verbatim instead of guessing extensions. Missing keys and
  // missing positions.ini files fall back to the legacy resolution below.
  const QString suffix = desk ? "front" : "back";
  const QString override =
      read_design_ini(pos + "/" + suffix, get_background_path("positions.ini"));
  if (!override.isEmpty())
  {
    // The server can still dictate a desk overlay.
    if (desk)
    {
      const QString server_overlay = get_pos_server_overlay(pos);
      if (!server_overlay.isEmpty())
      {
        return server_overlay;
      }
    }
    return get_background_path(override).toQString();
  }

  return get_old_pos_path(pos, desk);
}

QVector<VPath> AOApplication::get_pos_server_overlay_paths(const QString &pos)
{
  if (w_courtroom == nullptr || w_courtroom->server_overlay.isEmpty())
  {
    return {};
  }

  return {
      get_background_path(w_courtroom->server_overlay),
      VPath("overlays/" + w_courtroom->server_overlay + "/" + pos),
      VPath("overlays/" + w_courtroom->server_overlay)};
}

QString AOApplication::get_pos_server_overlay(const QString &pos)
{
  QString result;
  for (const VPath &path : get_pos_server_overlay_paths(pos))
  {
    if (!get_image_suffix(path).isEmpty())
    {
      result = path.toQString();
    }
  }
  return result;
}

QVector<AOApplication::LegacyPosPaths>
AOApplication::get_legacy_pos_paths(const QString &pos, bool default_folder)
{
  QVector<LegacyPosPaths> result;
  const auto path_for = [this, default_folder](const QString &file) {
    return default_folder ? get_default_background_path(file)
                          : get_background_path(file);
  };
  const auto append = [&result, &path_for](const QString &back,
                                                 const QString &desk) {
    result.append({back, desk, path_for(back), path_for(desk)});
  };

  append("wit", "wit_overlay");
  append("witnessempty", "stand");

  if (pos == "def")
    append("defenseempty", "defensedesk");
  else if (pos == "pro")
    append("prosecutorempty", "prosecutiondesk");
  else if (pos == "jud")
    append("judgestand", "judgedesk");
  else if (pos == "hld")
    append("helperstand", "helperdesk");
  else if (pos == "hlp")
    append("prohelperstand", "prohelperdesk");
  else if (pos == "jur")
    append("jurystand", "jurydesk");
  else if (pos == "sea")
    append("seancestand", "seancedesk");

  if (!pos.isEmpty())
  {
    append(pos, pos + "_overlay");
  }
  return result;
}

QString AOApplication::get_old_pos_path(const QString& pos, const bool desk)
{
  const QVector<LegacyPosPaths> candidates = get_legacy_pos_paths(pos);
  LegacyPosPaths selected = candidates.first();
  for (const LegacyPosPaths &candidate : candidates)
  {
    if (file_exists(get_image_suffix(candidate.back)))
    {
      selected = candidate;
    }
  }

  QString f_background = selected.back_name;
  QString f_desk_image = selected.desk_name;

  // Special desk handling
  QString desk_override = read_design_ini("overlays/" + f_background, get_background_path("design.ini"));
  if (!desk_override.isEmpty())
  {
    f_desk_image = desk_override;
  }

  // Server dictates to override our overlay
  const QString server_overlay = get_pos_server_overlay(pos);
  if (!server_overlay.isEmpty())
  {
    f_desk_image = server_overlay;
  }

  if (desk)
  {
    // get_pos_server_overlay already returns a complete relative path.
    if (f_desk_image.startsWith("overlays/") ||
        f_desk_image.startsWith("background/"))
    {
      return f_desk_image;
    }
    return get_background_path(f_desk_image).toQString();
  }
  return get_background_path(f_background).toQString();
}

QVector<VPath> AOApplication::get_pos_paths(const QString &pos, bool desk)
{
  QVector<VPath> result;
  QSet<QString> seen;
  const auto append = [&result, &seen](const VPath &path) {
    const QString value = path.toQString();
    if (value.isEmpty())
    {
      return;
    }
    const QString key = QDir::cleanPath(value).toLower();
    if (seen.contains(key))
    {
      return;
    }
    seen.insert(key);
    result.append(path);
  };

  append(VPath(get_pos_path(pos, desk)));

  if (desk)
  {
    const QVector<VPath> overlays = get_pos_server_overlay_paths(pos);
    for (auto it = overlays.crbegin(); it != overlays.crend(); ++it)
    {
      append(*it);
    }
  }

  for (bool default_folder : {false, true})
  {
    const QVector<LegacyPosPaths> candidates =
        get_legacy_pos_paths(pos, default_folder);
    for (auto it = candidates.crbegin(); it != candidates.crend(); ++it)
    {
      append(desk ? it->desk : it->back);
    }
  }
  return result;
}


VPath AOApplication::get_evidence_path(QString p_file)
{
  return VPath("evidence/" + p_file);
}

QString AOApplication::get_local_evidence_path(const QString &p_file)
{
  if (p_file.isEmpty())
  {
    return {};
  }
  if (QFileInfo(p_file).isAbsolute())
  {
    return file_exists(p_file) ? p_file : QString{};
  }

  QStringList bases = m_mounts->resolvedMountPaths();
  bases.prepend(get_base_path());
  std::reverse(bases.begin(), bases.end());
  const VPath evidence_path = get_evidence_path(p_file);
  for (const QString &base : bases)
  {
    const QDir baseDir(base);
    const QString basePath = QDir::cleanPath(baseDir.absolutePath());
    QString path = QDir::cleanPath(
        baseDir.absoluteFilePath(evidence_path.toQString()));
    if (path != basePath && !path.startsWith(basePath + "/"))
    {
      continue;
    }
    path = get_case_sensitive_path(path);
    if (file_exists(path))
    {
      return path;
    }
  }
  return {};
}

QString AOApplication::get_evidence_image_path(const QString &p_file,
                                                QString *pendingPath)
{
  if (pendingPath != nullptr)
  {
    pendingPath->clear();
  }
  if (p_file.isEmpty())
  {
    return {};
  }

  // Evidence buttons also accept an already-resolved absolute local path.
  if (QFileInfo(p_file).isAbsolute())
  {
    return file_exists(p_file) ? p_file : QString{};
  }

  const VPath evidence_path = get_evidence_path(p_file);
  QString resolved = get_real_path(evidence_path);
  if (!resolved.isEmpty() || !webcache()->remoteAssetsActive())
  {
    return resolved;
  }

  const QString pending = webcache()->requestExact(evidence_path.toQString());
  if (pendingPath != nullptr)
  {
    *pendingPath = pending;
  }

  // requestExact returns an empty path for an already-cached file as well as
  // for a failed request. Re-resolve so cached images remain usable.
  return get_real_path(evidence_path);
}

QVector<VPath> AOApplication::get_asset_paths(QString p_element, QString p_theme, QString p_subtheme, QString p_default_theme, QString p_misc, QString p_character, QString p_placeholder)
{
    QVector<VPath> pathlist;
    if (p_character != "")
      pathlist += get_character_path(p_character, p_element); // Character folder
    if (p_misc != "" && p_theme != "" && p_subtheme != "")
      pathlist += get_theme_path("misc/" + p_misc + "/" + p_element, p_theme + "/" + p_subtheme); // Subtheme misc path
    if (p_misc != "" && p_theme != "")
      pathlist += get_theme_path("misc/" + p_misc + "/" + p_element, p_theme); // Theme misc path
    if (p_theme != "" && p_subtheme != "")
      pathlist += get_theme_path(p_element, p_theme + "/" + p_subtheme); // Subtheme path
    if (p_misc != "")
      pathlist += get_misc_path(p_misc, p_element); // Base misc path
    if (p_theme != "")
      pathlist += get_theme_path(p_element, p_theme); // Theme path
    if (p_default_theme != "")
      pathlist += get_theme_path(p_element, p_default_theme); // Default theme path
    pathlist += VPath(p_element); // The path by itself
    if (p_misc != "default")
      pathlist += get_misc_path("default", p_element);
    if (p_placeholder != "" && p_theme != "")
      pathlist += get_theme_path(p_placeholder, p_theme); // Placeholder path
    if (p_placeholder != "" && p_default_theme != "")
      pathlist += get_theme_path(p_placeholder, p_default_theme); // Default placeholder path
    return pathlist;
}

void AOApplication::requestExactPaths(const QVector<VPath> &pathlist)
{
  if (!webcache()->remoteAssetsActive())
  {
    return;
  }
  for (const VPath &path : pathlist)
  {
    if (!webcache()->requestExact(path.toQString()).isEmpty())
    {
      return;
    }
  }
}

QString AOApplication::get_asset_path(QVector<VPath> pathlist)
{
  QVector<VPath> missing_paths;
  for (const VPath &p : pathlist) {
      QString path = get_real_path(p);
      if (!path.isEmpty()) {
          return path;
      }
      missing_paths.append(p);
  }
  requestExactPaths(missing_paths);
  return QString();
}

QString AOApplication::get_image_path(QVector<VPath> pathlist, bool static_image)
{
  for (const VPath &p : pathlist) {
      QString path = get_image_suffix(p, static_image);
      if (!path.isEmpty()) {
          return path;
      }
  }
  return QString();
}

QString AOApplication::get_sfx_path(QVector<VPath> pathlist)
{
  for (const VPath &p : pathlist) {
      QString path = get_sfx_suffix(p);
      if (!path.isEmpty()) {
          return path;
      }
  }
  return QString();
}

QString AOApplication::get_config_value(QString p_identifier, QString p_config, QString p_theme, QString p_subtheme, QString p_default_theme, QString p_misc)
{
  QString path;
  const auto paths = get_asset_paths(p_config, p_theme, p_subtheme, p_default_theme, p_misc);
  QVector<VPath> missing_paths;
  for (const VPath &p : paths) {
    path = get_real_path(p);
    if (path.isEmpty()) {
      missing_paths.append(p);
      continue;
    }

    QVariant value;
    if (!ini_cache.contains(path)) {
      QSettings settings = QSettings(path, QSettings::IniFormat);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
      settings.setIniCodec("UTF-8");
#endif
      QMap<QString, QVariant> map;
      foreach (QString key, settings.allKeys()) {
        map[key] = settings.value(key);
      }
      ini_cache[path] = map;
    }
    value = ini_cache[path][p_identifier];
    if (value.type() == QVariant::StringList) {
      return value.toStringList().join(",");
    }
    else if (!value.isNull()) {
      return value.toString();
    }
  }
  requestExactPaths(missing_paths);
  return "";
}

QString AOApplication::get_asset(QString p_element, QString p_theme, QString p_subtheme, QString p_default_theme, QString p_misc, QString p_character, QString p_placeholder)
{
  QString ret = get_asset_path(get_asset_paths(p_element, p_theme, p_subtheme, p_default_theme, p_misc, p_character, p_placeholder));
  if (ret.isEmpty()) {
    qWarning().nospace() << "could not find asset " << p_element
                         << " (theme = " << p_theme
                         << ", misc = " << p_misc
                         << ", char = " << p_character << ")";
  }
  return ret;
}

QString AOApplication::get_image(QString p_element, QString p_theme, QString p_subtheme, QString p_default_theme, QString p_misc, QString p_character, QString p_placeholder,
                                 bool static_image)
{
  QString ret = get_image_path(get_asset_paths(p_element, p_theme, p_subtheme, p_default_theme, p_misc, p_character, p_placeholder), static_image);
  if (ret.isEmpty()) {
    qWarning().nospace() << "could not find image " << p_element
                         << " (theme = " << p_theme
                         << ", misc = " << p_misc
                         << ", char = " << p_character
                         << ", static = " << static_image << ")";
  }
  return ret;
}

QVector<VPath> AOApplication::get_sfx_paths(QString p_sfx, QString p_misc, QString p_character)
{
  const QVector<VPath> sound_paths =
      get_asset_paths("sounds/" + p_sfx, Options::getInstance().theme(),
                      Options::getInstance().subTheme(), default_theme, p_misc,
                      p_character);
  const QVector<VPath> direct_paths =
      get_asset_paths(p_sfx, Options::getInstance().theme(),
                      Options::getInstance().subTheme(), default_theme, p_misc,
                      p_character);

  QVector<VPath> pathlist;
  QSet<QString> seen;
  const auto append = [&pathlist, &seen](const VPath &path) {
    const QString key = QDir::cleanPath(path.toQString()).toLower();
    if (!seen.contains(key))
    {
      seen.insert(key);
      pathlist.append(path);
    }
  };

  // Keep character and selected-misc priorities aligned across both forms.
  const int count = qMax(sound_paths.size(), direct_paths.size());
  for (int i = 0; i < count; ++i)
  {
    if (i < sound_paths.size())
      append(sound_paths[i]);
    if (i < direct_paths.size())
      append(direct_paths[i]);
  }
  append(get_sounds_path(p_sfx));
  return pathlist;
}

QString AOApplication::get_sfx(QString p_sfx, QString p_misc, QString p_character)
{
  QString ret = get_sfx_path(get_sfx_paths(p_sfx, p_misc, p_character));
  if (ret.isEmpty()) {
    qWarning().nospace() << "could not find sfx " << p_sfx
                         << " (char = " << p_character
                         << ", misc = " << p_misc << ")";
  }
  return ret;
}

QString AOApplication::download_sfx(QString p_sfx, QString p_misc, QString p_character)
{
  return download_audio_asset(get_sfx_paths(p_sfx, p_misc, p_character),
                              AssetClass::Sfx);
}

QString AOApplication::download_audio_asset(const QVector<VPath> &pathlist,
                                            AssetClass assetClass)
{
  if (!webcache()->remoteAssetsActive())
  {
    return QString();
  }

  for (const VPath &path : pathlist)
  {
    if (!get_sfx_suffix(path).isEmpty())
    {
      return QString();
    }

    const QString lowerPath =
        webcache()->requestAsset(assetClass, path.toQString());
    if (!lowerPath.isEmpty())
    {
      return lowerPath;
    }
  }

  return QString();
}

QString AOApplication::get_case_sensitive_path(QString p_file)
{
#ifdef CASE_SENSITIVE_FILESYSTEM
  // make sure to replace windows \ with /
  p_file.replace("\\", "/");
  // first, check to see if it's actually there (also serves as base case for
  // recursion)
  QFileInfo file(p_file);
  QString file_basename = file.fileName();
  if (exists(p_file))
    return p_file;


  QString file_parent_dir = get_case_sensitive_path(file.absolutePath());

  // second, does it exist in the new parent dir?
  if (exists(file_parent_dir + "/" + file_basename))
    return file_parent_dir + "/" + file_basename;

  // last resort, dirlist parent dir and find case insensitive match

  if (!dir_listing_exist_cache.contains(file_parent_dir)) {
    const QStringList files = QDir(file_parent_dir).entryList();
    for (const QString &file : files) {
      dir_listing_cache.insert(file_parent_dir % QChar('/') % file.toLower(), file);
    }
    dir_listing_exist_cache.insert(file_parent_dir);
  }
  const QString found_file = dir_listing_cache.value(
        file_parent_dir % QChar('/') % file_basename.toLower());

  if (!found_file.isEmpty()) {
    return file_parent_dir + "/" + found_file;
  }

  // if nothing is found, let the caller handle the missing file
  return file_parent_dir + "/" + file_basename;
#else
  return p_file;
#endif
}

QString AOApplication::get_real_path(const VPath &vpath,
                                     const QStringList &suffixes) {
  const QString cache_key = make_lookup_cache_key(vpath, suffixes);

  // Positive and negative results are both cached: once an asset has been
  // looked up, resolving it again is pure memory work.
  const auto cached = asset_lookup_cache.constFind(cache_key);
  if (cached != asset_lookup_cache.constEnd())
    return cached.value();

  if (asset_missing_cache.contains(cache_key))
    return QString();

  // Cache miss; try all known mount paths
  QStringList bases = m_mounts->resolvedMountPaths();
  bases.prepend(get_base_path());
  // base
  // content 1
  // content 2

  // We search last to first
  std::reverse(bases.begin(), bases.end());

  // content 2
  // content 1
  // base
  for (const QString &base : bases) {
    QDir baseDir(base);
    const QString basePath = baseDir.absolutePath();
    for (const QString &suffix : suffixes) {
      QString path = baseDir.absoluteFilePath(vpath.toQString() + suffix);
      if (!path.startsWith(basePath)) {
        qWarning() << "invalid path" << path << "(path is outside vfs)";
        break;
      }
      path = get_case_sensitive_path(path);
      if (exists(path)) {
        asset_lookup_cache.insert(cache_key, path);
        unsigned int cache_size = asset_lookup_cache.size();
        if (is_power_2(cache_size))
          qDebug() << "lookup cache has reached" << cache_size << "entries";
        return path;
      }
    }
  }

  if (m_webcache->remoteAssetsActive())
  {
    QString cached = m_webcache->getCachedPath(vpath.toQString(), suffixes);
    if (!cached.isEmpty())
    {
      return cached;
    }
  }

  // Not found in mount paths; check if the file is remote
  QString remotePath = vpath.toQString();
  if (remotePath.startsWith("http:") || remotePath.startsWith("https:")) {
    asset_lookup_cache.insert(cache_key, remotePath);
    return remotePath;
  }

  // File or directory not found. Remember that, so that repeated page visits
  // do not rescan every mount for the same missing asset.
  asset_missing_cache.insert(cache_key);
  return QString();
}

void AOApplication::invalidate_lookup_cache() {
  asset_lookup_cache.clear();
  asset_missing_cache.clear();
  dir_listing_cache.clear();
  dir_listing_exist_cache.clear();
  ini_cache.clear();
}

// Lowercase path components (for local storage)
QString AOApplication::lowercasePath(const QString &path)
{
  QStringList components = path.split('/');
  QStringList result;
  for (const QString &component : components)
  {
    if (component.isEmpty())
    {
      continue;
    }
    result.append(component.toLower());
  }
  return result.join('/');
}

// URL-encode path for web requests (like webAO's encodeURI)
// Uses encodeURI-compatible encoding (preserves safe characters like ! ' ( ) *)
QString AOApplication::urlEncodePath(const QString &path)
{
  QStringList components = path.split('/');
  QStringList encoded;
  // Characters that encodeURI does NOT encode (excluding / which we handle via split)
  const QByteArray safeChars = ";,?:@&=+$-_.!~*'()#";
  for (const QString &component : components)
  {
    if (component.isEmpty())
    {
      continue;
    }
    QString percentEncoded = QUrl::toPercentEncoding(component, safeChars);
    encoded.append(percentEncoded);
  }
  return encoded.join('/');
}

void AOApplication::invalidate_cached_path(const VPath &vpath) {
  const QString path = vpath.toQString();
  // Drop everything cached for the containing folder, not just the exact
  // VPath: a downloaded file can change the result for its siblings and for
  // the folder itself. For a plain top-level name, only drop that VPath.
  const int slash = path.lastIndexOf(QLatin1Char('/'));
  const QString prefix = slash >= 0 ? path.left(slash + 1)
                                    : path + kPathCacheSeparator;

  for (auto it = asset_lookup_cache.begin(); it != asset_lookup_cache.end();) {
    if (it.key().startsWith(prefix))
      it = asset_lookup_cache.erase(it);
    else
      ++it;
  }

  for (auto it = asset_missing_cache.begin(); it != asset_missing_cache.end();) {
    if (it->startsWith(prefix))
      it = asset_missing_cache.erase(it);
    else
      ++it;
  }

  // A file may have just appeared in an existing directory, so the cached
  // case-sensitive directory listings can no longer be trusted.
  dir_listing_cache.clear();
  dir_listing_exist_cache.clear();
}
