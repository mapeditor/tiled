/*
 * worldmovemaptool.cpp
 * Copyright 2019, Nils Kuebler <nils-kuebler@web.de>
 *
 * This file is part of Tiled.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "worldmovemaptool.h"

#include "actionmanager.h"
#include "changeworld.h"
#include "documentmanager.h"
#include "layer.h"
#include "map.h"
#include "mapdocument.h"
#include "maprenderer.h"
#include "mapscene.h"
#include "mapview.h"
#include "selectionrectangle.h"
#include "toolmanager.h"
#include "utils.h"
#include "world.h"
#include "worlddocument.h"
#include "zoomable.h"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QToolBar>
#include <QTransform>
#include <QUndoStack>
#include <QtMath>

#include <utility>

using namespace Tiled;

namespace Tiled {

namespace {

// which edges each resize handle moves, in the same order as
// setSelectionScreenRect (corners and edge midpoints)
struct HandleEdges { bool left, right, top, bottom; };

static constexpr HandleEdges handleEdges[HandleCount] = {
    { true,  false, true,  false },     // top-left
    { false, false, true,  false },     // top
    { false, true,  true,  false },     // top-right
    { true,  false, false, false },     // left
    { false, true,  false, false },     // right
    { true,  false, false, true  },     // bottom-left
    { false, false, false, true  },     // bottom
    { false, true,  false, true  },     // bottom-right
};

} // namespace

WorldMoveMapTool::WorldMoveMapTool(QObject *parent)
    : AbstractWorldTool("WorldMoveMapTool",
                        tr("World Tool"),
                        QIcon(QLatin1String(":images/22/world-move-tool.png")),
                        QKeySequence(Qt::Key_N),
                        parent)
    , mCreateMapAction(new QAction(this))
    , mCreatePreview(new SelectionRectangle)
{
    mCreatePreview->setVisible(false);

    mCreateMapAction->setIcon(QIcon(QLatin1String(":images/24/document-new.png")));
    mCreateMapAction->setCheckable(true);
    ActionManager::registerAction(mCreateMapAction, "CreateMapInWorld");
    connect(mCreateMapAction, &QAction::toggled, this, &WorldMoveMapTool::refreshCursor);

    languageChanged();
}

WorldMoveMapTool::~WorldMoveMapTool()
{
}

void WorldMoveMapTool::activate(MapScene *scene)
{
    scene->addItem(mCreatePreview.get());
    AbstractWorldTool::activate(scene);
}

void WorldMoveMapTool::deactivate(MapScene *scene)
{
    scene->removeItem(mCreatePreview.get());
    AbstractWorldTool::deactivate(scene);
}

void WorldMoveMapTool::keyPressed(QKeyEvent *event)
{
    QPointF moveBy;

    switch (event->key()) {
    case Qt::Key_Up:    moveBy = QPointF(0, -1); break;
    case Qt::Key_Down:  moveBy = QPointF(0, 1); break;
    case Qt::Key_Left:  moveBy = QPointF(-1, 0); break;
    case Qt::Key_Right: moveBy = QPointF(1, 0); break;
    case Qt::Key_Escape:
        abortMoving();
        abortResizing();
        abortCreating();
        mClickedUnsavedMap = nullptr;
        return;
    default:
        AbstractWorldTool::keyPressed(event);
        return;
    }

    const Qt::KeyboardModifiers modifiers = event->modifiers();
    if (moveBy.isNull() || (modifiers & Qt::ControlModifier)) {
        event->ignore();
        return;
    }
    MapDocument *document = mapDocument();
    if (!document || !mapCanBeMoved(document) || mDraggingMap || mCreatingMap) {
        event->ignore();    // allow the view to scroll instead
        return;
    }

    const bool moveFast = modifiers & Qt::ShiftModifier;
    if (moveFast)
        moveBy *= 5;

    moveMap(document, moveBy.toPoint());
}

void WorldMoveMapTool::moveMap(MapDocument *document, QPoint moveBy)
{
    auto worldDocument = worldForMap(document);
    if (!worldDocument)
        return;

    const auto prevRect = worldDocument->world()->mapRect(document->fileName());
    const QSize step = snapSize(document);

    // move only the pressed axis, by grid cells in the pressed direction
    QPoint pos = prevRect.topLeft();
    if (moveBy.x() > 0)
        pos.setX((qFloor(qreal(pos.x()) / step.width()) + moveBy.x()) * step.width());
    else if (moveBy.x() < 0)
        pos.setX((qCeil(qreal(pos.x()) / step.width()) + moveBy.x()) * step.width());
    if (moveBy.y() > 0)
        pos.setY((qFloor(qreal(pos.y()) / step.height()) + moveBy.y()) * step.height());
    else if (moveBy.y() < 0)
        pos.setY((qCeil(qreal(pos.y()) / step.height()) + moveBy.y()) * step.height());

    QRect rect = document->renderer()->mapBoundingRect();
    rect.moveTo(pos);

    auto undoStack = worldDocument->undoStack();
    undoStack->push(new SetMapRectCommand(worldDocument, document->fileName(), rect));
}

void WorldMoveMapTool::updateResizingMap(const QPointF &pos,
                                         Qt::KeyboardModifiers modifiers)
{
    const Map *map = mResizingMap->map();
    const MapRenderer *renderer = mResizingMap->renderer();
    const HandleEdges edges = handleEdges[mResizeHandle];

    // ask the renderer what one more column or row adds on screen, since that
    // is only the tile size for orthogonal maps
    const QSize mapSize = map->size();
    const QRect mapRect = renderer->boundingRect(QRect(QPoint(), mapSize));
    const QRect oneMoreColumn = renderer->boundingRect(QRect(QPoint(), mapSize + QSize(1, 0)));
    const QRect oneMoreRow = renderer->boundingRect(QRect(QPoint(), mapSize + QSize(0, 1)));
    const int columnPixels = qMax(1, oneMoreColumn.width() - mapRect.width());
    const int rowPixels = qMax(1, oneMoreRow.height() - mapRect.height());

    // snap the drag to the world grid when enabled, otherwise to whole columns
    // and rows (which is less than the tile size for staggered and hexagonal
    // maps, so snapping to the tile size would skip rows)
    QSize step = worldGridSize(mResizingMap);
    if (step.isEmpty())
        step = QSize(columnPixels, rowPixels);

    int left = mResizeStartWorldRect.left();
    int top = mResizeStartWorldRect.top();
    int right = mResizeStartWorldRect.left() + mResizeStartWorldRect.width();
    int bottom = mResizeStartWorldRect.top() + mResizeStartWorldRect.height();

    const QPoint delta = (pos - mDragStartScenePos).toPoint();
    const bool snapToGrid = !(modifiers & Qt::ControlModifier);

    // snap the drag rather than the resulting edge, since the bounds of a
    // staggered or hexagonal map don't line up with the grid and the edge
    // would otherwise jump as soon as a handle is grabbed
    const auto snap = [&](int amount, int gridStep) {
        return (snapToGrid && gridStep > 0) ? qRound(qreal(amount) / gridStep) * gridStep
                                            : amount;
    };

    if (edges.left)
        left += snap(delta.x(), step.width());
    if (edges.right)
        right += snap(delta.x(), step.width());
    if (edges.top)
        top += snap(delta.y(), step.height());
    if (edges.bottom)
        bottom += snap(delta.y(), step.height());

    // count from the size we started at, so grabbing a handle without dragging
    // leaves the map as it is
    const int widthDragged = right - left - mResizeStartWorldRect.width();
    const int heightDragged = bottom - top - mResizeStartWorldRect.height();
    const int newWidth = qMax(1, mapSize.width() + qRound(qreal(widthDragged) / columnPixels));
    const int newHeight = qMax(1, mapSize.height() + qRound(qreal(heightDragged) / rowPixels));

    // the content only shifts when the left or top edge is the one being moved
    mResizeOffset = QPoint(edges.left ? newWidth - mapSize.width() : 0,
                           edges.top ? newHeight - mapSize.height() : 0);
    mResizeNewSize = QSize(newWidth, newHeight);

    // preview the result, positioned the way resizeMap() will position it
    const QRect newBounds = renderer->boundingRect(QRect(-mResizeOffset, mResizeNewSize));
    const QPoint topLeft = mResizeStartWorldRect.topLeft() + newBounds.topLeft() - mapRect.topLeft();
    setSelectionScreenRect(QRect(topLeft, newBounds.size()).translated(mResizeSceneOffset));

    setStatusInfo(tr("Resize map to %1 x %2").arg(newWidth).arg(newHeight));
}

void WorldMoveMapTool::mouseEntered()
{
}

void WorldMoveMapTool::mousePressed(QGraphicsSceneMouseEvent *event)
{
    if (mDraggingMap || mResizingMap || mCreatingMap)
        return;

    if (event->button() == Qt::LeftButton) {
        MapDocument *map = nullptr;
        const int handle = resizeHandleNear(event->scenePos(), map);
        if (handle != -1 && mapCanBeResized(map)) {
            startResizing(map, handle, event->scenePos());
            return;
        }

        if (mapCanBeMoved(targetMap())) {
            startMoving(targetMap(), event->scenePos());
            return;
        }

        // an unsaved map is opened on release, like saved maps
        MapDocument *target = targetMap();
        if (target && target != mapDocument() && target->fileName().isEmpty()) {
            mClickedUnsavedMap = target;
            return;
        }

        // nothing under the cursor, so drag out the bounds of a new map
        if (canCreateMap()) {
            startCreating(event->scenePos());
            return;
        }
    }

    AbstractWorldTool::mousePressed(event);
}

void WorldMoveMapTool::startResizing(MapDocument *map, int handle,
                                     const QPointF &scenePos)
{
    mResizingMap = map;
    mResizeHandle = handle;
    mDragStartScenePos = scenePos;

    // For maps that are not in a world the position is just 0,0
    QPoint worldPos;
    if (auto worldDocument = worldForMap(mResizingMap))
        worldPos = worldDocument->world()->mapRect(mResizingMap->fileName()).topLeft();

    const QSize sizePixels = mResizingMap->renderer()->mapBoundingRect().size();
    mResizeStartWorldRect = QRect(worldPos, sizePixels);
    mResizeSceneOffset = mapScene()->mapItem(mResizingMap)->pos().toPoint() - worldPos;
    mResizeNewSize = mResizingMap->map()->size();
    mResizeOffset = QPoint(0, 0);
    refreshCursor();
}

void WorldMoveMapTool::startMoving(MapDocument *map, const QPointF &scenePos)
{
    mDraggingMap = map;
    mDraggingMapItem = mapScene()->mapItem(mDraggingMap);
    mDragStartScenePos = scenePos;
    mDraggedMapStartPos = mDraggingMapItem->pos();
    mDragOffset = QPoint(0, 0);
    refreshCursor();
}

// Opens an unsaved map, keeping the view position and zoom like the
// click-to-switch for saved maps does
void WorldMoveMapTool::openUnsavedMap(MapDocument *map)
{
    DocumentManager *manager = DocumentManager::instance();
    MapView *view = manager->viewForDocument(mapDocument());

    QPointF itemPos;
    if (auto item = mapScene()->mapItem(map))
        itemPos = item->pos();

    manager->switchToDocumentAndHandleSimiliarTileset(map,
                                                      view->viewCenter() - itemPos,
                                                      view->zoomable()->scale());
}

// a new map can be dragged out in empty space, but only when the button is on
// or Alt is held
bool WorldMoveMapTool::canCreateMap() const
{
    if (targetMap())
        return false;

    const bool altHeld = QApplication::keyboardModifiers() & Qt::AltModifier;
    if (!mCreateMapAction->isChecked() && !altHeld)
        return false;

    auto worldDocument = worldForMap(mapDocument());
    return worldDocument && worldDocument->world()->canBeModified();
}

void WorldMoveMapTool::startCreating(const QPointF &scenePos)
{
    mCreatingMap = true;
    mCreateStartWorldPos = sceneToWorldPos(scenePos);
    mCreateWorldRect = QRect();
    refreshCursor();
}

void WorldMoveMapTool::updateCreatingMap(const QPointF &pos,
                                         Qt::KeyboardModifiers modifiers)
{
    QPoint from = mCreateStartWorldPos;
    QPoint to = sceneToWorldPos(pos);

    if (!(modifiers & Qt::ControlModifier)) {
        from = snapPoint(from, mapDocument());
        to = snapPoint(to, mapDocument());
    }


    const QRectF rect = QRectF(from, to).normalized();
    mCreateWorldRect = QRect(rect.topLeft().toPoint(), rect.size().toSize());

    mCreatePreview->setRectangle(QRectF(worldToScenePos(mCreateWorldRect.topLeft()),
                                        QSizeF(mCreateWorldRect.size())));
    mCreatePreview->setVisible(true);

    // report the size in tiles like the resize handles do
    const QSize tileSize = mapDocument()->map()->tileSize();
    const int tileWidth = qMax(1, tileSize.width());
    const int tileHeight = qMax(1, tileSize.height());

    setStatusInfo(tr("New map %1 x %2 at %3, %4")
                  .arg(qMax(1, qRound(qreal(mCreateWorldRect.width()) / tileWidth)))
                  .arg(qMax(1, qRound(qreal(mCreateWorldRect.height()) / tileHeight)))
                  .arg(mCreateWorldRect.left())
                  .arg(mCreateWorldRect.top()));
}

void WorldMoveMapTool::finishCreating()
{
    const QRect worldRect = mCreateWorldRect;

    abortCreating();

    // a plain click without a drag should not create a map
    if (worldRect.isEmpty())
        return;

    // switch to the new map right away, so it can be edited
    if (auto map = createMapAt(worldRect))
        openUnsavedMap(map);
}

void WorldMoveMapTool::abortCreating()
{
    if (!mCreatingMap)
        return;

    mCreatingMap = false;
    mCreateWorldRect = QRect();
    mCreatePreview->setVisible(false);

    refreshCursor();
    setStatusInfo(QString());
}

void WorldMoveMapTool::mouseMoved(const QPointF &pos,
                                  Qt::KeyboardModifiers modifiers)
{
    if (mResizingMap) {
        updateResizingMap(pos, modifiers);
        return;
    }

    if (mCreatingMap) {
        updateCreatingMap(pos, modifiers);
        return;
    }

    if (!worldForMap(mDraggingMap) || !mDraggingMap) {
        // target the map whose handle is under the cursor, else hover normally
        MapDocument *map = nullptr;
        const int hoveredHandle = resizeHandleNear(pos, map);
        if (hoveredHandle != -1 && mapCanBeResized(map))
            setTargetMap(map);
        else
            AbstractWorldTool::mouseMoved(pos, modifiers);

        refreshCursor();
        return;
    }

    // use the committed map position to avoid jitter
    const QPoint mapStartPos = worldForMap(mDraggingMap)->world()
                                   ->mapRect(mDraggingMap->fileName()).topLeft();
    const QPoint offset = (pos - mDragStartScenePos).toPoint();

    QPoint newPos = mapStartPos + offset;
    if (!(modifiers & Qt::ControlModifier))
        newPos = snapPoint(newPos, mDraggingMap);

    mDragOffset = newPos - mapStartPos;

    // update preview
    mDraggingMapItem->setPos(mDraggedMapStartPos + mDragOffset);
    updateSelectionRectangle();

    setStatusInfo(tr("Move map to %1, %2 (offset: %3, %4)")
                  .arg(newPos.x())
                  .arg(newPos.y())
                  .arg(mDragOffset.x())
                  .arg(mDragOffset.y()));
}

void WorldMoveMapTool::mouseReleased(QGraphicsSceneMouseEvent *event)
{
    if (mResizingMap) {
        if (event->button() == Qt::LeftButton)
            finishResizing();
        else if (event->button() == Qt::RightButton)
            abortResizing();
        return;
    }

    if (mCreatingMap) {
        if (event->button() == Qt::LeftButton)
            finishCreating();
        else if (event->button() == Qt::RightButton)
            abortCreating();
        return;
    }

    if (mClickedUnsavedMap) {
        auto clickedMap = std::exchange(mClickedUnsavedMap, nullptr);
        if (event->button() == Qt::LeftButton && mapAt(event->scenePos()) == clickedMap)
            openUnsavedMap(clickedMap);
        return;
    }

    if (!mDraggingMap)
        return;

    if (event->button() == Qt::LeftButton) {
        finishMoving();
        return;
    }

    if (event->button() == Qt::RightButton)
        abortMoving();
}

void WorldMoveMapTool::finishResizing()
{
    auto resizedMap = std::exchange(mResizingMap, nullptr);
    mResizeHandle = -1;

    if (mResizeNewSize != resizedMap->map()->size() || !mResizeOffset.isNull())
        resizedMap->resizeMap(mResizeNewSize, mResizeOffset, false);

    updateSelectionRectangle();
    refreshCursor();
    setStatusInfo(QString());
}

void WorldMoveMapTool::finishMoving()
{
    DocumentManager *manager = DocumentManager::instance();
    MapView *view = manager->viewForDocument(mapDocument());

    auto draggedMap = std::exchange(mDraggingMap, nullptr);
    mDraggingMapItem = nullptr;

    if (!mDragOffset.isNull()) {
        if (auto worldDocument = worldForMap(draggedMap)) {
            QRect rect = draggedMap->renderer()->mapBoundingRect();

            auto world = worldDocument->world();
            rect.moveTo(world->mapRect(draggedMap->fileName()).topLeft());
            rect.translate(mDragOffset);

            auto undoStack = worldDocument->undoStack();
            undoStack->push(new SetMapRectCommand(worldDocument, draggedMap->fileName(), rect));
        }
    } else {
        // switch to the document
        manager->switchToDocumentAndHandleSimiliarTileset(draggedMap,
                                                          view->viewCenter() - mDraggedMapStartPos,
                                                          view->zoomable()->scale());
    }

    refreshCursor();
    setStatusInfo(QString());
}

// update the cursor when Alt is pressed or released
void WorldMoveMapTool::modifiersChanged(Qt::KeyboardModifiers)
{
    refreshCursor();
}

void WorldMoveMapTool::languageChanged()
{
    setName(tr("World Tool"));
    mCreateMapAction->setText(tr("Create maps by dragging in empty space (or hold Alt)"));

    AbstractWorldTool::languageChanged();
}

void WorldMoveMapTool::populateToolBar(QToolBar *toolBar)
{
    AbstractWorldTool::populateToolBar(toolBar);

    toolBar->addSeparator();
    toolBar->addAction(mCreateMapAction);
}

void WorldMoveMapTool::refreshCursor()
{
    Qt::CursorShape cursorShape = Qt::ArrowCursor;

    if (mDraggingMap)
        cursorShape = Qt::SizeAllCursor;
    else if (mResizingMap)
        cursorShape = cursorForHandle(mResizeHandle);
    else if (mCreatingMap || canCreateMap())
        cursorShape = Qt::CrossCursor;

    if (cursor().shape() != cursorShape)
        setCursor(cursorShape);
}

void WorldMoveMapTool::abortMoving()
{
    if (!mDraggingMap)
        return;

    mDraggingMapItem->setPos(mDraggedMapStartPos);
    mDraggingMapItem = nullptr;
    mDraggingMap = nullptr;
    updateSelectionRectangle();

    refreshCursor();
    setStatusInfo(QString());
}

void WorldMoveMapTool::abortResizing()
{
    if (!mResizingMap)
        return;

    mResizingMap = nullptr;
    mResizeHandle = -1;
    updateSelectionRectangle();

    refreshCursor();
    setStatusInfo(QString());
}

} // namespace Tiled

#include "moc_worldmovemaptool.cpp"
