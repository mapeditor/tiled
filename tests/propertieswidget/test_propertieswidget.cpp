#include "map.h"
#include "mapdocument.h"
#include "preferences.h"
#include "propertiesview.h"
#include "propertieswidget.h"
#include "propertyeditorwidgets.h"
#include "session.h"
#include "variantmapproperty.h"

#include <QLineEdit>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QtTest/QtTest>

#include <memory>

using namespace Tiled;

class test_PropertiesWidget : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void doubleClickEmptyAreaAddsProperty();
    void doubleClickPropertyRowDoesNotAddProperty();
    void doubleClickEmptyAreaWithoutDocumentDoesNothing();

private:
    QTemporaryDir mTempDir;
};

static AddValueProperty *findAddValueProperty(GroupProperty *group)
{
    for (auto property : group->subProperties()) {
        if (auto addProperty = qobject_cast<AddValueProperty *>(property))
            return addProperty;
    }
    return nullptr;
}

static QPoint emptyAreaPos(PropertiesView *view)
{
    int maxBottom = 0;
    const auto labels = view->findChildren<PropertyLabel *>();
    for (auto label : labels) {
        if (label->isVisibleTo(view->viewport()))
            maxBottom = std::max(maxBottom, label->mapTo(view->viewport(), label->rect().bottomLeft()).y());
    }

    const QRect vp = view->viewport()->rect();
    const int y = std::min(maxBottom + 40, vp.bottom() - 10);
    return QPoint(vp.center().x(), y);
}

void test_PropertiesWidget::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QVERIFY(mTempDir.isValid());
    Session::switchCurrent(mTempDir.filePath(QStringLiteral("test.tiled-session")));
}

void test_PropertiesWidget::cleanupTestCase()
{
    Session::deinitialize();
    Preferences::deleteInstance();
}

void test_PropertiesWidget::doubleClickEmptyAreaAddsProperty()
{
    auto map = std::make_unique<Map>(Map::Orthogonal, 10, 10, 32, 32);
    MapDocument document(std::move(map));

    PropertiesWidget widget;
    widget.resize(450, 600);
    widget.setDocument(&document);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    auto customProperties = widget.customPropertiesGroup();
    customProperties->setExpanded(false);
    QVERIFY(!findAddValueProperty(customProperties));

    QTest::mouseDClick(widget.propertiesView()->viewport(), Qt::RightButton,
                         Qt::NoModifier, emptyAreaPos(widget.propertiesView()));
    QVERIFY(!customProperties->isExpanded());
    QVERIFY(!findAddValueProperty(customProperties));

    QTest::mouseDClick(widget.propertiesView()->viewport(), Qt::LeftButton,
                         Qt::NoModifier, emptyAreaPos(widget.propertiesView()));

    QVERIFY(customProperties->isExpanded());
    QVERIFY(findAddValueProperty(customProperties));

    auto nameEdit = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(nameEdit);
    QTest::keyClicks(nameEdit, QStringLiteral("health"));
    QTest::keyClick(nameEdit, Qt::Key_Return);

    QVERIFY(!findAddValueProperty(customProperties));
    QVERIFY(document.map()->hasProperty(QStringLiteral("health")));
    QCOMPARE(document.undoStack()->count(), 1);

    document.undoStack()->undo();
    QVERIFY(!document.map()->hasProperty(QStringLiteral("health")));
}

void test_PropertiesWidget::doubleClickPropertyRowDoesNotAddProperty()
{
    auto map = std::make_unique<Map>(Map::Orthogonal, 10, 10, 32, 32);
    map->setProperty(QStringLiteral("hp"), 100);
    MapDocument document(std::move(map));

    PropertiesWidget widget;
    widget.resize(450, 600);
    widget.setDocument(&document);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    auto customProperties = widget.customPropertiesGroup();
    customProperties->setExpanded(true);
    QTRY_VERIFY(static_cast<VariantMapProperty *>(customProperties)->property(QStringLiteral("hp")));

    PropertyLabel *hpLabel = nullptr;
    const auto labels = widget.propertiesView()->findChildren<PropertyLabel *>();
    for (auto label : labels) {
        if (label->text() == QLatin1String("hp")) {
            hpLabel = label;
            break;
        }
    }
    QVERIFY(hpLabel);
    QTest::mouseDClick(hpLabel, Qt::LeftButton, Qt::NoModifier, hpLabel->rect().center());

    QVERIFY(!findAddValueProperty(customProperties));
    QVERIFY(!document.map()->hasProperty(QStringLiteral("health")));
}

void test_PropertiesWidget::doubleClickEmptyAreaWithoutDocumentDoesNothing()
{
    PropertiesWidget widget;
    widget.resize(450, 600);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    QTest::mouseDClick(widget.propertiesView()->viewport(), Qt::LeftButton,
                         Qt::NoModifier, emptyAreaPos(widget.propertiesView()));

    QVERIFY(!findAddValueProperty(widget.customPropertiesGroup()));
}

QTEST_MAIN(test_PropertiesWidget)
#include "test_propertieswidget.moc"
