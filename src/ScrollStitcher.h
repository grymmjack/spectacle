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
 *
 * Pictures that load late are filled in: where the next screenshot shows the same part of the
 * content with more in it, that is what ends up in the result.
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

    /// How many rows the last added image filled in, because their content had not loaded before.
    int lastFilledIn() const;

    /**
     * Whether something seems to be missing in this screenshot: a part that normally has something
     * in it all the way down, such as a column of pictures, has a much longer gap than usual.
     */
    bool looksIncomplete(const QImage &image) const;

    /// How many rows of the area scroll, i.e. are not part of a sticky header or footer.
    int scrollingHeight() const;

    /// The size of the stitched image so far, without the rows that were taken out.
    QSize size() const;

    /// How many rows have been stitched, including the ones that were taken out.
    int totalHeight() const;

    /// The stitched image so far, without the rows that were taken out.
    QImage result() const;

    /**
     * Take the top rows out of the stitched image, so that it doesn't grow without end. What's
     * left continues exactly where they stop. A sticky footer can't be taken, as it belongs at
     * the very end: then the returned image is lower than asked for.
     */
    QImage takeTop(int rows);

    /// Whether two images show the same thing, apart from details like a blinking text cursor.
    static bool isSame(const QImage &a, const QImage &b);

private:
    QImage rows(int from, int to, bool withFooter) const;
    int fillIn(const QImage &image, const cv::Mat &after, int shift, int header);
    void replaceRow(int row, const uchar *data);

    struct Strip {
        QImage image; ///< The last `shift + footer` rows of a screenshot
        int shift;
        int footer;
    };

    QImage m_first;
    QImage m_last;
    cv::Mat m_lastReduced;
    QList<Strip> m_strips;
    int m_taken = 0;
    int m_lastShift = 0;
    int m_lastFilledIn = 0;
    QList<std::vector<int>> m_gaps; ///< Longest gap per column of recent images, see longestGaps()
    int m_header = 0;
    int m_footer = 0;
};
