#include "backgroundpositions.h"

#include <QtTest>

class TestBackgroundPositions : public QObject {
  Q_OBJECT

private slots:
  void coffeetalkListingProvidesDefProWit();
  void positionsFollowDropdownOrder();
  void nonImageAndLookalikeNamesAreIgnored();
  void hasImageAcceptsAnyImageSuffix();
  void hasImageRejectsOtherExtensions();
};

void TestBackgroundPositions::coffeetalkListingProvidesDefProWit()
{
  // The files Teto Cafe (coffeetalk) ships, as its directory listing shows
  // them (desk files, empty positions and the shared stand overlay).
  const QStringList files = {
      QStringLiteral("defensedesk.webp"),
      QStringLiteral("defenseempty.webp"),
      QStringLiteral("prosecutiondesk.webp"),
      QStringLiteral("prosecutorempty.webp"),
      QStringLiteral("stand.webp"),
      QStringLiteral("witnessempty.webp"),
  };
  const QStringList positions = BackgroundPositions::fromFileNames(files);
  QCOMPARE(positions,
           QStringList({QStringLiteral("def"), QStringLiteral("pro"),
                        QStringLiteral("wit")}));
}

void TestBackgroundPositions::positionsFollowDropdownOrder()
{
  const QStringList files = {
      QStringLiteral("witnessempty.webp"),
      QStringLiteral("witnessempty.webp"), // duplicate listings are harmless
      QStringLiteral("seancestand.webp"),
      QStringLiteral("prohelperstand.webp"),
      QStringLiteral("prosecutorempty.webp"),
      QStringLiteral("jurystand.webp"),
      QStringLiteral("judgestand.webp"),
      QStringLiteral("helperstand.webp"),
      QStringLiteral("defenseempty.webp"),
  };
  QCOMPARE(BackgroundPositions::fromFileNames(files),
           QStringList({QStringLiteral("def"), QStringLiteral("hld"),
                        QStringLiteral("jud"), QStringLiteral("jur"),
                        QStringLiteral("pro"), QStringLiteral("hlp"),
                        QStringLiteral("sea"), QStringLiteral("wit")}));
}

void TestBackgroundPositions::nonImageAndLookalikeNamesAreIgnored()
{
  const QStringList files = {
      QStringLiteral("defenseempty_old.webp"),
      QStringLiteral("witnessempty_backup.png"),
      QStringLiteral("wit.webp"),
      QStringLiteral("stand.webp"),
      QStringLiteral("design.ini"),
      QStringLiteral("positions.ini"),
      QStringLiteral("defenseempty.webp.ini"),
  };
  QVERIFY(BackgroundPositions::fromFileNames(files).isEmpty());
}

void TestBackgroundPositions::hasImageAcceptsAnyImageSuffix()
{
  QVERIFY(BackgroundPositions::hasImage(
      {QStringLiteral("DefenseEmpty.PNG")}, QStringLiteral("defenseempty")));
  QVERIFY(BackgroundPositions::hasImage(
      {QStringLiteral("defenseempty.gif")}, QStringLiteral("defenseempty")));
  QVERIFY(BackgroundPositions::hasImage(
      {QStringLiteral("defenseempty.webp")}, QStringLiteral("defenseempty")));
}

void TestBackgroundPositions::hasImageRejectsOtherExtensions()
{
  QVERIFY(!BackgroundPositions::hasImage(
      {QStringLiteral("defenseempty.webp.ini")}, QStringLiteral("defenseempty")));
  QVERIFY(!BackgroundPositions::hasImage(
      {QStringLiteral("defenseempty")}, QStringLiteral("defenseempty")));
  QVERIFY(!BackgroundPositions::hasImage(
      {QStringLiteral("defenseempty.txt")}, QStringLiteral("defenseempty")));
  QVERIFY(!BackgroundPositions::hasImage({}, QStringLiteral("defenseempty")));
  QVERIFY(!BackgroundPositions::hasImage(
      {QStringLiteral("defenseempty.webp")}, QString()));
}

QTEST_GUILESS_MAIN(TestBackgroundPositions)
#include "tst_backgroundpositions.moc"
