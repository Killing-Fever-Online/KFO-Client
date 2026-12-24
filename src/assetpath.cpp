#include "assetpath.h"

#include <QDir>
#include <QUrl>

namespace AssetPath {

namespace {
// Collapses "." and ".." segments so lookups spelled with a detour (such as
// the legacy blips path "sounds/general/../blips/male") share one cache key
// with the canonical path. URLs are kept intact.
QString canonicalLookupVPath(const QString &vpath)
{
  if (vpath.isEmpty() || vpath.contains("://")) {
    return vpath;
  }
  return QDir::cleanPath(vpath);
}
} // namespace

QString normalizeRelative(const QString &relativePath)
{
  if (relativePath.isEmpty() || relativePath.startsWith('/')
      || relativePath.contains("://") || relativePath.contains(":/")) {
    return {};
  }

  QString cleaned = relativePath;
  cleaned.replace('\\', '/');
  cleaned = QDir::cleanPath(cleaned);
  if (cleaned.isEmpty() || cleaned == "." || cleaned == ".."
      || cleaned.startsWith("../")) {
    return {};
  }
  return cleaned.toLower();
}

QString encodeUrlPath(const QString &path)
{
  const QStringList components = path.split('/');
  QStringList encoded;
  encoded.reserve(components.size());
  const QByteArray safeChars = ";,?:@&=+$-_.!~*'()#";
  for (const QString &component : components) {
    if (component.isEmpty()) {
      continue;
    }
    encoded.append(QUrl::toPercentEncoding(component, safeChars));
  }
  return encoded.join('/');
}

QString makeLookupKey(const QString &vpath, const QStringList &suffixes)
{
  constexpr char16_t separator = 0x1f;
  return canonicalLookupVPath(vpath) + QChar(separator)
      + suffixes.join(QChar(separator));
}

QString invalidationPrefix(const QString &relativePath, char16_t separator)
{
  const int slash = relativePath.lastIndexOf('/');
  if (slash >= 0) {
    return relativePath.left(slash + 1);
  }
  return relativePath + QChar(separator);
}

} // namespace AssetPath
