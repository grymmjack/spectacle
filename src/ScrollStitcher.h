/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include <QImage>
#include <QList>

#include <opencv2/core.hpp>

/**
 * Joins screenshots of the same area, taken while its content scrolls down, into one tall image.
 *
 * How far the content moved is measured from the images themselves, because apps turn the same
 * wheel event into very different distances. Parts that stay in place are recognized:
 * - sticky headers and footers appear once in the result, not once per page;
 * - sidebars and a scroll bar on the right edge don't disturb the measurement.
 */
class ScrollStitcher
{
public:
    enum Result {
        Added, ///< The image's new rows were added
        Unmoved, ///< The image shows the same content as the last one
        NoMatch, ///< The image shares no recognizable content with the last one; it was not added
    };

    /**
     * Add the next screenshot. All of them must have the same size.
     * @param expectedShift how many pixels the content probably moved, or 0 if unknown. Only used
     * to choose between equally good positions in repetitive content.
     */
    Result add(const QImage &image, int expectedShift = 0);

    /// How many pixels the content moved between the last two added images.
    int lastShift() const;

    /// How many rows of the area scroll, i.e. are not part of a sticky header or footer.
    int scrollingHeight() const;

    /// The size of the stitched image so far.
    QSize size() const;

    QImage result() const;

    /// Whether two images show the same thing, apart from details like a blinking text cursor.
    static bool isSame(const QImage &a, const QImage &b);

private:
    struct Strip {
        QImage image; ///< The last `shift + footer` rows of a screenshot
        int shift;
        int footer;
    };

    QImage m_first;
    QImage m_last;
    cv::Mat m_lastReduced;
    QList<Strip> m_strips;
    int m_lastShift = 0;
    int m_header = 0;
    int m_footer = 0;
};
