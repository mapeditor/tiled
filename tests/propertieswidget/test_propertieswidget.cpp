#include "grouplayer.h"
#include "imagelayer.h"
#include "mapdocument.h"
#include "mapobject.h"
#include "objectgroup.h"
#include "preferences.h"
#include "propertieswidget.h"
#include "session.h"
#include "tilelayer.h"
#include "tileset.h"

#include <QCheckBox>
#include <QScopeGuard>
#include <QUndoStack>
#include <QtTest/QtTest>

using namespace Tiled;

class test_PropertiesWidget : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void toggleInfinite_data();
    void toggleInfinite();

private:
    QTemporaryDir mDir;
    std::unique_ptr<PropertiesWidget> mWidget;
};

void test_PropertiesWidget::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QVERIFY(mDir.isValid());
    Session::switchCurrent(mDir.filePath(QStringLiteral("test.tiled-session")));
    mWidget = std::make_unique<PropertiesWidget>();
}

void test_PropertiesWidget::cleanupTestCase()
{
    mWidget.reset();
    Session::deinitialize();
    Preferences::deleteInstance();
}

void test_PropertiesWidget::toggleInfinite_data()
{
    QTest::addColumn<bool>("infinite");
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QList<QPoint>>("tiles");
    QTest::addColumn<QList<QPoint>>("nestedTiles");
    QTest::addColumn<QSize>("newSize");
    QTest::addColumn<QPoint>("offset");

    QTest::newRow("nested-layers") << true << QSize(0, 0)
        << QList<QPoint>{{-3, -2}, {4, 5}} << QList<QPoint>{{6, 1}}
        << QSize(10, 8) << QPoint(3, 2);
    QTest::newRow("keep-size") << true << QSize(10, 8)
        << QList<QPoint>{{2, 2}} << QList<QPoint>()
        << QSize(10, 8) << QPoint();
    QTest::newRow("extend-left") << true << QSize(10, 8)
        << QList<QPoint>{{2, 2}, {-2, 3}} << QList<QPoint>()
        << QSize(12, 8) << QPoint(2, 0);
    QTest::newRow("empty-chunk") << true << QSize(0, 0)
        << QList<QPoint>() << QList<QPoint>()
        << QSize(1, 1) << QPoint();
    QTest::newRow("zero-width") << true << QSize(0, 8)
        << QList<QPoint>() << QList<QPoint>()
        << QSize(1, 1) << QPoint();
    QTest::newRow("enable") << false << QSize(10, 8)
        << QList<QPoint>{{2, 2}} << QList<QPoint>()
        << QSize(10, 8) << QPoint();
}

void test_PropertiesWidget::toggleInfinite()
{
    QFETCH(bool, infinite);
    QFETCH(QSize, size);
    QFETCH(QList<QPoint>, tiles);
    QFETCH(QList<QPoint>, nestedTiles);
    QFETCH(QSize, newSize);
    QFETCH(QPoint, offset);

    Map::Parameters parameters;
    parameters.width = size.width();
    parameters.height = size.height();
    parameters.tileWidth = 16;
    parameters.tileHeight = 24;
    parameters.infinite = infinite;
    auto map = std::make_unique<Map>(parameters);

    auto tileset = Tileset::create(QString(), 16, 24);
    map->addTileset(tileset);
    const Cell cell(tileset->findOrCreateTile(0));

    auto layer = new TileLayer(QString(), QPoint(), size);
    for (QPoint pos : tiles)
        layer->setCell(pos.x(), pos.y(), cell);
    layer->setCell(20, 20, cell);
    layer->setCell(20, 20, Cell());
    map->addLayer(layer);

    auto group = new GroupLayer(QString(), 0, 0);
    auto nested = std::make_unique<TileLayer>(QString(), QPoint(), size);
    for (QPoint pos : nestedTiles)
        nested->setCell(pos.x(), pos.y(), cell);
    group->addLayer(std::move(nested));
    map->addLayer(group);

    auto objects = new ObjectGroup;
    const QPointF position(-100, -200);
    auto object = new MapObject(QString(), QString(), position);
    objects->addObject(object);
    map->addLayer(objects);

    auto image = new ImageLayer(QString(), 0, 0);
    const QPointF imageOffset(5, -7);
    image->setOffset(imageOffset);
    map->addLayer(image);

    MapDocument document(std::move(map));
    mWidget->setDocument(&document);
    const auto reset = qScopeGuard([this] { mWidget->setDocument(nullptr); });

    QCheckBox *checkBox = nullptr;
    for (auto box : mWidget->findChildren<QCheckBox*>()) {
        if (box->text() == QStringLiteral("Infinite")) {
            checkBox = box;
            break;
        }
    }
    QVERIFY(checkBox);
    QCOMPARE(checkBox->isChecked(), infinite);

    auto checkState = [&](bool expectedInfinite, QSize expectedSize, QPoint shift) {
        QCOMPARE(document.map()->infinite(), expectedInfinite);
        QCOMPARE(checkBox->isChecked(), expectedInfinite);
        QCOMPARE(document.map()->size(), expectedSize);
        auto current = document.map()->layerAt(0)->asTileLayer();
        if (!infinite)
            QCOMPARE(current, layer);
        for (QPoint pos : tiles)
            QCOMPARE(current->cellAt(pos + shift), cell);
        for (QPoint pos : nestedTiles)
            QCOMPARE(group->layerAt(0)->asTileLayer()->cellAt(pos + shift), cell);

        const QPointF pixelOffset(shift.x() * 16, shift.y() * 24);
        QVERIFY(objects->objects().contains(object));
        QCOMPARE(object->position(), position + pixelOffset);
        QCOMPARE(image->offset(), imageOffset + pixelOffset);
    };

    checkBox->click();
    auto stack = document.undoStack();
    QCOMPARE(stack->count(), 1);
    QCOMPARE(stack->text(0), QStringLiteral("Change Infinite"));
    checkState(!infinite, newSize, offset);
    stack->undo();
    checkState(infinite, size, QPoint());
    stack->redo();
    checkState(!infinite, newSize, offset);
}

QTEST_MAIN(test_PropertiesWidget)
#include "test_propertieswidget.moc"
