#include "assetpath.h"

#include <QDir>
#include <QUrl>

namespace AssetPath {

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
  constexpr QChar separator(0x1f);
  return vpath + separator + suffixes.join(separator);
}

QString invalidationPrefix(const QString &relativePath, QChar separator)
{
  const int slash = relativePath.lastIndexOf('/');
  if (slash >= 0) {
    return relativePath.left(slash + 1);
  }
  return relativePath + separator;
}

} // namespace AssetPath
