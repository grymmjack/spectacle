/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "ScrollCapture.h"

#include "Config.h"
#include "Platforms/FakeInput.h"
#include "Platforms/ImagePlatformKWin.h"
#include "spectacle_debug.h"

#include <KLocalizedString>
#include <KWindowSystem>
#include <LayerShellQt/Window>

#include <QCursor>
#include <QGuiApplication>
#include <QQuickView>
#include <QScreen>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// How long the selection overlay may take to disappear.
static constexpr auto StartDelay = 300ms;
// Time between screenshots while waiting for smooth scrolling to end.
static constexpr auto SettleInterval = 60ms;
// How long an app may take to start scrolling.
static constexpr int ReactionTime = 500;
// Stop waiting for content that never stands still, e.g. a video.
static constexpr int SettleTimeout = 2000;
// Extra time for pages that load more when you reach the end.
static constexpr auto LoadMoreDelay = 1000ms;

// The first turn of the wheel is one notch: some apps scroll 10 times as far as others.
static constexpr qreal FirstAmount = 15;
// Scroll this much of the scrolling part's height at once. The rest is overlap. Less than half, so
// that everything is seen twice: pictures that weren't loaded the first time get filled in.
static constexpr qreal PageFraction = 0.48;
// How long to wait for something that seems to be missing, such as pictures that load slowly.
// Less and less if that turns out to be in vain.
static constexpr int MaxPatience = 4000;
static constexpr int MinPatience = 500;
static constexpr auto LoadingInterval = 150ms;

// The largest image to finish with. QPainter can't draw beyond 32767 pixels, and a screenshot being
// annotated is in memory several times at 4 bytes per pixel. Longer content is handed over in pieces.
static constexpr int MaxImageHeight = 32000;
static constexpr int MaxImagePixels = 120'000'000;
// For pages that load more forever.
static constexpr int MaxTotalHeight = 1'000'000;

bool ScrollCapture::isSupported()
{
    return KWindowSystem::isPlatformWayland();
}

ScrollCapture::ScrollCapture(const QRect &area, QQmlEngine *engine, QObject *parent)
    : QObject(parent)
    , m_area(area)
    , m_engine(engine)
    , m_maxAmount(FirstAmount)
    , m_patience(MaxPatience)
{
    m_screenshotTimer.setSingleShot(true);
    connect(&m_screenshotTimer, &QTimer::timeout, this, &ScrollCapture::takeScreenshot);
}

ScrollCapture::~ScrollCapture() = default;

void ScrollCapture::start()
{
    m_input = std::make_unique<FakeInput>();
    if (!m_input->isAvailable()) {
        // Not from within start(), so that callers can finish what they are doing.
        QMetaObject::invokeMethod(
            this,
            [this] {
                fail(i18nc("@info", "KWin did not allow Spectacle to scroll. Scrolling screenshots need Spectacle's desktop file to be installed."));
            },
            Qt::QueuedConnection);
        return;
    }
    m_pointerBefore = QCursor::pos();
    // Keep the pointer out of the first screenshot's area, so that nothing in it is highlighted.
    const QPointF outside[] = {
        {m_area.center().x() + 0.5, m_area.bottom() + 6.0},
        {m_area.center().x() + 0.5, m_area.top() - 6.0},
        {m_area.right() + 6.0, m_area.center().y() + 0.5},
        {m_area.left() - 6.0, m_area.center().y() + 0.5},
    };
    for (const auto &position : outside) {
        if (QGuiApplication::screenAt(position.toPoint())) {
            m_input->movePointer(position);
            break;
        }
    }
    showOverlay();
    m_sinceScroll.start();
    m_screenshotTimer.start(StartDelay);
}

void ScrollCapture::stop()
{
    if (m_done) {
        return;
    }
    if (m_accepted.isNull()) {
        // Too early to have anything. Finish after the first screenshot.
        m_maxAmount = 0;
        return;
    }
    finish(Stopped);
}

void ScrollCapture::cancel()
{
    if (!m_done) {
        end();
    }
}

