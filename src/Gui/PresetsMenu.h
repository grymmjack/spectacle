/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include "SpectacleMenu.h"

#include <QQmlEngine>

class QDialog;

/**
 * Presets for the current annotation tool or the selected annotation.
 */
class PresetsMenu : public SpectacleMenu
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    static PresetsMenu *instance();

    // Like popup, but updates the presets first.
    Q_INVOKABLE void popupPresets(QQuickItem *item);

    static PresetsMenu *create(QQmlEngine *engine, QJSEngine *)
    {
        auto inst = instance();
        Q_ASSERT(inst);
        Q_ASSERT(inst->thread() == engine->thread());
        QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
        return inst;
    }

private:
    explicit PresetsMenu(QWidget *parent = nullptr);
    void openDialog(QDialog *dialog);
    void saveAsPreset();
    void managePresets();
    friend class PresetsMenuSingleton;
};
