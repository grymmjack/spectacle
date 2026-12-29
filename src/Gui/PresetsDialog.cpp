/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "PresetsDialog.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QVBoxLayout>

Q_DECLARE_METATYPE(AnnotationPreset)

static AnnotationPreset itemPreset(const QListWidgetItem *item)
{
    return item->data(Qt::UserRole).value<AnnotationPreset>();
}

QString uniquePresetName(const QString &name, const QStringList &names)
{
    auto unique = name;
    for (int i = 2; names.contains(unique); ++i) {
        unique = i18nc("%1 name of a preset, %2 number to make it unique", "%1 %2", name, i);
    }
    return unique;
}

PresetsDialog::PresetsDialog(AnnotationTool::Tool type, const AnnotationPreset &current, QWidget *parent)
    : QDialog(parent)
    , m_type(type)
    , m_current(current)
    , m_list(new QListWidget(this))
{
    setWindowTitle(i18nc("@title:window", "Manage Presets"));
    m_list->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);

    auto buttons = new QVBoxLayout;
    auto addButton = [&](const QString &icon, const QString &text, auto slot) {
        auto button = new QPushButton(QIcon::fromTheme(icon), text, this);
        // So that Enter in the list doesn't press one of these
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, slot);
        buttons->addWidget(button);
        return button;
    };
    auto add = addButton(QStringLiteral("list-add"), i18nc("@action:button", "Add Current Options"), &PresetsDialog::addCurrent);
    add->setToolTip(i18nc("@info:tooltip", "Add a preset with the options that the tool or selected annotation has now"));
    m_update = addButton(QStringLiteral("document-save"), i18nc("@action:button", "Update to Current Options"), &PresetsDialog::updateSelected);
    m_update->setToolTip(i18nc("@info:tooltip", "Replace the options of this preset with those that the tool or selected annotation has now"));
    m_rename = addButton(QStringLiteral("edit-rename"), i18nc("@action:button", "Rename"), [this] {
        m_list->editItem(m_list->currentItem());
    });
    m_delete = addButton(QStringLiteral("edit-delete"), i18nc("@action:button", "Delete"), &PresetsDialog::deleteSelected);
    m_up = addButton(QStringLiteral("go-up"), i18nc("@action:button", "Move Up"), [this] {
        moveSelected(-1);
    });
    m_down = addButton(QStringLiteral("go-down"), i18nc("@action:button", "Move Down"), [this] {
        moveSelected(1);
    });
    buttons->addStretch();

    auto box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, this);
    connect(box, &QDialogButtonBox::accepted, this, &PresetsDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &PresetsDialog::reject);
    connect(box->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
        setPresets(AnnotationPreset::defaultPresetsForType(m_type));
    });

    auto columns = new QHBoxLayout;
    columns->addWidget(m_list, 1);
    columns->addLayout(buttons);
    auto layout = new QVBoxLayout(this);
    layout->addLayout(columns);
    layout->addWidget(box);
    resize(560, 340);

    auto deleteKey = new QShortcut(QKeySequence::Delete, m_list, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteKey, &QShortcut::activated, this, &PresetsDialog::deleteSelected);
    connect(m_list, &QListWidget::currentRowChanged, this, &PresetsDialog::updateButtons);
    connect(m_list, &QListWidget::itemChanged, this, &PresetsDialog::onItemChanged);
    setPresets(AnnotationPreset::presetsForType(m_type));
}

void PresetsDialog::accept()
{
    // Finish renaming, in case that wasn't done by moving the focus
    const auto editor = m_list->viewport()->findChild<QLineEdit *>();
    if (editor && !editor->isHidden() && m_list->currentItem()) {
        m_list->currentItem()->setText(editor->text());
    }
    QList<AnnotationPreset> presets;
    for (int i = 0; i < m_list->count(); ++i) {
        presets.append(itemPreset(m_list->item(i)));
    }
    AnnotationPreset::savePresets(m_type, presets);
    QDialog::accept();
}

void PresetsDialog::setItemPreset(QListWidgetItem *item, const AnnotationPreset &preset)
{
    const QSignalBlocker blocker(m_list);
    item->setText(preset.name);
    item->setIcon(preset.icon(devicePixelRatioF()));
    item->setData(Qt::UserRole, QVariant::fromValue(preset));
    item->setFlags(item->flags() | Qt::ItemIsEditable);
}

void PresetsDialog::setPresets(const QList<AnnotationPreset> &presets)
{
    m_list->clear();
    for (const auto &preset : presets) {
        auto item = new QListWidgetItem;
        setItemPreset(item, preset);
        m_list->addItem(item);
    }
    m_list->setCurrentRow(0);
    updateButtons();
}

QStringList PresetsDialog::names(const QListWidgetItem *except) const
{
    QStringList names;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i) != except) {
            names << itemPreset(m_list->item(i)).name;
        }
    }
    return names;
}

void PresetsDialog::onItemChanged(QListWidgetItem *item)
{
    auto preset = itemPreset(item);
    const auto name = item->text().trimmed();
    // Keep the old name if it was cleared.
    if (!name.isEmpty() && name != preset.name) {
        preset.name = uniquePresetName(name, names(item));
    }
    setItemPreset(item, preset);
}

void PresetsDialog::addCurrent()
{
    auto preset = m_current;
    preset.name = uniquePresetName(i18nc("default name for a preset", "My Preset"), names());
    auto item = new QListWidgetItem;
    setItemPreset(item, preset);
    m_list->addItem(item);
    m_list->setCurrentItem(item);
    updateButtons();
    m_list->editItem(item);
}

void PresetsDialog::updateSelected()
{
    if (const auto item = m_list->currentItem()) {
        auto preset = m_current;
        preset.name = itemPreset(item).name;
        setItemPreset(item, preset);
        m_list->viewport()->update();
    }
}

void PresetsDialog::deleteSelected()
{
    delete m_list->currentItem();
    updateButtons();
}

void PresetsDialog::moveSelected(int offset)
{
    const auto row = m_list->currentRow();
    const auto newRow = row + offset;
    if (row < 0 || newRow < 0 || newRow >= m_list->count()) {
        return;
    }
    m_list->insertItem(newRow, m_list->takeItem(row));
    m_list->setCurrentRow(newRow);
    updateButtons();
}

void PresetsDialog::updateButtons()
{
    const auto row = m_list->currentRow();
    for (auto button : {m_rename, m_update, m_delete}) {
        button->setEnabled(row >= 0);
    }
    m_up->setEnabled(row > 0);
    m_down->setEnabled(row >= 0 && row < m_list->count() - 1);
}

#include "moc_PresetsDialog.cpp"
