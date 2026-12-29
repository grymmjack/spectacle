/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "PresetsMenu.h"
#include "Gui/Annotations/AnnotationPreset.h"
#include "Gui/PresetsDialog.h"
#include "SpectacleCore.h"
#include "WidgetWindowUtils.h"

#include <KLocalizedString>

#include <QDialog>
#include <QInputDialog>
#include <QWindow>

class PresetsMenuSingleton
{
public:
    PresetsMenu self;
};

Q_GLOBAL_STATIC(PresetsMenuSingleton, privatePresetsMenuSelf)

PresetsMenu::PresetsMenu(QWidget *parent)
    : SpectacleMenu(parent)
{
}

PresetsMenu *PresetsMenu::instance()
{
    return &privatePresetsMenuSelf->self;
}

void PresetsMenu::popupPresets(QQuickItem *item)
{
    const auto document = SpectacleCore::instance()->annotationDocument();
    if (!document) {
        return;
    }
    clear();
    const auto presets = AnnotationPreset::presetsForType(AnnotationPreset::currentType(document));
    for (const auto &preset : presets) {
        addAction(preset.icon(devicePixelRatioF()), preset.name, this, [preset] {
            preset.apply(SpectacleCore::instance()->annotationDocument());
        });
    }
    if (!presets.isEmpty()) {
        addSeparator();
    }
    addAction(QIcon::fromTheme(QStringLiteral("document-save-as")), i18nc("@action:inmenu", "Save as Preset…"), this, &PresetsMenu::saveAsPreset);
    addAction(QIcon::fromTheme(QStringLiteral("configure")), i18nc("@action:inmenu", "Manage Presets…"), this, &PresetsMenu::managePresets);
    popup(item);
}

void PresetsMenu::openDialog(QDialog *dialog)
{
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    if (const auto window = getWidgetTransientParent(this)) {
        setWidgetTransientParent(dialog, window);
        // Otherwise it would be behind the region overlay
        dialog->setWindowFlag(Qt::WindowStaysOnTopHint, window->flags().testFlag(Qt::WindowStaysOnTopHint));
    }
    dialog->open();
}

void PresetsMenu::saveAsPreset()
{
    const auto document = SpectacleCore::instance()->annotationDocument();
    // Get these now, because the selection could change while the dialog is open.
    const auto type = AnnotationPreset::currentType(document);
    const auto current = AnnotationPreset::fromCurrent(document);
    QStringList names;
    const auto presets = AnnotationPreset::presetsForType(type);
    for (const auto &preset : presets) {
        names << preset.name;
    }

    auto dialog = new QInputDialog;
    dialog->setWindowTitle(i18nc("@title:window", "Save as Preset"));
    dialog->setLabelText(i18nc("@label:textbox", "Name of the new preset, or choose one to update:"));
    dialog->setComboBoxItems(names);
    dialog->setComboBoxEditable(true);
    connect(dialog, &QInputDialog::textValueChanged, dialog, [dialog, names](const QString &text) {
        dialog->setOkButtonText(names.contains(text.trimmed()) ? i18nc("@action:button overwrite a preset", "Update") : i18nc("@action:button", "Save"));
    });
    dialog->setTextValue(uniquePresetName(i18nc("default name for a preset", "My Preset"), names));
    connect(dialog, &QInputDialog::textValueSelected, dialog, [type, current](const QString &text) {
        auto preset = current;
        preset.name = text.trimmed();
        if (preset.name.isEmpty()) {
            return;
        }
        auto presets = AnnotationPreset::presetsForType(type);
        const auto it = std::ranges::find(presets, preset.name, &AnnotationPreset::name);
        if (it != presets.end()) {
            *it = preset;
        } else {
            presets.append(preset);
        }
        AnnotationPreset::savePresets(type, presets);
    });
    openDialog(dialog);
}

void PresetsMenu::managePresets()
{
    const auto document = SpectacleCore::instance()->annotationDocument();
    openDialog(new PresetsDialog(AnnotationPreset::currentType(document), AnnotationPreset::fromCurrent(document)));
}

#include "moc_PresetsMenu.cpp"
