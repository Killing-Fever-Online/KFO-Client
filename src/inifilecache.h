#ifndef INIFILECACHE_H
#define INIFILECACHE_H

#include <QDateTime>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariant>

// Parses each INI file once and answers group/key lookups from memory with the
// same key semantics QSettings uses (case-insensitive keys, '/' separators).
class IniFileCache {
public:
  QVariant value(const QString &path, const QString &group,
                 const QString &key) const;
  QString stringValue(const QString &path, const QString &group,
                      const QString &key) const;
  // Keys relative to group (or full keys when group is empty), in the order
  // QSettings::allKeys() returns them.
  QStringList allKeys(const QString &path, const QString &group = {}) const;
  QStringList childGroups(const QString &path) const;
  void invalidate(const QString &path);
  void clear();

private:
  struct Entry {
    QDateTime lastModified;
    qint64 size = -1;
    QHash<QString, QVariant> values; // lowercase full key -> value
    QStringList fullKeys;
    QStringList groups;
  };

  const Entry *entry(const QString &path) const;
  static QString normalizeKey(const QString &group, const QString &key);

  mutable QHash<QString, Entry> m_entries;
};

#endif // INIFILECACHE_H
