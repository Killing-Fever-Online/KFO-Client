#include "inifilecache.h"

#include <QFileInfo>
#include <QSettings>

namespace {
void normalizeSlashes(QString &key)
{
  key.replace('\\', '/');
  while (key.contains("//")) {
    key.replace("//", "/");
  }
  while (key.startsWith('/')) {
    key.remove(0, 1);
  }
  while (key.endsWith('/')) {
    key.chop(1);
  }
}
} // namespace

QString IniFileCache::normalizeKey(const QString &group, const QString &key)
{
  QString combined = key;
  if (!group.isEmpty()) {
    combined = group + "/" + key;
  }
  normalizeSlashes(combined);
  return combined.toLower();
}

const IniFileCache::Entry *IniFileCache::entry(const QString &path) const
{
  if (path.isEmpty()) {
    return nullptr;
  }

  const QFileInfo info(path);
  if (!info.exists() || !info.isFile()) {
    m_entries.remove(path);
    return nullptr;
  }

  const QDateTime modified = info.lastModified();
  const qint64 size = info.size();
  const auto cached = m_entries.constFind(path);
  if (cached != m_entries.constEnd()
      && cached.value().lastModified == modified
      && cached.value().size == size) {
    return &cached.value();
  }

  Entry parsed;
  parsed.lastModified = modified;
  parsed.size = size;

  QSettings settings(path, QSettings::IniFormat);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  settings.setIniCodec("UTF-8");
#endif
  parsed.fullKeys = settings.allKeys();
  parsed.groups = settings.childGroups();
  parsed.values.reserve(parsed.fullKeys.size());
  for (const QString &key : std::as_const(parsed.fullKeys)) {
    parsed.values.insert(key.toLower(), settings.value(key));
  }

  const auto inserted = m_entries.insert(path, std::move(parsed));
  return &inserted.value();
}

QVariant IniFileCache::value(const QString &path, const QString &group,
                             const QString &key) const
{
  const Entry *cached = entry(path);
  if (cached == nullptr) {
    return {};
  }
  return cached->values.value(normalizeKey(group, key));
}

QString IniFileCache::stringValue(const QString &path, const QString &group,
                                  const QString &key) const
{
  return value(path, group, key).value<QString>();
}

QStringList IniFileCache::allKeys(const QString &path,
                                  const QString &group) const
{
  const Entry *cached = entry(path);
  if (cached == nullptr) {
    return {};
  }
  if (group.isEmpty()) {
    return cached->fullKeys;
  }

  QString prefix = normalizeKey(group, QString());
  if (prefix.isEmpty()) {
    return cached->fullKeys;
  }
  prefix += '/';

  QStringList keys;
  for (const QString &key : cached->fullKeys) {
    if (key.startsWith(prefix, Qt::CaseInsensitive)) {
      keys.append(key.mid(prefix.size()));
    }
  }
  return keys;
}

QStringList IniFileCache::childGroups(const QString &path) const
{
  const Entry *cached = entry(path);
  return cached == nullptr ? QStringList() : cached->groups;
}

void IniFileCache::invalidate(const QString &path)
{
  m_entries.remove(path);
}

void IniFileCache::clear()
{
  m_entries.clear();
}
