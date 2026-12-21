#ifndef ASSETLOOKUPCACHE_H
#define ASSETLOOKUPCACHE_H

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

class AssetLookupCache {
public:
  struct Lookup {
    enum class State { Unknown, Found, Missing };
    State state = State::Unknown;
    QString path;
  };

  // validUntilMs == 0 means the entry does not expire.
  Lookup lookup(const QString &vpath, const QStringList &suffixes,
                qint64 nowMs) const;
  void storeFound(const QString &vpath, const QStringList &suffixes,
                  const QString &path, qint64 validUntilMs = 0);
  void storeMissing(const QString &vpath, const QStringList &suffixes);
  // Clears every cached result for the downloaded path's directory (or the
  // exact file for top-level names), matching case-insensitively so lookups
  // that used different capitalization than the stored cache path re-resolve.
  void invalidatePath(const QString &relativePath);
  void clear();
  int size() const;

private:
  struct FoundEntry {
    QString path;
    qint64 validUntilMs = 0;
  };

  QHash<QString, FoundEntry> m_found;
  QSet<QString> m_missing;
};

#endif // ASSETLOOKUPCACHE_H
