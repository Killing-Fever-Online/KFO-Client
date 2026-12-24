#ifndef ASSETFORMATS_H
#define ASSETFORMATS_H

#include <QByteArray>
#include <QMap>
#include <QStringList>

enum class AssetClass {
  CharIcon,
  Emote,
  Emotions,
  Background,
  Sfx,
  Blips,
  Music
};

class AssetFormats
{
public:
  enum class ManifestState { NoManifest, Pending, Manifest };

  void beginFetch();
  bool loadManifest(const QByteArray &data);
  void clearManifest();

  ManifestState manifestState() const;
  QStringList formats(AssetClass assetClass) const;
  QStringList candidates(const QString &relativePath, AssetClass assetClass) const;

private:
  ManifestState m_state = ManifestState::NoManifest;
  QMap<AssetClass, QStringList> m_advertised;
};

#endif // ASSETFORMATS_H
