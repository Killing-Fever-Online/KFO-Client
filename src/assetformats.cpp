#include "assetformats.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>

namespace {
struct ClassInfo {
  const char *key;
  const char *legacyKey;
  QStringList fallback;
  bool audioFallback;
};

const ClassInfo &classInfo(AssetClass assetClass)
{
  static const ClassInfo infos[] = {
      {"charicon_extensions", nullptr, {".png", ".webp"}, false},
      {"emote_extensions", nullptr, {".webp", ".apng", ".gif", ".png"}, false},
      {"emotions_extensions", nullptr, {".png", ".webp"}, false},
      {"background_extensions", nullptr, {".webp", ".apng", ".gif", ".png"}, false},
      {"sfx_extensions", nullptr, {".opus", ".mp3", ".wav", ".ogg"}, true},
      {"blips_extensions", "blip_extensions", {".opus", ".mp3", ".wav", ".ogg"}, true},
      {"music_extensions", nullptr, {".opus", ".mp3", ".wav", ".ogg"}, true},
  };
  return infos[static_cast<int>(assetClass)];
}

bool isKnownExtension(const QString &extension)
{
  static const QSet<QString> known = {
      ".png", ".webp", ".apng", ".gif", ".jpg", ".jpeg", ".avif",
      ".bmp", ".svg", ".opus", ".ogg", ".mp3", ".wav", ".mid",
      ".midi", ".mo3", ".xm", ".it", ".s3m", ".mod", ".mtm", ".umx",
      ".m4a", ".aac", ".flac"};
  return known.contains(extension);
}

QStringList cleanExtensions(const QJsonArray &array)
{
  QStringList result;
  for (const QJsonValue &value : array) {
    if (!value.isString()) {
      continue;
    }

    QString extension = value.toString().trimmed().toLower();
    if (extension.startsWith(".webp.")) {
      extension = ".webp";
    }
    if (!isKnownExtension(extension) || result.contains(extension)) {
      continue;
    }
    if (result.size() == 16) {
      break;
    }
    result.append(extension);
  }
  return result;
}
}

void AssetFormats::beginFetch()
{
  m_advertised.clear();
  m_state = ManifestState::Pending;
}

bool AssetFormats::loadManifest(const QByteArray &data)
{
  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    clearManifest();
    return false;
  }

  m_advertised.clear();
  const QJsonObject root = document.object();
  for (int i = 0; i <= static_cast<int>(AssetClass::Music); ++i) {
    const AssetClass assetClass = static_cast<AssetClass>(i);
    const ClassInfo &info = classInfo(assetClass);
    QJsonValue value = root.value(QLatin1String(info.key));
    if (value.isUndefined() && info.legacyKey != nullptr) {
      value = root.value(QLatin1String(info.legacyKey));
    }
    if (value.isUndefined()) {
      continue;
    }
    m_advertised.insert(assetClass,
                        value.isArray() ? cleanExtensions(value.toArray()) : QStringList());
  }

  m_state = ManifestState::Manifest;
  return true;
}

void AssetFormats::clearManifest()
{
  m_advertised.clear();
  m_state = ManifestState::NoManifest;
}

AssetFormats::ManifestState AssetFormats::manifestState() const
{
  return m_state;
}

QStringList AssetFormats::formats(AssetClass assetClass) const
{
  const ClassInfo &info = classInfo(assetClass);
  if (m_state == ManifestState::Pending) {
    return {};
  }
  if (m_state == ManifestState::NoManifest) {
    return info.fallback;
  }
  if (m_advertised.contains(assetClass)) {
    return m_advertised.value(assetClass);
  }
  return info.audioFallback ? info.fallback : QStringList();
}

QStringList AssetFormats::candidates(const QString &relativePath,
                                     AssetClass assetClass) const
{
  if (relativePath.isEmpty()) {
    return {};
  }

  const int lastSlash = relativePath.lastIndexOf('/');
  if (relativePath.lastIndexOf('.') > lastSlash) {
    return {relativePath};
  }

  QStringList result;
  const QStringList extensions = formats(assetClass);
  result.reserve(extensions.size());
  for (const QString &extension : extensions) {
    result.append(relativePath + extension);
  }
  return result;
}
