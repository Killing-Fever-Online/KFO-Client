#include "assetpath.h"

#include <QtTest>

class TestAssetPath : public QObject {
  Q_OBJECT

private slots:
  void normalizeRelativeCleansAndLowercases();
  void normalizeRelativeRejectsEscapesAndUrls();
  void encodeUrlPathPreservesServerSafeCharacters();
  void encodeUrlPathEncodesSpacesAndUnicode();
  void lookupKeyAndInvalidationPrefix();
  void lookupKeyCleansDotDotSegments();
};

void TestAssetPath::normalizeRelativeCleansAndLowercases()
{
  QCOMPARE(AssetPath::normalizeRelative(
               QStringLiteral("Characters\\Beatrice//Char_Icon.PNG")),
           QStringLiteral("characters/beatrice/char_icon.png"));
  QCOMPARE(AssetPath::normalizeRelative(
               QStringLiteral("characters/beatrice/(b)/emotes/"
                              "Witch Standard Normal/normal1.webp")),
           QStringLiteral("characters/beatrice/(b)/emotes/"
                          "witch standard normal/normal1.webp"));
}

void TestAssetPath::normalizeRelativeRejectsEscapesAndUrls()
{
  QVERIFY(AssetPath::normalizeRelative(QString()).isEmpty());
  QVERIFY(AssetPath::normalizeRelative(QStringLiteral("/emotes/x.webp")).isEmpty());
  QVERIFY(AssetPath::normalizeRelative(
              QStringLiteral("https://miku.pizza/base/char.ini")).isEmpty());
  QVERIFY(AssetPath::normalizeRelative(QStringLiteral("../secret")).isEmpty());
  QVERIFY(AssetPath::normalizeRelative(QStringLiteral("a/../../b")).isEmpty());
  QVERIFY(AssetPath::normalizeRelative(QStringLiteral("..")).isEmpty());
}

void TestAssetPath::encodeUrlPathPreservesServerSafeCharacters()
{
  QCOMPARE(AssetPath::encodeUrlPath(
               QStringLiteral("characters/beatrice/(b)/emotes/normal1.webp")),
           QStringLiteral("characters/beatrice/(b)/emotes/normal1.webp"));
  QCOMPARE(AssetPath::encodeUrlPath(QStringLiteral("a//b")),
           QStringLiteral("a/b"));
}

void TestAssetPath::encodeUrlPathEncodesSpacesAndUnicode()
{
  QCOMPARE(AssetPath::encodeUrlPath(
               QStringLiteral("characters/beatrice/(b)/emotes/"
                              "witch standard normal/normal1.webp")),
           QStringLiteral("characters/beatrice/(b)/emotes/"
                          "witch%20standard%20normal/normal1.webp"));
  QCOMPARE(AssetPath::encodeUrlPath(QStringLiteral("emoji/serious3\u2605.webp")),
           QStringLiteral("emoji/serious3%E2%98%85.webp"));
}

void TestAssetPath::lookupKeyAndInvalidationPrefix()
{
  const QStringList suffixes = {QStringLiteral(".webp"), QStringLiteral(".png")};
  const QString key =
      AssetPath::makeLookupKey(QStringLiteral("characters/x/icon"), suffixes);
  QVERIFY(key.startsWith(QStringLiteral("characters/x/icon") + QChar(0x1f)));

  constexpr char16_t separator = 0x1f;
  QCOMPARE(AssetPath::invalidationPrefix(QStringLiteral("characters/x/icon.webp"),
                                         separator),
           QStringLiteral("characters/x/"));
  QCOMPARE(AssetPath::invalidationPrefix(QStringLiteral("iniswaps.ini"), separator),
           QStringLiteral("iniswaps.ini") + QChar(separator));
}

void TestAssetPath::lookupKeyCleansDotDotSegments()
{
  const QStringList suffixes = {QStringLiteral(".opus")};
  QCOMPARE(AssetPath::makeLookupKey(
               QStringLiteral("sounds/general/../blips/male"), suffixes),
           QStringLiteral("sounds/blips/male") + QChar(0x1f)
               + QStringLiteral(".opus"));
  QCOMPARE(AssetPath::makeLookupKey(
               QStringLiteral("https://miku.pizza/base/x.opus"), suffixes),
           QStringLiteral("https://miku.pizza/base/x.opus") + QChar(0x1f)
               + QStringLiteral(".opus"));
}

QTEST_GUILESS_MAIN(TestAssetPath)
#include "tst_assetpath.moc"
