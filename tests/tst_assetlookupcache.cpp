#include "assetlookupcache.h"

#include <QtTest>

class TestAssetLookupCache : public QObject {
  Q_OBJECT

private slots:
  void caseMismatchedDirectoryInvalidatesCachedMiss();
  void invalidationClearsSuffixVariantsInSameDirectory();
  void invalidationClearsDotDotLookupSpelling();
  void invalidationKeepsOtherDirectoriesAndTopLevelFiles();
  void foundEntryExpiresAndRevalidates();
  void storeFoundReplacesMissing();
  void clearRemovesEverything();
};

void TestAssetLookupCache::caseMismatchedDirectoryInvalidatesCachedMiss()
{
  AssetLookupCache cache;
  const QString vpath = QStringLiteral(
      "characters/beatrice/(b)/emotes/Witch Standard Normal/normal1");
  const QStringList suffixes = {QStringLiteral(".webp"), QStringLiteral(".png")};
  cache.storeMissing(vpath, suffixes);
  QCOMPARE(cache.lookup(vpath, suffixes, 0).state,
           AssetLookupCache::Lookup::State::Missing);

  // The download is reported with the server's lowercase path.
  cache.invalidatePath(QStringLiteral(
      "characters/beatrice/(b)/emotes/witch standard normal/normal1.webp"));

  QCOMPARE(cache.lookup(vpath, suffixes, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
}

void TestAssetLookupCache::invalidationClearsSuffixVariantsInSameDirectory()
{
  AssetLookupCache cache;
  cache.storeFound(QStringLiteral("characters/x/emotes/neutral"),
                   {QStringLiteral(".png")}, QStringLiteral("/cache/n.png"));
  cache.storeMissing(QStringLiteral("characters/x/emotes/neutral"), {});
  cache.invalidatePath(QStringLiteral("characters/x/emotes/other.webp"));

  QCOMPARE(cache.lookup(QStringLiteral("characters/x/emotes/neutral"),
                        {QStringLiteral(".png")}, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
  QCOMPARE(cache.lookup(QStringLiteral("characters/x/emotes/neutral"), {}, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
}

void TestAssetLookupCache::invalidationClearsDotDotLookupSpelling()
{
  AssetLookupCache cache;
  const QStringList suffixes = {QStringLiteral(".opus"), QStringLiteral(".ogg"),
                                QStringLiteral(".mp3"), QStringLiteral(".wav")};
  // Blips resolve through the legacy "../blips/<name>" spelling of the vpath,
  // while the downloaded file lands at sounds/blips/<name>.opus.
  const QString spelled = QStringLiteral("sounds/general/../blips/male");
  cache.storeMissing(spelled, suffixes);
  QCOMPARE(cache.lookup(spelled, suffixes, 0).state,
           AssetLookupCache::Lookup::State::Missing);

  cache.invalidatePath(QStringLiteral("sounds/blips/male.opus"));

  QCOMPARE(cache.lookup(spelled, suffixes, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
  QCOMPARE(cache.lookup(QStringLiteral("sounds/blips/male"), suffixes, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
}

void TestAssetLookupCache::invalidationKeepsOtherDirectoriesAndTopLevelFiles()
{
  AssetLookupCache cache;
  cache.storeMissing(QStringLiteral("characters/kaiji itou/char_icon"),
                     {QStringLiteral(".png")});
  cache.storeMissing(QStringLiteral("misc/default/font"),
                     {QStringLiteral(".png")});
  cache.invalidatePath(QStringLiteral("characters/beatrice/char_icon.png"));

  QCOMPARE(cache.lookup(QStringLiteral("characters/kaiji itou/char_icon"),
                        {QStringLiteral(".png")}, 0).state,
           AssetLookupCache::Lookup::State::Missing);
  QCOMPARE(cache.lookup(QStringLiteral("misc/default/font"),
                        {QStringLiteral(".png")}, 0).state,
           AssetLookupCache::Lookup::State::Missing);

  // A download directly inside a directory clears that directory's entries.
  cache.storeMissing(QStringLiteral("characters/top.webp"), {});
  cache.invalidatePath(QStringLiteral("characters/other.webp"));
  QCOMPARE(cache.lookup(QStringLiteral("characters/top.webp"), {}, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
  QCOMPARE(cache.lookup(QStringLiteral("misc/default/font"),
                        {QStringLiteral(".png")}, 0).state,
           AssetLookupCache::Lookup::State::Missing);

  AssetLookupCache topLevel;
  topLevel.storeMissing(QStringLiteral("soundlist.ini"), {QString()});
  topLevel.invalidatePath(QStringLiteral("iniswaps.ini"));
  QCOMPARE(topLevel.lookup(QStringLiteral("soundlist.ini"), {QString()}, 0).state,
           AssetLookupCache::Lookup::State::Missing);
  topLevel.invalidatePath(QStringLiteral("soundlist.ini"));
  QCOMPARE(topLevel.lookup(QStringLiteral("soundlist.ini"), {QString()}, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
}

void TestAssetLookupCache::foundEntryExpiresAndRevalidates()
{
  AssetLookupCache cache;
  const QString vpath = QStringLiteral("characters/x/char_icon");
  const QStringList suffixes = {QStringLiteral(".png")};
  cache.storeFound(vpath, suffixes, QStringLiteral("/cache/icon.png"), 1000);

  const AssetLookupCache::Lookup fresh = cache.lookup(vpath, suffixes, 500);
  QCOMPARE(fresh.state, AssetLookupCache::Lookup::State::Found);
  QCOMPARE(fresh.path, QStringLiteral("/cache/icon.png"));

  QCOMPARE(cache.lookup(vpath, suffixes, 1500).state,
           AssetLookupCache::Lookup::State::Unknown);

  cache.storeFound(vpath, suffixes, QStringLiteral("/local/icon.png"), 0);
  QCOMPARE(cache.lookup(vpath, suffixes, 999999).state,
           AssetLookupCache::Lookup::State::Found);
}

void TestAssetLookupCache::storeFoundReplacesMissing()
{
  AssetLookupCache cache;
  const QString vpath = QStringLiteral("characters/x/char.ini");
  cache.storeMissing(vpath, {});
  cache.storeFound(vpath, {}, QStringLiteral("/cache/char.ini"));
  QCOMPARE(cache.lookup(vpath, {}, 0).state,
           AssetLookupCache::Lookup::State::Found);
}

void TestAssetLookupCache::clearRemovesEverything()
{
  AssetLookupCache cache;
  cache.storeFound(QStringLiteral("a/b"), {}, QStringLiteral("/a/b"));
  cache.storeMissing(QStringLiteral("c/d"), {});
  QCOMPARE(cache.size(), 2);
  cache.clear();
  QCOMPARE(cache.size(), 0);
  QCOMPARE(cache.lookup(QStringLiteral("a/b"), {}, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
  QCOMPARE(cache.lookup(QStringLiteral("c/d"), {}, 0).state,
           AssetLookupCache::Lookup::State::Unknown);
}

QTEST_GUILESS_MAIN(TestAssetLookupCache)
#include "tst_assetlookupcache.moc"
