#include "blippaths.h"

#include <QtTest>

class TestBlipPaths : public QObject {
  Q_OBJECT

private slots:
  void soundPathsAreTheBlipsFolderAndLegacyPrefix();
  void soundPathsDoNotProbeBareGeneralSounds();
  void relativeSpellingsMatchSoundPaths();
};

void TestBlipPaths::soundPathsAreTheBlipsFolderAndLegacyPrefix()
{
  const QVector<QString> paths = BlipPaths::soundPaths(QStringLiteral("june"));
  QCOMPARE(paths, QVector<QString>({QStringLiteral("sounds/general/../blips/june"),
                                     QStringLiteral("sounds/general/sfx-blipjune")}));
}

void TestBlipPaths::soundPathsDoNotProbeBareGeneralSounds()
{
  // "sounds/general/june" is what an unqualified blip probe used to ask for
  // first; servers never ship blips there.
  const QVector<QString> paths = BlipPaths::soundPaths(QStringLiteral("june"));
  QVERIFY(!paths.contains(QStringLiteral("sounds/general/june")));
  QCOMPARE(paths.size(), 2);
}

void TestBlipPaths::relativeSpellingsMatchSoundPaths()
{
  const QString blip = QStringLiteral("male");
  QCOMPARE(BlipPaths::blipsFolderRelative(blip), QStringLiteral("../blips/male"));
  QCOMPARE(BlipPaths::legacyRelative(blip), QStringLiteral("sfx-blipmale"));
  QCOMPARE(BlipPaths::soundPaths(blip),
           QVector<QString>({QStringLiteral("sounds/general/") +
                                 BlipPaths::blipsFolderRelative(blip),
                             QStringLiteral("sounds/general/") +
                                 BlipPaths::legacyRelative(blip)}));
}

QTEST_GUILESS_MAIN(TestBlipPaths)
#include "tst_blippaths.moc"
