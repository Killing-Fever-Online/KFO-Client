#include "assetformats.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

class TestAssetFormats : public QObject
{
  Q_OBJECT

private slots:
  void noManifestUsesFallbacks();
  void pendingFetchBlocksProbing();
  void manifestOrderIsAuthoritative();
  void manifestPreservesListedOrder();
  void absentAudioUsesRequestedOrder();
  void emptyCategoryDoesNotFallback();
  void exactFilenameIsNotAppended();
  void blipKeyAliases();
  void pseudoWebpSuffixesCollapse();
  void invalidManifestClearsPreviousLists();
  void hostileManifestIsBounded();
  void newManifestDoesNotInheritPreviousLists();
};

static const QStringList audioOrder = {".opus", ".mp3", ".wav", ".ogg"};

void TestAssetFormats::noManifestUsesFallbacks()
{
  AssetFormats formats;
  QCOMPARE(formats.manifestState(), AssetFormats::ManifestState::NoManifest);
  QCOMPARE(formats.formats(AssetClass::Sfx), audioOrder);
  QCOMPARE(formats.formats(AssetClass::Background),
           QStringList({".webp", ".apng", ".gif", ".png"}));
}

void TestAssetFormats::pendingFetchBlocksProbing()
{
  AssetFormats formats;
  formats.beginFetch();
  QCOMPARE(formats.manifestState(), AssetFormats::ManifestState::Pending);
  for (int i = 0; i <= static_cast<int>(AssetClass::Music); ++i) {
    const AssetClass assetClass = static_cast<AssetClass>(i);
    QVERIFY(formats.formats(assetClass).isEmpty());
    QVERIFY(formats.candidates("assets/image", assetClass).isEmpty());
  }
}

void TestAssetFormats::manifestOrderIsAuthoritative()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({
    "charicon_extensions": [".png"],
    "emote_extensions": [".webp", ".webp.static"],
    "emotions_extensions": [".webp"],
    "background_extensions": [".webp"]
  })"));

  QCOMPARE(formats.formats(AssetClass::CharIcon), QStringList({".png"}));
  QCOMPARE(formats.formats(AssetClass::Emote), QStringList({".webp"}));
  QCOMPARE(formats.formats(AssetClass::Emotions), QStringList({".webp"}));
  QCOMPARE(formats.formats(AssetClass::Background), QStringList({".webp"}));
  QVERIFY(!formats.formats(AssetClass::Sfx).isEmpty());
}

void TestAssetFormats::manifestPreservesListedOrder()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({
    "emote_extensions": [".gif", ".webp.static", ".apng", ".gif", ".png"],
    "background_extensions": [".png", ".webp"],
    "sfx_extensions": [".wav", ".opus", ".mp3"]
  })"));

  QCOMPARE(formats.formats(AssetClass::Emote),
           QStringList({".gif", ".webp", ".apng", ".png"}));
  QCOMPARE(formats.formats(AssetClass::Background), QStringList({".png", ".webp"}));
  QCOMPARE(formats.formats(AssetClass::Sfx), QStringList({".wav", ".opus", ".mp3"}));
  QCOMPARE(formats.candidates("sounds/general/hit", AssetClass::Sfx),
           QStringList({"sounds/general/hit.wav", "sounds/general/hit.opus",
                        "sounds/general/hit.mp3"}));
}

void TestAssetFormats::absentAudioUsesRequestedOrder()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({"background_extensions": [".webp"]})"));
  QCOMPARE(formats.formats(AssetClass::Sfx), audioOrder);
  QCOMPARE(formats.formats(AssetClass::Blips), audioOrder);
  QCOMPARE(formats.formats(AssetClass::Music), audioOrder);
  QCOMPARE(formats.candidates("sounds/general/hit", AssetClass::Sfx),
           QStringList({"sounds/general/hit.opus", "sounds/general/hit.mp3",
                        "sounds/general/hit.wav", "sounds/general/hit.ogg"}));
  QVERIFY(formats.formats(AssetClass::Emote).isEmpty());
}

