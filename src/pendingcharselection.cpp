#include "pendingcharselection.h"

#include "assetpath.h"

namespace {
QString normalized(const QString &relativePath)
{
  return AssetPath::normalizeRelative(relativePath);
}
} // namespace

void PendingCharSelection::request(const QString &characterName)
{
  m_characterName.clear();
  m_iniPath.clear();
  if (characterName.isEmpty() || characterName.contains('/')
      || characterName.contains('\\') || characterName == QStringLiteral(".")
      || characterName == QStringLiteral("..")) {
    return;
  }
  const QString iniPath = AssetPath::normalizeRelative(
      QStringLiteral("characters/") + characterName + QStringLiteral("/char.ini"));
  if (iniPath.isEmpty()) {
    return;
  }
  m_characterName = characterName;
  m_iniPath = iniPath;
}

void PendingCharSelection::clear()
{
  m_characterName.clear();
  m_iniPath.clear();
}

bool PendingCharSelection::isPending() const
{
  return !m_characterName.isEmpty() && !m_iniPath.isEmpty();
}

QString PendingCharSelection::onDownloaded(const QString &relativePath)
{
  if (!isPending() || normalized(relativePath) != m_iniPath) {
    return {};
  }
  const QString character = m_characterName;
  clear();
  return character;
}

void PendingCharSelection::onDownloadFailed(const QString &relativePath)
{
  if (!isPending()) {
    return;
  }
  if (normalized(relativePath) == m_iniPath) {
    clear();
  }
}
