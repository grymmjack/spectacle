/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include "Gui/Annotations/AnnotationPreset.h"

#include <QDialog>

class QListWidget;
class QListWidgetItem;
class QPushButton;

// The name, or with a number after it if it's already used.
QString uniquePresetName(const QString &name, const QStringList &names);

/**
 * Rename, update, delete and reorder the presets of a tool. Nothing is saved until it's accepted.
 */
class PresetsDialog : public QDialog
{
    Q_OBJECT

public:
    // `current` has the options for updating a preset.
    PresetsDialog(AnnotationTool::Tool type, const AnnotationPreset &current, QWidget *parent = nullptr);

    void accept() override;

private:
    void setPresets(const QList<AnnotationPreset> &presets);
    QStringList names(const QListWidgetItem *except = nullptr) const;
    void onItemChanged(QListWidgetItem *item);
    void addCurrent();
    void updateSelected();
    void deleteSelected();
    void moveSelected(int offset);
    void updateButtons();
    void setItemPreset(QListWidgetItem *item, const AnnotationPreset &preset);

    const AnnotationTool::Tool m_type;
    const AnnotationPreset m_current;
    QListWidget *const m_list;
    QPushButton *m_rename, *m_update, *m_delete, *m_up, *m_down;
};
