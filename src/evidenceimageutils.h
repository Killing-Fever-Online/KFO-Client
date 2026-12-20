#ifndef EVIDENCEIMAGEUTILS_H
#define EVIDENCEIMAGEUTILS_H

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStringList>

namespace EvidenceImageUtils {

inline bool isEvidenceListing(const QString &listingPath)
{
  const QString cleaned = QDir::cleanPath(listingPath);
  return cleaned.compare(QStringLiteral("evidence"), Qt::CaseInsensitive) == 0
      || cleaned.startsWith(QStringLiteral("evidence/"), Qt::CaseInsensitive);
}

inline QString evidenceSubdirectory(const QString &listingPath)
{
  const QString cleaned = QDir::cleanPath(listingPath);
  if (!isEvidenceListing(cleaned)
      || cleaned.compare(QStringLiteral("evidence"), Qt::CaseInsensitive) == 0)
  {
    return {};
  }
  return cleaned.mid(QStringLiteral("evidence/").size());
}

inline QString qualifiedName(const QString &directory, const QString &filename)
{
  return directory.isEmpty() ? filename
                             : directory + QLatin1Char('/') + filename;
}

inline bool isImageFile(const QString &filename)
{
  static const QSet<QString> formats = {
      QStringLiteral("apng"), QStringLiteral("bmp"), QStringLiteral("gif"),
      QStringLiteral("jpeg"), QStringLiteral("jpg"), QStringLiteral("png"),
      QStringLiteral("webp")};
  return formats.contains(QFileInfo(filename).suffix().toLower());
}

inline QStringList filterByName(const QStringList &files, const QString &needle)
{
  const QString query = needle.trimmed();
  QStringList result;
  for (const QString &filename : files)
  {
    if (filename.contains(query, Qt::CaseInsensitive))
    {
      result.append(filename);
    }
  }
  return result;
}

inline QStringList mergeFiles(const QStringList &localFiles,
                              const QStringList &remoteFiles)
{
  QStringList result;
  QSet<QString> seen;
  const auto appendFiles = [&result, &seen](const QStringList &files) {
    for (const QString &filename : files)
    {
      const QString key = filename.toLower();
      if (!isImageFile(filename) || seen.contains(key))
      {
        continue;
      }
      seen.insert(key);
      result.append(filename);
    }
  };

  // Preserve the first local spelling and the server's remote ordering.
  appendFiles(localFiles);
  appendFiles(remoteFiles);
  return result;
}

} // namespace EvidenceImageUtils

#endif // EVIDENCEIMAGEUTILS_H