int ScrollCapture::capturedHeight() const
{
    return m_stitcher.totalHeight();
}

int ScrollCapture::maxImageHeight() const
{
    return std::min(MaxImageHeight, MaxImagePixels / std::max(1, m_accepted.width()));
}

void ScrollCapture::showOverlay()
{
    // An outline around the area plus a status label. It lets the mouse through, but takes the
    // keyboard so that Esc works. It must not draw anything inside the area.
    auto screen = QGuiApplication::screenAt(m_area.center());
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    QQuickWindow::setDefaultAlphaBuffer(true);
    m_overlay = std::make_unique<QQuickView>(m_engine, nullptr);
    m_overlay->setScreen(screen);
    m_overlay->setGeometry(screen->geometry());
    m_overlay->setColor(Qt::transparent);
    m_overlay->setResizeMode(QQuickView::SizeRootObjectToView);
    m_overlay->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::WindowTransparentForInput);
    if (auto window = LayerShellQt::Window::get(m_overlay.get())) {
        using LayerShellQt::Window;
        window->setScope(u"spectacle-scroll-capture"_s);
        window->setLayer(Window::LayerOverlay);
        window->setAnchors(Window::Anchors::fromInt(Window::AnchorTop | Window::AnchorBottom | Window::AnchorLeft | Window::AnchorRight));
        window->setExclusiveZone(-1);
        window->setKeyboardInteractivity(Window::KeyboardInteractivityExclusive);
    }
    m_overlay->setInitialProperties({
        {u"capture"_s, QVariant::fromValue(this)},
        {u"area"_s, QRectF(m_area.translated(-screen->geometry().topLeft()))},
    });
    m_overlay->setSource(QUrl("%1/Gui/ScrollCaptureOverlay.qml"_L1.arg(SPECTACLE_QML_PATH)));
    m_overlay->show();
}

void ScrollCapture::takeScreenshot()
{
    auto source = new ScreenShotSourceArea2(m_area, ImagePlatformKWin::ScreenShotFlag::NativeSize);
    source->setParent(this);
    connect(source, &ScreenShotSource2::finished, this, [this, source](const ResultVariant &result) {
        source->deleteLater();
        if (!m_done) {
            onScreenshot(result);
        }
    });
}

void ScrollCapture::onScreenshot(const ResultVariant &result)
{
    if (result.index() != ResultVariant::Image) {
        if (!m_accepted.isNull()) {
            finish(LostTrack);
        } else {
            fail(result.index() == ResultVariant::ErrorString ? std::get<ResultVariant::ErrorString>(result) : QString());
        }
        return;
    }
    const QImage image = std::get<ResultVariant::Image>(result);
    const bool still = !m_previous.isNull() && ScrollStitcher::isSame(image, m_previous);
    m_previous = image;
    m_moved = m_moved || m_accepted.isNull() || !ScrollStitcher::isSame(image, m_accepted);

    const auto elapsed = m_sinceScroll.elapsed();
    if (!((still && (m_moved || elapsed > ReactionTime)) || elapsed > SettleTimeout + m_waited)) {
        m_screenshotTimer.start(SettleInterval);
        return;
    }
    if (m_moved && m_stitcher.looksIncomplete(image)) {
        if (m_waited < m_patience) {
            m_waited += std::chrono::milliseconds(LoadingInterval).count();
            m_screenshotTimer.start(LoadingInterval);
            return;
        }
        m_patience = std::max(MinPatience, m_patience / 2);
    } else {
        m_patience = m_waited > 0 ? MaxPatience : std::min(MaxPatience, m_patience * 5 / 4);
    }
    onSettled(image);
}

