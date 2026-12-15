/*
 * imagelayeritem.cpp
 * Copyright 2008-2009, Thorbjørn Lindeijer <thorbjorn@lindeijer.nl>
 * Copyright 2011, Gregory Nickonov <gregory@nickonov.ru>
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

#include "imagelayeritem.h"

#include "mapdocument.h"
#include "maprenderer.h"
#include "mapscene.h"

#include <QPainter>
#include <QStyleOptionGraphicsItem>

using namespace Tiled;

ImageLayerItem::ImageLayerItem(ImageLayer *layer, MapDocument *mapDocument, QGraphicsItem *parent)
    : LayerItem(layer, parent)
    , mMapDocument(mapDocument)
{
    setFlag(QGraphicsItem::ItemUsesExtendedStyleOption);

    syncWithImageLayer();
}

void ImageLayerItem::syncWithImageLayer()
{
    prepareGeometryChange();
    mBoundingRect = mMapDocument->renderer()->boundingRect(imageLayer());
}

QRectF ImageLayerItem::boundingRect() const
{
    return mBoundingRect;
}

void ImageLayerItem::paint(QPainter *painter,
                           const QStyleOptionGraphicsItem *option,
                           QWidget *)
{
    // TODO: Display a border around the layer when selected
    MapRenderer *renderer = mMapDocument->renderer();
    QPointF offset = static_cast<MapScene*>(scene())->absolutePositionForLayer(*imageLayer());
    QRectF clip = QRectF(renderer->mapBoundingRect()).translated(-offset);
    QRectF exposed = option->exposedRect;

    // Clips the layer to the map's size
    exposed &= clip;
    if (exposed.isNull())
        exposed = clip;

    painter->setCompositionMode(layer()->compositionMode());
    renderer->drawImageLayer(painter, imageLayer(), exposed);
}
