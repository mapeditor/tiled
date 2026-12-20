/*
 * propertieswidget.h
 * Copyright 2013-2023, Thorbjørn Lindeijer <thorbjorn@lindeijer.nl>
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

#pragma once

#include "session.h"
#include "tilededitor_global.h"

#include <QIcon>
#include <QPointer>
#include <QWidget>

class QScrollArea;

namespace Tiled {

class Object;

class AddValueProperty;
class CustomProperties;
class Document;
class GroupProperty;
class ObjectProperties;
class PropertiesView;
class VariantListProperty;

/**
 * The PropertiesWidget combines the PropertiesView with some controls that
 * allow adding and removing properties. It also implements cut, copy and paste
 * actions and the context menu.
 */
class TILED_EDITOR_EXPORT PropertiesWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PropertiesWidget(QWidget *parent = nullptr);
    ~PropertiesWidget() override;

    /**
     * Sets the \a document on which this properties dock will act.
     */
    void setDocument(Document *document);

    GroupProperty *customPropertiesGroup() const;
    PropertiesView *propertiesView() const { return mPropertiesView; }

signals:
    void bringToFront();

public slots:
    void selectCustomProperty(const QString &name, bool focus = true);

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct SelectionState
    {
        QStringList customPropertyNames;
        bool currentObjectHasAllProperties = true;

        VariantListProperty *listProperty = nullptr;
        QList<int> selectedListItems;

        bool canCopy() const;
    };

    SelectionState selectionState() const;

    void currentObjectChanged(Object *object);
    void updateActions();

    void applyObjectExpandedStates();

    void cut();
    bool copy();
    bool copyImpl(const SelectionState &state);
    void paste();
    void showAddValueProperty();
    void addProperty(const QString &name, const QVariant &value);
    void remove();
    void removeImpl(const SelectionState &state);
    void renameSelectedProperty();
    void renameProperty(const QString &name);
    void showContextMenu(const QPoint &pos);

    void retranslateUi();

    QIcon mResetIcon;
    QIcon mRemoveIcon;
    QIcon mAddIcon;
    QIcon mRenameIcon;
    Document *mDocument = nullptr;
    GroupProperty *mRootProperty = nullptr;
    ObjectProperties *mPropertiesObject = nullptr;
    CustomProperties *mCustomProperties = nullptr;
    QPointer<AddValueProperty> mAddValueProperty;
    PropertiesView *mPropertiesView;
    Session::CallbackIterator mObjectExpandedCallback;
    Session::CallbackIterator mCustomExpandedCallback;
    QAction *mActionAddProperty;
    QAction *mActionRemoveProperty;
    QAction *mActionRenameProperty;
};

inline bool PropertiesWidget::copy()
{
    return copyImpl(selectionState());
}

inline void PropertiesWidget::remove()
{
    removeImpl(selectionState());
}

} // namespace Tiled
