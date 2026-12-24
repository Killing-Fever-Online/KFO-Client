#include "assetlookupcache.h"

#include "assetpath.h"

namespace {
constexpr char16_t kPathCacheSeparator = 0x1f;
}

AssetLookupCache::Lookup AssetLookupCache::lookup(const QString &vpath,
                                                  const QStringList &suffixes,
                                                  qint64 nowMs) const
{
  const QString key = AssetPath::makeLookupKey(vpath, suffixes);
  const auto found = m_found.constFind(key);
  if (found != m_found.constEnd()) {
    const FoundEntry &entry = found.value();
    if (entry.validUntilMs == 0 || nowMs <= entry.validUntilMs) {
      return {Lookup::State::Found, entry.path};
    }
  }
  if (m_missing.contains(key)) {
    return {Lookup::State::Missing, QString()};
  }
  return {};
}

void AssetLookupCache::storeFound(const QString &vpath,
                                  const QStringList &suffixes,
                                  const QString &path, qint64 validUntilMs)
{
  const QString key = AssetPath::makeLookupKey(vpath, suffixes);
  m_missing.remove(key);
  m_found.insert(key, {path, validUntilMs});
}

void AssetLookupCache::storeMissing(const QString &vpath,
                                    const QStringList &suffixes)
{
  const QString key = AssetPath::makeLookupKey(vpath, suffixes);
  m_found.remove(key);
  m_missing.insert(key);
}

void AssetLookupCache::invalidatePath(const QString &relativePath)
{
  const QString normalized = AssetPath::normalizeRelative(relativePath);
  if (normalized.isEmpty()) {
    return;
  }
  const QString prefix =
      AssetPath::invalidationPrefix(normalized, kPathCacheSeparator);

  for (auto it = m_found.begin(); it != m_found.end();) {
    if (it.key().startsWith(prefix, Qt::CaseInsensitive)) {
      it = m_found.erase(it);
    }
    else {
      ++it;
    }
  }
  for (auto it = m_missing.begin(); it != m_missing.end();) {
    if (it->startsWith(prefix, Qt::CaseInsensitive)) {
      it = m_missing.erase(it);
    }
    else {
      ++it;
    }
  }
}

void AssetLookupCache::clear()
{
  m_found.clear();
  m_missing.clear();
}

int AssetLookupCache::size() const
{
  return m_found.size() + m_missing.size();
}
