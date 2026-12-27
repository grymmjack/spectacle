/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include "ScrollStitcher.h"

#include <QElapsedTimer>
#include <QEventLoopLocker>
#include <QObject>
#include <QPointF>
#include <QRect>
#include <QTimer>

#include <memory>

class FakeInput;
class QQmlEngine;
class QQuickView;
struct ResultVariant;

/**
 * Takes a scrolling screenshot: turns the mouse wheel over an area of the screen, takes a
 * screenshot after each turn and joins them, until the content stops moving.
 *
 * Content that is too long for a QImage to be useful is handed over in pieces: rowsCaptured() is
 * emitted for each, and finished() has the rest. No rows are lost or repeated in between.
 *
 * Needs KWin on Wayland. Make one object per screenshot. It emits finished() or failed() once.
 */
class ScrollCapture : public QObject
{
    Q_OBJECT
    /// Height of everything captured so far, in pixels.
    Q_PROPERTY(int capturedHeight READ capturedHeight NOTIFY capturedHeightChanged FINAL)

public:
    enum Outcome {
        Complete, ///< Reached the end
        Stopped, ///< Stopped by the user
        TooLong, ///< Reached the limit, for content that has no end
        NothingScrolled, ///< The image is just the selected area
        LostTrack, ///< The next part couldn't be lined up, so the image ends early
    };
    Q_ENUM(Outcome)

    /// Selections lower than this (in logical pixels) leave too little overlap between pages.
    static constexpr int MinimumHeight = 80;

    static bool isSupported();

    /// @param area the area to capture, in KWin's logical coordinates
    ScrollCapture(const QRect &area, QQmlEngine *engine, QObject *parent = nullptr);
    ~ScrollCapture() override;

    void start();

    /// Finish with what has been captured so far.
    Q_INVOKABLE void stop();

    /// End without emitting anything.
    void cancel();

    int capturedHeight() const;

Q_SIGNALS:
    void capturedHeightChanged();
    /// These rows are complete, and more follow. Only emitted for long content.
    void rowsCaptured(const QImage &image);
    void finished(const QImage &image, ScrollCapture::Outcome outcome);
    void failed(const QString &message);

private:
    void showOverlay();
    void takeScreenshot();
    void onScreenshot(const ResultVariant &result);
    void onSettled(const QImage &image);
    void scroll(qreal amount);
    void finish(Outcome outcome);
    void fail(const QString &message);
    void end();
    int maxImageHeight() const;

    const QRect m_area;
    QQmlEngine *const m_engine;
    // There may be no other window that keeps Spectacle running.
    QEventLoopLocker m_eventLoopLocker;
    std::unique_ptr<FakeInput> m_input;
    std::unique_ptr<QQuickView> m_overlay;
    ScrollStitcher m_stitcher;
    QTimer m_screenshotTimer;
    QElapsedTimer m_sinceScroll;
    QPointF m_pointerBefore;

    QImage m_accepted; ///< The last screenshot added to the stitched image
    QImage m_previous; ///< The last screenshot taken
    bool m_moved = false; ///< Whether the content changed since the last scroll
    qreal m_amount = 0; ///< How far the wheel turned since m_accepted
    qreal m_maxAmount; ///< Never turn the wheel further than this at once
    int m_patience; ///< How long to wait for missing content, in ms
    int m_waited = 0; ///< How long it has waited for that since the last scroll
    qreal m_pixelsPerAmount = 0; ///< Measured: how far this app scrolls
    bool m_handingOver = false; ///< Whether rowsCaptured() has been emitted
    int m_unmovedCount = 0;
    int m_lateCount = 0; ///< How often content loaded without the area scrolling
    int m_noMatchCount = 0;
    bool m_done = false;
};