void TestAssetFormats::emptyCategoryDoesNotFallback()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({
    "sfx_extensions": [],
    "emote_extensions": "not-an-array"
  })"));
  QVERIFY(formats.formats(AssetClass::Sfx).isEmpty());
  QVERIFY(formats.formats(AssetClass::Emote).isEmpty());
  QCOMPARE(formats.formats(AssetClass::Blips), audioOrder);
}

void TestAssetFormats::exactFilenameIsNotAppended()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({"music_extensions": [".opus", ".mp3"]})"));
  QCOMPARE(formats.candidates("sounds/music/song.mp3", AssetClass::Music),
           QStringList({"sounds/music/song.mp3"}));
  QCOMPARE(formats.candidates("sounds/music/song", AssetClass::Music),
           QStringList({"sounds/music/song.opus", "sounds/music/song.mp3"}));
  QCOMPARE(formats.candidates("sounds/music.version/song", AssetClass::Music),
           QStringList({"sounds/music.version/song.opus",
                        "sounds/music.version/song.mp3"}));
}

void TestAssetFormats::blipKeyAliases()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({"blip_extensions": [".wav"]})"));
  QCOMPARE(formats.formats(AssetClass::Blips), QStringList({".wav"}));

  QVERIFY(formats.loadManifest(R"({
    "blips_extensions": [".opus"],
    "blip_extensions": [".wav"]
  })"));
  QCOMPARE(formats.formats(AssetClass::Blips), QStringList({".opus"}));
}

void TestAssetFormats::pseudoWebpSuffixesCollapse()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({
    "emote_extensions": [".webp.static", ".webp.animated", ".webp", ".PNG"]
  })"));
  QCOMPARE(formats.formats(AssetClass::Emote), QStringList({".webp", ".png"}));
}

void TestAssetFormats::invalidManifestClearsPreviousLists()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({"charicon_extensions": [".avif"]})"));
  QCOMPARE(formats.formats(AssetClass::CharIcon), QStringList({".avif"}));

  QVERIFY(!formats.loadManifest("not json"));
  QCOMPARE(formats.manifestState(), AssetFormats::ManifestState::NoManifest);
  QCOMPARE(formats.formats(AssetClass::CharIcon), QStringList({".png", ".webp"}));
}

void TestAssetFormats::hostileManifestIsBounded()
{
  const QStringList extensions = {".png", ".webp", ".apng", ".gif", ".jpg",
                                  ".jpeg", ".avif", ".bmp", ".svg", ".opus",
                                  ".ogg", ".mp3", ".wav", ".mid", ".midi",
                                  ".xm", ".it", ".s3m"};
  QJsonArray array;
  for (const QString &extension : extensions) {
    array.append(extension);
  }
  array.append(42);
  array.append("png");
  array.append(".unknown");
  array.append("../png");

  QJsonObject root;
  root.insert("charicon_extensions", array);
  AssetFormats formats;
  QVERIFY(formats.loadManifest(QJsonDocument(root).toJson()));

  const QStringList cleaned = formats.formats(AssetClass::CharIcon);
  QCOMPARE(cleaned.size(), 16);
  QCOMPARE(cleaned, extensions.mid(0, 16));
  QVERIFY(!cleaned.contains(".unknown"));
  QVERIFY(!cleaned.contains("../png"));
}

void TestAssetFormats::newManifestDoesNotInheritPreviousLists()
{
  AssetFormats formats;
  QVERIFY(formats.loadManifest(R"({"charicon_extensions": [".avif"]})"));
  formats.beginFetch();
  QVERIFY(formats.formats(AssetClass::CharIcon).isEmpty());

  QVERIFY(formats.loadManifest(R"({"emote_extensions": [".gif"]})"));
  QVERIFY(formats.formats(AssetClass::CharIcon).isEmpty());
  QCOMPARE(formats.formats(AssetClass::Emote), QStringList({".gif"}));
}

QTEST_GUILESS_MAIN(TestAssetFormats)
#include "tst_assetformats.moc"
