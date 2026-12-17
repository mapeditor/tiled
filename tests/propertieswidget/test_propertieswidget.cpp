#include "map.h"
#include "mapdocument.h"
#include "preferences.h"
#include "propertiesview.h"
#include "propertieswidget.h"
#include "propertyeditorwidgets.h"
#include "session.h"
#include "variantmapproperty.h"

#include <QInputDialog>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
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

    void doubleClickCustomPropertyRenamesIt();
    void doubleClickGroupHeaderOnlyTogglesExpansion();
    void doubleClickBuiltInPropertyDoesNotRename();

private:
    QTemporaryDir mTempDir;
};

static PropertyLabel *findVisibleLabel(PropertiesView *view, const QString &text)
{
    const auto labels = view->findChildren<PropertyLabel *>();
    for (auto label : labels) {
        if (label->text() == text && label->isVisibleTo(view->viewport()))
            return label;
    }
    return nullptr;
}

static int visibleInputDialogCount()
{
    int count = 0;
    const auto widgets = QApplication::topLevelWidgets();
    for (auto widget : widgets) {
        if (auto dialog = qobject_cast<QInputDialog *>(widget); dialog && dialog->isVisible())
            ++count;
    }
    return count;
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

void test_PropertiesWidget::doubleClickCustomPropertyRenamesIt()
{
    auto map = std::make_unique<Map>(Map::Orthogonal, 10, 10, 32, 32);
    map->setProperty(QStringLiteral("hp"), 100);
    MapDocument document(std::move(map));

    PropertiesWidget widget;
    widget.resize(450, 600);
    widget.setDocument(&document);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    auto customProperties = static_cast<VariantMapProperty *>(widget.customPropertiesGroup());
    customProperties->setExpanded(true);
    Property *hpProperty = nullptr;
    QTRY_VERIFY((hpProperty = customProperties->property(QStringLiteral("hp"))));
    QVERIFY(widget.propertiesView()->focusProperty(hpProperty, PropertiesView::FocusLabel));

    auto hpLabel = findVisibleLabel(widget.propertiesView(), QStringLiteral("hp"));
    QVERIFY(hpLabel);

    // Right-button double-click should not trigger renaming.
    QTest::mouseDClick(hpLabel, Qt::RightButton, Qt::NoModifier, hpLabel->rect().center());
    QCOMPARE(visibleInputDialogCount(), 0);

    bool dialogAccepted = false;
    QString initialText;
    QTimer::singleShot(0, &widget, [&] {
        const auto widgets = QApplication::topLevelWidgets();
        for (auto topLevel : widgets) {
            auto dialog = qobject_cast<QInputDialog *>(topLevel);
            if (!dialog || !dialog->isVisible())
                continue;
            initialText = dialog->textValue();
            dialog->setTextValue(QStringLiteral("health"));
            dialog->accept();
            dialogAccepted = true;
            break;
        }
    });

    QTest::mouseDClick(hpLabel, Qt::LeftButton, Qt::NoModifier, hpLabel->rect().center());

    QTRY_VERIFY(dialogAccepted);
    QCOMPARE(initialText, QStringLiteral("hp"));
    QTRY_VERIFY(document.map()->hasProperty(QStringLiteral("health")));
    QVERIFY(!document.map()->hasProperty(QStringLiteral("hp")));
    QCOMPARE(document.map()->property(QStringLiteral("health")).toInt(), 100);
    QCOMPARE(document.undoStack()->count(), 1);

    document.undoStack()->undo();
    QVERIFY(document.map()->hasProperty(QStringLiteral("hp")));
    QVERIFY(!document.map()->hasProperty(QStringLiteral("health")));
}

void test_PropertiesWidget::doubleClickGroupHeaderOnlyTogglesExpansion()
{
    auto map = std::make_unique<Map>(Map::Orthogonal, 10, 10, 32, 32);
    MapDocument document(std::move(map));

    PropertiesWidget widget;
    widget.resize(450, 600);
    widget.setDocument(&document);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    auto customProperties = widget.customPropertiesGroup();
    customProperties->setExpanded(true);

    auto headerLabel = findVisibleLabel(widget.propertiesView(), QStringLiteral("Custom Properties"));
    QVERIFY(headerLabel);

    QTest::mouseDClick(headerLabel, Qt::LeftButton, Qt::NoModifier, headerLabel->rect().center());

    QVERIFY(!customProperties->isExpanded());
    QCOMPARE(visibleInputDialogCount(), 0);
}

void test_PropertiesWidget::doubleClickBuiltInPropertyDoesNotRename()
{
    auto map = std::make_unique<Map>(Map::Orthogonal, 10, 10, 32, 32);
    MapDocument document(std::move(map));

    PropertiesWidget widget;
    widget.resize(450, 600);
    widget.setDocument(&document);
    widget.show();
    QVERIFY(QTest::qWaitForWindowExposed(&widget));

    auto orientationLabel = findVisibleLabel(widget.propertiesView(), QStringLiteral("Orientation"));
    QVERIFY(orientationLabel);

    QTest::mouseDClick(orientationLabel, Qt::LeftButton, Qt::NoModifier, orientationLabel->rect().center());

    QCOMPARE(visibleInputDialogCount(), 0);
    QCOMPARE(document.undoStack()->count(), 0);
}

QTEST_MAIN(test_PropertiesWidget)
#include "test_propertieswidget.moc"
