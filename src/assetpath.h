#ifndef ASSETPATH_H
#define ASSETPATH_H

#include <QChar>
#include <QString>
#include <QStringList>

namespace AssetPath {

// Cleans a path relative to the asset cache/remote root and lowercases it.
// Returns an empty string for absolute paths, URLs, or paths escaping the root.
QString normalizeRelative(const QString &relativePath);

// URL-encodes path components for the remote asset server, preserving the
// encodeURI-compatible characters (such as ! ' ( ) *) that servers rely on.
QString encodeUrlPath(const QString &path);

// Builds the cache lookup key for a virtual path and its suffix list. Relative
// paths are cleaned first so ".." spellings share a key with their canonical
// form and invalidate together.
QString makeLookupKey(const QString &vpath, const QStringList &suffixes);

// Directory prefix used to invalidate cached lookups. Files without a
// directory component use the lookup-key separator so only that file matches.
QString invalidationPrefix(const QString &relativePath, char16_t separator);

} // namespace AssetPath

#endif // ASSETPATH_H
