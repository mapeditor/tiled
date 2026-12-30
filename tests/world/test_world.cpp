#include "world.h"

#include <QtTest/QtTest>

using namespace Tiled;

class test_World : public QObject
{
    Q_OBJECT

private slots:
    void patterns_data();
    void patterns();

    void patternIgnoresOtherFolders();
};

static WorldPattern createPattern(const QString &regexp)
{
    WorldPattern pattern;
    pattern.regexp.setPattern(regexp);
    pattern.multiplierX = 100;
    pattern.multiplierY = 100;
    pattern.offset = QPoint(0, 0);
    pattern.mapSize = QSize(100, 100);
    return pattern;
}

void test_World::patterns_data()
{
    QTest::addColumn<QString>("folder");
    QTest::addColumn<QString>("regexp");

    QTest::newRow("unanchored") << "maps" << "map_(\\d+)_(\\d+)\\.tmx";
    QTest::newRow("anchored") << "maps" << "^map_(\\d+)_(\\d+)\\.tmx$";
    QTest::newRow("numbers in folder name") << "area_7_8" << "(\\d+)_(\\d+)";
}

/**
 * Patterns apply to the file name only, so looking up a single map needs to
 * give the same result as listing all maps.
 */
void test_World::patterns()
{
    QFETCH(QString, folder);
    QFETCH(QString, regexp);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QDir dir(tempDir.path());
    QVERIFY(dir.mkdir(folder));
    QVERIFY(dir.cd(folder));

    const QString mapFileName = dir.filePath(QStringLiteral("map_2_3.tmx"));
    QFile mapFile(mapFileName);
    QVERIFY(mapFile.open(QIODevice::WriteOnly));
    mapFile.close();

    World world;
    world.fileName = dir.filePath(QStringLiteral("test.world"));
    world.patterns.append(createPattern(regexp));

    const QRect expectedRect(200, 300, 100, 100);

    const auto maps = world.allMaps();
    QCOMPARE(maps.size(), 1);
    QCOMPARE(maps.first().fileName, mapFileName);
    QCOMPARE(maps.first().rect, expectedRect);

    QVERIFY(world.containsMap(mapFileName));
    QCOMPARE(world.mapRect(mapFileName), expectedRect);
}

void test_World::patternIgnoresOtherFolders()
{
    World world;
    world.fileName = QStringLiteral("/maps/test.world");
    world.patterns.append(createPattern(QStringLiteral("map_(\\d+)_(\\d+)\\.tmx")));

    QVERIFY(world.containsMap(QStringLiteral("/maps/map_2_3.tmx")));
    QVERIFY(!world.containsMap(QStringLiteral("/other/map_2_3.tmx")));
    QVERIFY(!world.containsMap(QStringLiteral("/maps/house.tmx")));
}

QTEST_MAIN(test_World)
#include "test_world.moc"
