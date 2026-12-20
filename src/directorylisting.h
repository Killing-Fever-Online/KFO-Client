#ifndef DIRECTORYLISTING_H
#define DIRECTORYLISTING_H

#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QUrl>

namespace DirectoryListing {

struct Result
{
  QStringList files;
  QStringList folders;
};

inline Result parse(const QString &html, int maxFiles)
{
  static constexpr int maxFolders = 256;
  const QRegularExpression expression(
      "<a\\s+[^>]*href\\s*=\\s*[\"']([^\"']+)[\"']",
      QRegularExpression::CaseInsensitiveOption);
  QRegularExpressionMatchIterator matches = expression.globalMatch(html);
  Result result;
  QSet<QString> seen;
  while (matches.hasNext())
  {
    const QRegularExpressionMatch match = matches.next();
    QString filename =
        QUrl::fromPercentEncoding(match.captured(1).toUtf8()).trimmed();
    filename.replace("&amp;", "&", Qt::CaseInsensitive);
    const bool isFolder = filename.endsWith('/');
    if (isFolder)
    {
      filename.chop(1);
    }
    if (filename.isEmpty() || filename.size() > 1024 || filename == "."
        || filename == ".." || filename.contains('/')
        || filename.contains('\\') || filename.contains('?')
        || filename.contains('#') || filename.contains("://"))
    {
      continue;
    }

    const QString key = filename.toLower() + (isFolder ? "/" : "");
    if (seen.contains(key))
    {
      continue;
    }
    seen.insert(key);
    if (isFolder)
    {
      if (result.folders.size() < maxFolders)
      {
        result.folders.append(filename);
      }
    }
    else if (maxFiles <= 0 || result.files.size() < maxFiles)
    {
      result.files.append(filename);
    }
  }
  return result;
}

} // namespace DirectoryListing

#endif // DIRECTORYLISTING_H
