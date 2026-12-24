/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "FakeInput.h"

#include "qwayland-fake-input.h"

#include <QGuiApplication>
#include <QtWaylandClient/QWaylandClientExtensionTemplate>

#include <wayland-client-protocol.h>

using namespace Qt::StringLiterals;

class FakeInputPrivate : public QWaylandClientExtensionTemplate<FakeInputPrivate>, public QtWayland::org_kde_kwin_fake_input
{
public:
    FakeInputPrivate()
        : QWaylandClientExtensionTemplate<FakeInputPrivate>(ORG_KDE_KWIN_FAKE_INPUT_DESTROY_SINCE_VERSION)
    {
        initialize();
        if (isInitialized()) {
            authenticate(u"Spectacle"_s, u"Scrolling screenshot"_s);
        }
    }

    ~FakeInputPrivate() override
    {
        if (isInitialized() && QWaylandClientExtension::version() >= ORG_KDE_KWIN_FAKE_INPUT_DESTROY_SINCE_VERSION) {
            destroy();
            flush();
        }
    }

    // Send requests now instead of when Qt next gets around to it.
    static void flush()
    {
        if (auto app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
            wl_display_flush(app->display());
        }
    }
};

FakeInput::FakeInput()
    : d(new FakeInputPrivate)
{
}

FakeInput::~FakeInput() = default;

bool FakeInput::isAvailable() const
{
    return d->isInitialized() && d->QWaylandClientExtension::version() >= ORG_KDE_KWIN_FAKE_INPUT_POINTER_MOTION_ABSOLUTE_SINCE_VERSION;
}

void FakeInput::movePointer(const QPointF &position)
{
    d->pointer_motion_absolute(wl_fixed_from_double(position.x()), wl_fixed_from_double(position.y()));
    FakeInputPrivate::flush();
}

void FakeInput::scroll(qreal amount)
{
    d->axis(WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_double(amount));
    FakeInputPrivate::flush();
}
