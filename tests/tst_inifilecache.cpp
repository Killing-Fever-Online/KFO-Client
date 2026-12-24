#include "inifilecache.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestIniFileCache : public QObject {
  Q_OBJECT

private slots:
  void readsValuesCaseInsensitively();
  void listsKeysRelativeToGroup();
  void preservesStringListValues();
  void missingKeysAndFilesReturnEmpty();
  void invalidateReloadsFile();
  void detectsFileRewrite();
};

static QString writeIni(const QTemporaryDir &directory, const QString &name,
                        const QByteArray &contents)
{
  const QString path = directory.filePath(name);
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return {};
  }
  file.write(contents);
  file.close();
  return path;
}

static const QByteArray sampleIni()
{
  return QByteArrayLiteral("[Options]\n"
                           "Name = Alice\n"
                           "stretch = true\n"
                           "list = a,b,c\n"
                           "[Emotions]\n"
                           "number = 3\n"
                           "1 = WSN-Normal1##/emotes/Witch Standard Normal/normal1#0#1\n");
}

void TestIniFileCache::readsValuesCaseInsensitively()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = writeIni(directory, QStringLiteral("char.ini"), sampleIni());
  QVERIFY(!path.isEmpty());

  IniFileCache cache;
  QCOMPARE(cache.stringValue(path, QStringLiteral("Options"), QStringLiteral("Name")),
           QStringLiteral("Alice"));
  QCOMPARE(cache.stringValue(path, QStringLiteral("options"), QStringLiteral("name")),
           QStringLiteral("Alice"));
  QCOMPARE(cache.stringValue(path, QString(), QStringLiteral("Options/NAME")),
           QStringLiteral("Alice"));
}

void TestIniFileCache::listsKeysRelativeToGroup()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = writeIni(directory, QStringLiteral("char.ini"), sampleIni());
  QVERIFY(!path.isEmpty());

  IniFileCache cache;
  const QStringList all = cache.allKeys(path);
  QVERIFY(all.contains(QStringLiteral("Options/Name")));
  QVERIFY(all.contains(QStringLiteral("Emotions/1")));
  QCOMPARE(cache.allKeys(path, QStringLiteral("Emotions")),
           QStringList({QStringLiteral("1"), QStringLiteral("number")}));
  QCOMPARE(cache.childGroups(path),
           QStringList({QStringLiteral("Emotions"), QStringLiteral("Options")}));
}

void TestIniFileCache::preservesStringListValues()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = writeIni(directory, QStringLiteral("char.ini"), sampleIni());
  QVERIFY(!path.isEmpty());

  IniFileCache cache;
  const QVariant value =
      cache.value(path, QStringLiteral("Options"), QStringLiteral("list"));
  QCOMPARE(value.toStringList(),
           QStringList({QStringLiteral("a"), QStringLiteral("b"),
                        QStringLiteral("c")}));
  // read_char_ini uses value<QString>(), which yields an empty string for a
  // QStringList variant in QSettings too.
  QVERIFY(cache.stringValue(path, QStringLiteral("Options"),
                            QStringLiteral("list")).isEmpty());
}

void TestIniFileCache::missingKeysAndFilesReturnEmpty()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = writeIni(directory, QStringLiteral("char.ini"), sampleIni());
  QVERIFY(!path.isEmpty());

  IniFileCache cache;
  QVERIFY(cache.value(path, QStringLiteral("Options"), QStringLiteral("missing")).isNull());
  QVERIFY(cache.stringValue(path, QStringLiteral("Options"),
                            QStringLiteral("missing")).isEmpty());
  QVERIFY(cache.allKeys(directory.filePath(QStringLiteral("missing.ini"))).isEmpty());
  QVERIFY(cache.childGroups(directory.filePath(QStringLiteral("missing.ini"))).isEmpty());
  QVERIFY(cache.value(QString(), QStringLiteral("Options"), QStringLiteral("Name")).isNull());
}

void TestIniFileCache::invalidateReloadsFile()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = writeIni(directory, QStringLiteral("char.ini"), sampleIni());
  QVERIFY(!path.isEmpty());

  IniFileCache cache;
  QCOMPARE(cache.stringValue(path, QStringLiteral("Options"), QStringLiteral("Name")),
           QStringLiteral("Alice"));

  writeIni(directory, QStringLiteral("char.ini"),
           QByteArrayLiteral("[Options]\nName = Beatrice\n"));
  cache.invalidate(path);
  QCOMPARE(cache.stringValue(path, QStringLiteral("Options"), QStringLiteral("Name")),
           QStringLiteral("Beatrice"));
}

void TestIniFileCache::detectsFileRewrite()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString path = writeIni(directory, QStringLiteral("char.ini"), sampleIni());
  QVERIFY(!path.isEmpty());

  IniFileCache cache;
  QCOMPARE(cache.stringValue(path, QStringLiteral("Options"), QStringLiteral("Name")),
           QStringLiteral("Alice"));

  // A different size guarantees a change even on filesystems with coarse
  // modification timestamps.
  writeIni(directory, QStringLiteral("char.ini"),
           QByteArrayLiteral("[Options]\nName = Beatrice the Witch\n"));
  QCOMPARE(cache.stringValue(path, QStringLiteral("Options"), QStringLiteral("Name")),
           QStringLiteral("Beatrice the Witch"));
}

QTEST_GUILESS_MAIN(TestIniFileCache)
#include "tst_inifilecache.moc"