void ScrollCapture::onSettled(const QImage &image)
{
    const bool first = m_accepted.isNull();
    const auto result = m_stitcher.add(image, qRound(m_amount * m_pixelsPerAmount));
    qCDebug(SPECTACLE_LOG) << "Scroll capture: wheel" << m_amount << "result" << result << "moved" << m_stitcher.lastShift() << "height" << capturedHeight() << "filled in" << m_stitcher.lastFilledIn() << "waited" << m_waited;

    if (result == ScrollStitcher::NoMatch) {
        // Scrolled too far, or the content changed. Go back half of the way and look again.
        if (++m_noMatchCount > 3) {
            finish(LostTrack);
            return;
        }
        const qreal back = m_amount / 2;
        m_maxAmount = std::max(back, 1.0);
        scroll(-back);
        m_amount = back;
        return;
    }

    if (result == ScrollStitcher::Unmoved) {
        // Still loading at the end. But don't wait forever for something that keeps changing.
        if (m_stitcher.lastFilledIn() > 0 && ++m_lateCount <= 5) {
            m_unmovedCount = 0;
        }
        if (++m_unmovedCount > 1) {
            finish(m_accepted.height() == capturedHeight() ? NothingScrolled : Complete);
            return;
        }
        // Probably the end, but try once more in case the page loads more content.
        const qreal amount = std::max(m_amount, FirstAmount);
        QTimer::singleShot(LoadMoreDelay, this, [this, amount] {
            if (!m_done) {
                scroll(amount);
                m_amount = amount;
            }
        });
        return;
    }

    m_accepted = image;
    m_unmovedCount = 0;
    m_lateCount = 0;
    m_noMatchCount = 0;
    Q_EMIT capturedHeightChanged();
    if (m_maxAmount <= 0) {
        finish(Stopped);
        return;
    }
    // Keep one screenful: it can still be filled in.
    if (m_handingOver || m_stitcher.size().height() > maxImageHeight()) {
        const auto rows = m_stitcher.takeTop(m_stitcher.size().height() - m_accepted.height());
        if (!rows.isNull()) {
            m_handingOver = true;
            Q_EMIT rowsCaptured(rows);
            if (m_done) {
                return; // stopped by the receiver
            }
        }
        if (capturedHeight() >= MaxTotalHeight) {
            finish(TooLong);
            return;
        }
    }

    if (first) {
        m_amount = FirstAmount;
    } else {
        // The largest distance seen is the safe one: scrolling stops short at the end of a page.
        m_pixelsPerAmount = std::max(m_pixelsPerAmount, m_stitcher.lastShift() / m_amount);
        const qreal page = m_stitcher.scrollingHeight() * PageFraction / m_pixelsPerAmount;
        // Approach a full page in steps, as the distance may not grow evenly.
        m_maxAmount = std::max(m_maxAmount, m_amount) * 4;
        m_amount = std::clamp(page, 1.0, std::max(1.0, m_maxAmount));
    }
    scroll(m_amount);
}

void ScrollCapture::scroll(qreal amount)
{
    // Scroll wheel events go to what's under the pointer, so put it (back) over the area. In the
    // upper part, so that anything lighting up under it is not in the rows that get added.
    m_input->movePointer(QPointF(m_area.x() + m_area.width() / 2.0, m_area.y() + m_area.height() / 4.0));
    m_input->scroll(amount);
    m_moved = false;
    m_waited = 0;
    m_previous = {};
    m_sinceScroll.start();
    m_screenshotTimer.start(SettleInterval);
}

void ScrollCapture::finish(Outcome outcome)
{
    end();
    qCDebug(SPECTACLE_LOG) << "Scroll capture: finished" << outcome << "height" << capturedHeight() << "in pieces" << m_handingOver;
    Q_EMIT finished(m_stitcher.result(), outcome);
}

void ScrollCapture::fail(const QString &message)
{
    if (m_done) {
        return;
    }
    end();
    Q_EMIT failed(message);
}

void ScrollCapture::end()
{
    m_done = true;
    m_screenshotTimer.stop();
    if (m_input->isAvailable()) {
        m_input->movePointer(m_pointerBefore);
    }
    m_input.reset();
    if (m_overlay) {
        // stop() can be called by the overlay itself.
        m_overlay->hide();
        m_overlay.release()->deleteLater();
    }
}

#include "moc_ScrollCapture.cpp"
