#include "spriteanimation.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestSpriteAnimation : public QObject
{
  Q_OBJECT

private slots:
  void transformsStaticImageWithoutPixmaps();
  void preservesAspectRatioWhenNotStretching();
  void readsAnimatedFramesAndDelays();
  void rejectsInvalidImages();
};

void TestSpriteAnimation::transformsStaticImageWithoutPixmaps()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("icon.png"));

  QImage source(2, 1, QImage::Format_ARGB32);
  source.setPixelColor(0, 0, QColor(Qt::red));
  source.setPixelColor(1, 0, QColor(Qt::blue));
  QVERIFY(source.save(path));

  SpriteAnimationRequest request;
  request.filePath = path;
  request.width = 4;
  request.height = 2;
  request.stretch = true;
  request.flipped = true;
  const SpriteAnimation result = loadSpriteAnimation(request);

  QVERIFY2(result.isValid(), qPrintable(result.errorString));
  QCOMPARE(result.frames.size(), 1);
  const QImage &frame = result.frames.first();
  QCOMPARE(frame.size(), QSize(4, 2));
  QCOMPARE(frame.pixelColor(0, 0), QColor(Qt::blue));
  QCOMPARE(frame.pixelColor(3, 0), QColor(Qt::red));
}

void TestSpriteAnimation::preservesAspectRatioWhenNotStretching()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("wide.png"));
  QImage source(4, 2, QImage::Format_ARGB32);
  source.fill(Qt::green);
  QVERIFY(source.save(path));

  SpriteAnimationRequest request;
  request.filePath = path;
  request.width = 100;
  request.height = 4;
  const SpriteAnimation result = loadSpriteAnimation(request);

  QVERIFY2(result.isValid(), qPrintable(result.errorString));
  QCOMPARE(result.frames.first().size(), QSize(8, 4));
}

void TestSpriteAnimation::readsAnimatedFramesAndDelays()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("animated.gif"));
  const QByteArray gif = QByteArray::fromBase64(
      "R0lGODlhAgABAIEAAP8AAAAAAAAAAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQIBAAAACwAAAAAAgABAAAIBQABAAgIACH5BAgIAAAALAAAAAACAAEAgQAA/wAAAAAAAAAAAAgFAAEACAgAOw==");
  QFile file(path);
  QVERIFY(file.open(QIODevice::WriteOnly));
  QCOMPARE(file.write(gif), gif.size());
  file.close();

  SpriteAnimationRequest request;
  request.filePath = path;
  const SpriteAnimation result = loadSpriteAnimation(request);

  QVERIFY2(result.isValid(), qPrintable(result.errorString));
  QCOMPARE(result.frames.size(), 2);
  QCOMPARE(result.delays.size(), 2);
  QCOMPARE(result.delays.at(0), 40);
  QCOMPARE(result.delays.at(1), 80);
}

void TestSpriteAnimation::rejectsInvalidImages()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  SpriteAnimationRequest request;
  request.filePath = directory.filePath(QStringLiteral("missing.png"));
  const SpriteAnimation result = loadSpriteAnimation(request);

  QVERIFY(!result.isValid());
  QVERIFY(result.frames.isEmpty());
  QVERIFY(!result.errorString.isEmpty());
}

QTEST_GUILESS_MAIN(TestSpriteAnimation)
#include "tst_spriteanimation.moc"
