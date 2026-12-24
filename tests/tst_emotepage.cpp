#include "emotepage.h"

#include <QtTest>

class TestEmotePage : public QObject {
  Q_OBJECT

private slots:
  void warmSpritesCoverIdleTalkAndPreanim();
  void warmSpritesSkipPlaceholdersAndDedupeSharedPreanims();
  void warmSpritesHandleUnevenLists();
};

void TestEmotePage::warmSpritesCoverIdleTalkAndPreanim()
{
  const QVector<EmotePage::Sprite> sprites = EmotePage::spritesToWarm(
      {QStringLiteral("Normal")}, {QStringLiteral("anim/clean")});
  QCOMPARE(sprites.size(), 4);
  QCOMPARE(sprites.at(0).filename, QStringLiteral("(a)Normal"));
  QVERIFY(!sprites.at(0).preanim);
  QCOMPARE(sprites.at(1).filename, QStringLiteral("(b)Normal"));
  QVERIFY(!sprites.at(1).preanim);
  QCOMPARE(sprites.at(2).filename, QStringLiteral("anim/clean"));
  QVERIFY(sprites.at(2).preanim);
  QCOMPARE(sprites.at(3).filename, QStringLiteral("(c)anim/clean"));
  QVERIFY(sprites.at(3).preanim);
}

void TestEmotePage::warmSpritesSkipPlaceholdersAndDedupeSharedPreanims()
{
  const QVector<EmotePage::Sprite> sprites = EmotePage::spritesToWarm(
      {QStringLiteral("/normal"), QStringLiteral("-"), QString(),
       QStringLiteral("/sway"), QStringLiteral("/normal")},
      {QStringLiteral("anim/clean"), QStringLiteral("anim/damage"),
       QStringLiteral("-"), QStringLiteral("anim/clean"), QString()});

  // Both emotes share anim/clean, which is only listed once; the "-" and empty
  // entries contribute nothing.
  QStringList filenames;
  for (const EmotePage::Sprite &sprite : sprites) {
    filenames.append(sprite.filename);
  }
  QCOMPARE(filenames, QStringList({
      QStringLiteral("(a)/normal"), QStringLiteral("(b)/normal"),
      QStringLiteral("anim/clean"), QStringLiteral("(c)anim/clean"),
      QStringLiteral("anim/damage"), QStringLiteral("(c)anim/damage"),
      QStringLiteral("(a)/sway"), QStringLiteral("(b)/sway"),
  }));
}

void TestEmotePage::warmSpritesHandleUnevenLists()
{
  const QVector<EmotePage::Sprite> onlyEmotes = EmotePage::spritesToWarm(
      {QStringLiteral("A"), QStringLiteral("B")}, {QStringLiteral("pre")});
  QStringList filenames;
  for (const EmotePage::Sprite &sprite : onlyEmotes) {
    filenames.append(sprite.filename);
  }
  QCOMPARE(filenames, QStringList({QStringLiteral("(a)A"), QStringLiteral("(b)A"),
                                   QStringLiteral("pre"), QStringLiteral("(c)pre"),
                                   QStringLiteral("(a)B"), QStringLiteral("(b)B")}));

  const QVector<EmotePage::Sprite> onlyPreanims = EmotePage::spritesToWarm(
      {}, {QStringLiteral("pre")});
  QCOMPARE(onlyPreanims.size(), 2);
  QCOMPARE(onlyPreanims.at(0).filename, QStringLiteral("pre"));
  QVERIFY(onlyPreanims.at(0).preanim);
}

QTEST_GUILESS_MAIN(TestEmotePage)
#include "tst_emotepage.moc"
