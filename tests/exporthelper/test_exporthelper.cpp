#include "exporthelper.h"
#include "grouplayer.h"
#include "map.h"
#include "mapobject.h"
#include "objectgroup.h"
#include "preferences.h"
#include "tilelayer.h"
#include "tileset.h"

#include <QtTest/QtTest>

#include <memory>

using namespace Tiled;

class test_ExportHelper : public QObject
{
    Q_OBJECT

private slots:
    void removeUnusedTilesets();
    void preservesOrderOfUsedTilesets();
    void keepsTilesetsUsedByObjectsAndGroups();
    void disabledOptionKeepsUnusedTilesets();
    void leavesSourceMapUnchanged();

private:
    static SharedTileset createTileset(const QString &name);
    static QStringList tilesetNames(const Map *map);
};

SharedTileset test_ExportHelper::createTileset(const QString &name)
{
    SharedTileset tileset = Tileset::create(name, 32, 32);
    tileset->findOrCreateTile(0);
    return tileset;
}

QStringList test_ExportHelper::tilesetNames(const Map *map)
{
    QStringList names;
    for (const SharedTileset &tileset : map->tilesets())
        names.append(tileset->name());
    return names;
}

void test_ExportHelper::removeUnusedTilesets()
{
    Map map(Map::Orthogonal, 4, 4, 32, 32);

    SharedTileset a = createTileset(QStringLiteral("A"));
    SharedTileset b = createTileset(QStringLiteral("B"));
    SharedTileset c = createTileset(QStringLiteral("C"));
    map.addTileset(a);
    map.addTileset(b);
    map.addTileset(c);

    auto *layer = new TileLayer(QStringLiteral("Tiles"), 0, 0, 4, 4);
    layer->setCell(0, 0, Cell(b.data(), 0));
    map.addLayer(layer);

    std::unique_ptr<Map> exportMap;
    ExportHelper exportHelper(Preferences::RemoveUnusedTilesets);
    const Map *result = exportHelper.prepareExportMap(&map, exportMap);

    QVERIFY(result != &map);
    QCOMPARE(tilesetNames(result), QStringList { QStringLiteral("B") });
    QCOMPARE(map.tilesetCount(), 3);
}

void test_ExportHelper::preservesOrderOfUsedTilesets()
{
    Map map(Map::Orthogonal, 4, 4, 32, 32);

    SharedTileset a = createTileset(QStringLiteral("A"));
    SharedTileset b = createTileset(QStringLiteral("B"));
    SharedTileset c = createTileset(QStringLiteral("C"));
    SharedTileset d = createTileset(QStringLiteral("D"));
    SharedTileset e = createTileset(QStringLiteral("E"));
    map.addTileset(a);
    map.addTileset(b);
    map.addTileset(c);
    map.addTileset(d);
    map.addTileset(e);

    auto *layer = new TileLayer(QStringLiteral("Tiles"), 0, 0, 4, 4);
    layer->setCell(0, 0, Cell(d.data(), 0));
    layer->setCell(1, 0, Cell(b.data(), 0));
    map.addLayer(layer);

    std::unique_ptr<Map> exportMap;
    ExportHelper exportHelper(Preferences::RemoveUnusedTilesets);
    const Map *result = exportHelper.prepareExportMap(&map, exportMap);

    QCOMPARE(tilesetNames(result), (QStringList { QStringLiteral("B"), QStringLiteral("D") }));

    const TileLayer *exportedLayer = static_cast<const TileLayer *>(result->layerAt(0));
    QCOMPARE(exportedLayer->cellAt(0, 0).tileset(), d.data());
    QCOMPARE(exportedLayer->cellAt(1, 0).tileset(), b.data());
}

void test_ExportHelper::keepsTilesetsUsedByObjectsAndGroups()
{
    Map map(Map::Orthogonal, 4, 4, 32, 32);

    SharedTileset unused = createTileset(QStringLiteral("Unused"));
    SharedTileset objectTileset = createTileset(QStringLiteral("Objects"));
    SharedTileset groupTileset = createTileset(QStringLiteral("Group"));
    map.addTileset(unused);
    map.addTileset(objectTileset);
    map.addTileset(groupTileset);

    auto *objects = new ObjectGroup(QStringLiteral("Objects"));
    auto *object = new MapObject(QStringLiteral("Tile object"));
    object->setCell(Cell(objectTileset.data(), 0));
    objects->addObject(object);
    map.addLayer(objects);

    auto *group = new GroupLayer(QStringLiteral("Group"), 0, 0);
    auto nested = std::make_unique<TileLayer>(QStringLiteral("Nested"), 0, 0, 4, 4);
    nested->setCell(2, 2, Cell(groupTileset.data(), 0));
    group->addLayer(std::move(nested));
    map.addLayer(group);

    std::unique_ptr<Map> exportMap;
    ExportHelper exportHelper(Preferences::RemoveUnusedTilesets);
    const Map *result = exportHelper.prepareExportMap(&map, exportMap);

    QCOMPARE(tilesetNames(result), (QStringList { QStringLiteral("Objects"), QStringLiteral("Group") }));
}

void test_ExportHelper::disabledOptionKeepsUnusedTilesets()
{
    Map map(Map::Orthogonal, 4, 4, 32, 32);

    map.addTileset(createTileset(QStringLiteral("Unused")));

    std::unique_ptr<Map> exportMap;
    ExportHelper exportHelper{Preferences::ExportOptions{}};
    const Map *result = exportHelper.prepareExportMap(&map, exportMap);

    QCOMPARE(result, &map);
    QCOMPARE(tilesetNames(result), QStringList { QStringLiteral("Unused") });
}

void test_ExportHelper::leavesSourceMapUnchanged()
{
    Map map(Map::Orthogonal, 4, 4, 32, 32);

    SharedTileset used = createTileset(QStringLiteral("Used"));
    SharedTileset unused = createTileset(QStringLiteral("Unused"));
    map.addTileset(unused);
    map.addTileset(used);

    auto *layer = new TileLayer(QStringLiteral("Tiles"), 0, 0, 4, 4);
    layer->setCell(0, 0, Cell(used.data(), 0));
    map.addLayer(layer);

    std::unique_ptr<Map> exportMap;
    ExportHelper exportHelper(Preferences::RemoveUnusedTilesets | Preferences::EmbedTilesets);
    const Map *result = exportHelper.prepareExportMap(&map, exportMap);

    QCOMPARE(tilesetNames(result), QStringList { QStringLiteral("Used") });
    QCOMPARE(tilesetNames(&map), (QStringList { QStringLiteral("Unused"), QStringLiteral("Used") }));
}

QTEST_MAIN(test_ExportHelper)
#include "test_exporthelper.moc"
