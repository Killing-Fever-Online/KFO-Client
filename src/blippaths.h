#ifndef BLIPPATHS_H
#define BLIPPATHS_H

#include <QString>
#include <QVector>

// Where servers ship blip sounds. A blip ("blips = female" in char.ini) is
// either a file in the blips folder, sounds/blips/<name>, or the legacy
// sounds/general/sfx-blip<name>. A bare sound named after the blip in
// sounds/general is not a blip location.
namespace BlipPaths {

// Spellings relative to sounds/general/, as get_blips() returns them.
inline QString blipsFolderRelative(const QString &blipName)
{
  return QStringLiteral("../blips/") + blipName;
}

inline QString legacyRelative(const QString &blipName)
{
  return QStringLiteral("sfx-blip") + blipName;
}

// Sound paths (relative to base/) to probe for a blip, in the order
// get_blips() prefers them.
inline QVector<QString> soundPaths(const QString &blipName)
{
  const QString sounds = QStringLiteral("sounds/general/");
  return {sounds + blipsFolderRelative(blipName),
          sounds + legacyRelative(blipName)};
}

} // namespace BlipPaths

#endif // BLIPPATHS_H
