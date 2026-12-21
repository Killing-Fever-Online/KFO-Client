#include "backgroundpositions.h"

namespace BackgroundPositions {

const QVector<DefaultPosition> &defaults()
{
  static const QVector<DefaultPosition> table = {
      {QStringLiteral("defenseempty"), QStringLiteral("def")},
      {QStringLiteral("helperstand"), QStringLiteral("hld")},
      {QStringLiteral("judgestand"), QStringLiteral("jud")},
      {QStringLiteral("jurystand"), QStringLiteral("jur")},
      {QStringLiteral("prosecutorempty"), QStringLiteral("pro")},
      {QStringLiteral("prohelperstand"), QStringLiteral("hlp")},
      {QStringLiteral("seancestand"), QStringLiteral("sea")},
      {QStringLiteral("witnessempty"), QStringLiteral("wit")},
  };
  return table;
}

const QStringList &imageSuffixes()
{
  static const QStringList suffixes = {
      QStringLiteral(".webp"), QStringLiteral(".apng"), QStringLiteral(".gif"),
      QStringLiteral(".png"), QStringLiteral(".jpg"), QStringLiteral(".jpeg")};
  return suffixes;
}

bool hasImage(const QStringList &fileNames, const QString &stem)
{
  if (stem.isEmpty())
  {
    return false;
  }
  const QString wanted = stem.toLower();
  for (const QString &fileName : fileNames)
  {
    const QString name = fileName.toLower();
    if (!name.startsWith(wanted))
    {
      continue;
    }
    if (imageSuffixes().contains(name.mid(wanted.size())))
    {
      return true;
    }
  }
  return false;
}

QStringList fromFileNames(const QStringList &fileNames)
{
  QStringList positions;
  for (const DefaultPosition &entry : defaults())
  {
    if (hasImage(fileNames, entry.stem))
    {
      positions.append(entry.pos);
    }
  }
  return positions;
}

} // namespace BackgroundPositions
