/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include <QPointF>

#include <memory>

class FakeInputPrivate;

/**
 * Moves the pointer and turns the mouse wheel, using KWin's org_kde_kwin_fake_input protocol.
 * KWin only offers it to apps that request it in their desktop file (X-KDE-Wayland-Interfaces).
 * KWin has a virtual input device for as long as this object exists.
 */
class FakeInput
{
public:
    FakeInput();
    ~FakeInput();

    bool isAvailable() const;

    /// Move the pointer to a position in KWin's logical coordinates.
    void movePointer(const QPointF &position);

    /// Turn the wheel. A notch of a real wheel is 15. Positive values scroll down.
    void scroll(qreal amount);

private:
    const std::unique_ptr<FakeInputPrivate> d;
};
