#include "charicondisplay.h"

#include <QtTest>

class TestCharIconDisplay : public QObject {
  Q_OBJECT

private slots:
  void reassigningCharacterClearsPreviousImageImmediately();
  void staleGenerationIsRejected();
  void showImageAndShowTextUpdateState();
};

void TestCharIconDisplay::reassigningCharacterClearsPreviousImageImmediately()
{
  CharIconDisplay display;
  display.beginCharacter(QStringLiteral("kaiji itou"));
  display.showImage(QStringLiteral("/cache/kaiji.png"));
  QCOMPARE(display.mode(), CharIconDisplay::Mode::Image);

  // Next page: the old icon must not stay visible while the new one resolves.
  display.beginCharacter(QStringLiteral("beatrice"));
  QCOMPARE(display.mode(), CharIconDisplay::Mode::Text);
  QVERIFY(display.imagePath().isEmpty());
  QCOMPARE(display.text(), QStringLiteral("beatrice"));
  QCOMPARE(display.character(), QStringLiteral("beatrice"));
}

void TestCharIconDisplay::staleGenerationIsRejected()
{
  CharIconDisplay display;
  display.beginCharacter(QStringLiteral("kaiji itou"));
  const quint64 oldGeneration = display.generation();
  QVERIFY(display.isCurrentGeneration(oldGeneration));

  display.beginCharacter(QStringLiteral("beatrice"));
  QVERIFY(!display.isCurrentGeneration(oldGeneration));
  QVERIFY(display.isCurrentGeneration(display.generation()));
}

void TestCharIconDisplay::showImageAndShowTextUpdateState()
{
  CharIconDisplay display;
  display.beginCharacter(QStringLiteral("beatrice"));
  display.showImage(QStringLiteral("/cache/beatrice.png"));
  QCOMPARE(display.mode(), CharIconDisplay::Mode::Image);
  QCOMPARE(display.imagePath(), QStringLiteral("/cache/beatrice.png"));
  QVERIFY(display.text().isEmpty());

  display.showText();
  QCOMPARE(display.mode(), CharIconDisplay::Mode::Text);
  QVERIFY(display.imagePath().isEmpty());
  QCOMPARE(display.text(), QStringLiteral("beatrice"));
}

QTEST_GUILESS_MAIN(TestCharIconDisplay)
#include "tst_charicondisplay.moc"
