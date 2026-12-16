/*
 * rulerwidget.cpp
 * Copyright 2024, Tiled Contributors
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

#include "rulerwidget.h"

#include "mapdocument.h"
#include "maprenderer.h"
#include "mapview.h"
#include "preferences.h"

#include <QPainter>

#include <cmath>

using namespace Tiled;

namespace {

// Minimum distance in pixels between two labels, to keep them readable.
constexpr int kMinimumLabelSpacing = 40;

} // namespace

RulerWidget::RulerWidget(Orientation orientation, MapView *mapView)
    : QWidget(mapView)
    , mOrientation(orientation)
    , mMapView(mapView)
{
    // Rulers sit on top of the viewport; don't let them steal mouse events.
    setAttribute(Qt::WA_TransparentForMouseEvents);
    // Avoid inheriting the view's background.
    setAutoFillBackground(false);
    setAttribute(Qt::WA_NoSystemBackground);
}

void RulerWidget::setMapDocument(MapDocument *mapDocument)
{
    mMapDocument = mapDocument;
    update();
}

void RulerWidget::paintEvent(QPaintEvent *)
{
    const QPalette pal = palette();
    const QColor bgColor = pal.color(QPalette::Window);
    const QColor textColor = pal.color(QPalette::WindowText);
    const QColor tickColor = pal.color(QPalette::Mid);
    const QColor borderColor = pal.color(QPalette::Dark);
    constexpr int fontSize = 9;

    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.fillRect(rect(), bgColor);

    painter.setPen(QPen(borderColor, 1));
    if (mOrientation == Orientation::Horizontal)
        painter.drawLine(rect().bottomLeft(), rect().bottomRight());
    else
        painter.drawLine(rect().topRight(), rect().bottomRight());

    if (!mMapDocument)
        return;

    const MapRenderer *renderer = mMapDocument->renderer();
    Preferences *prefs = Preferences::instance();

    QFont font = painter.font();
    font.setPixelSize(fontSize);
    painter.setFont(font);

    // Map the visible part of the viewport to scene coordinates, so that the
    // renderer can tell us which tile range is visible.
    const QRect vpRect = mMapView->viewport()->rect();
    const QRectF sceneRect = mMapView->mapToScene(vpRect).boundingRect();

    const bool horizontal = (mOrientation == Orientation::Horizontal);

    // Labels go on the major grid, but when it is disabled, or when zooming out
    // would make them overlap, we fall back to a multiple of the tile size that
    // leaves enough room for the labels.
    const QSize gridMajor = prefs->gridMajor();
    const int majorStep = horizontal ? gridMajor.width() : gridMajor.height();

    const QPointF tileOrigin = renderer->tileToPixelCoords(0, 0);
    const QPointF tileNext = renderer->tileToPixelCoords(1, 1);
    const qreal tilePixels = horizontal ? (tileNext.x() - tileOrigin.x())
                                        : (tileNext.y() - tileOrigin.y());
    const qreal tileSpacing = tilePixels * mMapView->transform().m11();

    int labelStep = qMax(majorStep, 1);
    if (tileSpacing > 0 && labelStep * tileSpacing < kMinimumLabelSpacing) {
        const int needed = int(std::ceil(kMinimumLabelSpacing / (tileSpacing * labelStep)));
        labelStep = qMin(labelStep * needed, 1000000);
    }

    if (horizontal) {
        const int xMin = static_cast<int>(std::floor(renderer->pixelToTileCoords(sceneRect.topLeft()).x()));
        const int xMax = static_cast<int>(std::ceil(renderer->pixelToTileCoords(sceneRect.topRight()).x()));

        for (int x = xMin; x <= xMax; ++x) {
            const qreal sceneX = renderer->tileToPixelCoords(x, 0).x();
            const int widgetX = mMapView->mapFromScene(QPointF(sceneX, 0)).x();

            if (widgetX < 0 || widgetX > width())
                continue;

            painter.setPen(QPen(tickColor, 1));

            if (x % labelStep == 0) {
                painter.drawLine(widgetX, height() - 8, widgetX, height());
                painter.setPen(textColor);
                painter.drawText(QRect(widgetX - 20, 2, 40, height() - 10),
                                 Qt::AlignCenter, QString::number(x));
            } else {
                painter.drawLine(widgetX, height() - 4, widgetX, height());
            }
        }
    } else {
        const int yMin = static_cast<int>(std::floor(renderer->pixelToTileCoords(sceneRect.topLeft()).y()));
        const int yMax = static_cast<int>(std::ceil(renderer->pixelToTileCoords(sceneRect.bottomLeft()).y()));

        for (int y = yMin; y <= yMax; ++y) {
            const qreal sceneY = renderer->tileToPixelCoords(0, y).y();
            const int widgetY = mMapView->mapFromScene(QPointF(0, sceneY)).y();

            if (widgetY < 0 || widgetY > height())
                continue;

            painter.setPen(QPen(tickColor, 1));

            if (y % labelStep == 0) {
                painter.drawLine(width() - 8, widgetY, width(), widgetY);
                painter.save();
                painter.setPen(textColor);
                painter.translate(width() / 2, widgetY);
                painter.rotate(-90);
                painter.drawText(QRect(-20, -fontSize / 2 - 1, 40, fontSize + 2),
                                 Qt::AlignCenter, QString::number(y));
                painter.restore();
            } else {
                painter.drawLine(width() - 4, widgetY, width(), widgetY);
            }
        }
    }
}
