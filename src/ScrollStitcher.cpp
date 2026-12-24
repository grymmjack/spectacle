/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "ScrollStitcher.h"

#include <QColorSpace>

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace
{
// Gray levels (0-255) by which pixels may differ and still count as equal.
constexpr int Tolerance = 8;
// Images are compared at full height, but squeezed to at most this many columns.
constexpr int MaxColumns = 320;
// A smaller fraction of changed pixels than this is a blinking cursor or the like.
constexpr double NoChange = 0.001;
// The largest fraction of edge pixels that may disagree at the right position.
constexpr double MaxMismatch = 0.3;
// The same when new edges are ignored. What was there before should still be there, except for the
// edge of a picture that had only loaded in part.
constexpr double MaxLost = 0.2;

// Grayscale, full height, few columns, and without the right edge, where scroll bars are.
cv::Mat reduced(const QImage &image)
{
    const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
    const int scrollBar = std::min(qRound(20 * image.devicePixelRatio()), gray.width() / 10);
    const cv::Mat mat(gray.height(), gray.width() - scrollBar, CV_8U, const_cast<uchar *>(gray.constBits()), gray.bytesPerLine());
    cv::Mat out;
    cv::resize(mat, out, cv::Size(std::min(mat.cols, MaxColumns), mat.rows), 0, 0, cv::INTER_AREA);
    return out;
}

// 255 where a and b differ, 0 elsewhere.
cv::Mat difference(const cv::Mat &a, const cv::Mat &b)
{
    cv::Mat diff;
    cv::absdiff(a, b, diff);
    cv::threshold(diff, diff, Tolerance, 255, cv::THRESH_BINARY);
    return diff;
}

// 255 where a pixel differs from the one above it.
cv::Mat edges(const cv::Mat &mat)
{
    cv::Mat out = cv::Mat::zeros(mat.size(), CV_8U);
    if (mat.rows > 1) {
        difference(mat.rowRange(1, mat.rows), mat.rowRange(0, mat.rows - 1)).copyTo(out.rowRange(1, mat.rows));
    }
    return out;
}

// For each of a few columns, the largest number of rows in a row with nothing in them.
std::vector<int> longestGaps(const cv::Mat &mat)
{
    constexpr int Columns = 16;
    const cv::Mat edge = edges(mat);
    std::vector<int> gaps(Columns, 0);
    for (int i = 0; i < Columns; ++i) {
        const cv::Mat column = edge.colRange(edge.cols * i / Columns, std::max(edge.cols * i / Columns + 1, edge.cols * (i + 1) / Columns));
        int gap = 0;
        for (int y = 0; y < column.rows; ++y) {
            gap = cv::countNonZero(column.row(y)) > 0 ? 0 : gap + 1;
            gaps[i] = std::max(gaps[i], gap);
        }
    }
    return gaps;
}

cv::Mat selectColumns(const cv::Mat &mat, const std::vector<int> &columns)
{
    cv::Mat out(mat.rows, int(columns.size()), CV_8U);
    for (int y = 0; y < mat.rows; ++y) {
        const uchar *from = mat.ptr(y);
        uchar *to = out.ptr(y);
        for (size_t i = 0; i < columns.size(); ++i) {
            to[i] = from[columns[i]];
        }
    }
    return out;
}

// Every step-th row of a range of rows, without copying.
cv::Mat sampleRows(const cv::Mat &mat, int first, int count, int step)
{
    return cv::Mat((count + step - 1) / step, mat.cols, CV_8U, const_cast<uchar *>(mat.ptr(first)), mat.step * step);
}

// How far the content of `before` moved up to look like `after`, or -1 if that can't be told.
// Both contain only rows and columns that scroll. With ignoreNew, content that appeared in `after`
// where `before` was flat doesn't count, such as pictures that have loaded in the meantime.
int findShift(const cv::Mat &before, const cv::Mat &after, int expectedShift, bool ignoreNew)
{
    const int height = before.rows;
    // Without some overlap there is nothing to compare.
    // More of it when less is compared.
    const int maxShift = height - std::max(8, ignoreNew ? height / 4 : height / 10);
    if (maxShift < 1) {
        return -1;
    }
    cv::Mat edgesBefore = edges(before);
    if (ignoreNew && height > 1) {
        // Compare both sides of an edge. Otherwise positions a few rows off look just as good, as
        // the edges in `after` that would tell are ignored.
        const cv::Mat below = edgesBefore.rowRange(1, height).clone();
        cv::bitwise_or(edgesBefore.rowRange(0, height - 1), below, edgesBefore.rowRange(0, height - 1));
    }
    const cv::Mat edgesAfter = edges(after);
    const double allEdges = ignoreNew ? cv::countNonZero(edgesBefore) : (cv::countNonZero(edgesBefore) + cv::countNonZero(edgesAfter)) / 2.0;
    if (allEdges < 20) {
        return -1; // blank
    }

    // Only pixels at edges are compared: flat areas match nearly everywhere, and a row that lights
    // up under the pointer is a flat change. The prior keeps a small overlap with little in it
    // from winning by chance.
    // With ignoreNew that would favor pictures which scrolled out of view, so it's a fixed number.
    const double prior = ignoreNew ? 20 : allEdges * 0.03;
    std::vector<double> scores(maxShift + 1);
    std::vector<double> mismatches(maxShift + 1);
    std::vector<double> totals(maxShift + 1);
    cv::Mat diff;
    cv::Mat either;
    for (int shift = 0; shift <= maxShift; ++shift) {
        const int overlap = height - shift;
        const int step = std::max(1, overlap / 400);
        cv::absdiff(sampleRows(before, shift, overlap, step), sampleRows(after, 0, overlap, step), diff);
        cv::threshold(diff, diff, Tolerance, 255, cv::THRESH_BINARY);
        if (ignoreNew) {
            either = sampleRows(edgesBefore, shift, overlap, step);
        } else {
            cv::bitwise_or(sampleRows(edgesBefore, shift, overlap, step), sampleRows(edgesAfter, 0, overlap, step), either);
        }
        const double total = double(cv::countNonZero(either)) * step;
        cv::bitwise_and(diff, either, diff);
        const double wrong = double(cv::countNonZero(diff)) * step;
        scores[shift] = (wrong + prior) / (total + prior);
        mismatches[shift] = wrong / std::max(total, 1.0);
        totals[shift] = total;
    }

    const int best = std::min_element(scores.cbegin(), scores.cend()) - scores.cbegin();
    const bool matches = ignoreNew ? mismatches[best] <= MaxLost && totals[best] >= 100 : scores[best] <= MaxMismatch;
    if (!matches) {
        return -1;
    }
    // Repetitive content fits in several positions: take the one nearest to what's expected.
    int found = -1;
    for (int shift = 0; shift <= maxShift; ++shift) {
        const bool asGood = mismatches[shift] <= mismatches[best] + 0.01 && scores[shift] <= scores[best] + 0.1;
        if (asGood && (found < 0 || std::abs(shift - expectedShift) < std::abs(found - expectedShift))) {
            found = shift;
        }
    }
    // Neighbors of the right position can be nearly as good. Settle on the best of them.
    while (found > 0 && scores[found - 1] < scores[found]) {
        --found;
    }
    while (found < maxShift && scores[found + 1] < scores[found]) {
        ++found;
    }
    return found;
}
}

ScrollStitcher::Result ScrollStitcher::add(const QImage &image, int expectedShift)
{
    m_lastFilledIn = 0;
    const cv::Mat after = reduced(image);
    if (m_first.isNull()) {
        m_first = m_last = image;
        m_lastReduced = after;
        m_gaps.append(longestGaps(after));
        return Added;
    }
    if (image.size() != m_first.size()) {
        return NoMatch;
    }

    const cv::Mat before = m_lastReduced;
    const cv::Mat changed = difference(before, after);
    const double changedFraction = double(cv::countNonZero(changed)) / double(changed.total());
    if (changedFraction < NoChange) {
        return Unmoved;
    }

    // Rows at the top and bottom that stayed the same: a sticky header and footer, or blank rows
    // (treating those as sticky does no harm).
    auto rowStayed = [&changed](int y) {
        return cv::countNonZero(changed.row(y)) <= changed.cols / 100;
    };
    int header = 0;
    while (header < changed.rows && rowStayed(header)) {
        ++header;
    }
    int footer = 0;
    while (footer < changed.rows - header && rowStayed(changed.rows - 1 - footer)) {
        ++footer;
    }
    const int scrolling = changed.rows - header - footer;

    int shift = -1;
    if (scrolling > 0) {
        const cv::Range rows(header, header + scrolling);
        // Leave out columns that stayed the same, such as a sidebar.
        std::vector<int> columns;
        for (int x = 0; x < changed.cols; ++x) {
            if (cv::countNonZero(changed(rows, cv::Range(x, x + 1))) > scrolling / 200) {
                columns.push_back(x);
            }
        }
        if (!columns.empty()) {
            const cv::Mat from = selectColumns(before.rowRange(rows), columns);
            const cv::Mat to = selectColumns(after.rowRange(rows), columns);
            shift = findShift(from, to, expectedShift, false);
            if (shift < 0) {
                shift = findShift(from, to, expectedShift, true);
            }
            if (shift < 0) {
                // Everything is still in place, and only the columns that changed have more in them.
                const cv::Mat edgesBefore = edges(before.rowRange(rows));
                cv::Mat lost;
                cv::bitwise_and(changed.rowRange(rows), edgesBefore, lost);
                const int total = cv::countNonZero(edgesBefore);
                if (total >= 100 && cv::countNonZero(lost) <= total * MaxLost / 4) {
                    shift = 0;
                }
            }
        }
    }
    if (shift == 0) {
        m_lastFilledIn = fillIn(image, after, 0, header);
        if (m_lastFilledIn > 0) {
            m_last = image;
            m_lastReduced = after;
        }
        return Unmoved;
    }
    if (shift < 0 && changedFraction < NoChange * 5) {
        return Unmoved;
    }
    if (shift < 0) {
        return NoMatch;
    }

    m_lastFilledIn = fillIn(image, after, shift, header);

    // Something is only sticky if it never moved.
    m_header = m_strips.isEmpty() ? header : std::min(m_header, header);
    m_footer = m_strips.isEmpty() ? footer : std::min(m_footer, footer);
    m_strips.append({image.copy(0, image.height() - m_footer - shift, image.width(), shift + m_footer), shift, m_footer});
    m_lastShift = shift;
    m_last = image;
    m_lastReduced = after;
    m_gaps.append(longestGaps(after));
    if (m_gaps.size() > 15) {
        m_gaps.removeFirst();
    }
    return Added;
}

// Replace rows of the stitched image that show more in this newer image of the same content.
// What looks like a footer is included, as it may just be content that hasn't loaded. If it's a
// real one, nothing uses the replaced rows: result() takes the footer from the last image.
int ScrollStitcher::fillIn(const QImage &image, const cv::Mat &after, int shift, int header)
{
    const int overlap = after.rows - header - shift;
    if (overlap <= 0) {
        return 0;
    }
    const cv::Mat older = m_lastReduced.rowRange(header + shift, header + shift + overlap);
    const cv::Mat newer = after.rowRange(header, header + overlap);
    const cv::Mat changed = difference(older, newer);
    const cv::Mat olderEdges = edges(older);
    const cv::Mat newerEdges = edges(newer);
    auto rowChanged = [&changed](int y) {
        return cv::countNonZero(changed.row(y)) > changed.cols / 50;
    };
    // Where row 0 of the last image is in the whole stitched image.
    const int top = totalHeight() - after.rows;
    constexpr int MaxGap = 8;
    cv::Mat anyChange;
    cv::absdiff(older, newer, anyChange);
    cv::threshold(anyChange, anyChange, 0, 255, cv::THRESH_BINARY);
    int filledIn = 0;
    for (int y = 0; y < overlap;) {
        if (!rowChanged(y)) {
            ++y;
            continue;
        }
        int end = y + 1;
        for (int next = end; next < overlap && next < end + MaxGap; ++next) {
            if (rowChanged(next)) {
                end = next + 1;
            }
        }
        // Only if there is clearly more to see. A highlight under the pointer just changes colors,
        // so its outline in the first row doesn't count.
        const cv::Range run(std::min(y + 1, end - 1), end);
        const int had = cv::countNonZero(olderEdges.rowRange(run));
        const int has = cv::countNonZero(newerEdges.rowRange(run));
        // A plain picture has few edges, but still more variety than the empty space it replaced.
        const cv::Range all(y, end);
        cv::Scalar mean;
        cv::Scalar olderSpread;
        cv::Scalar newerSpread;
        cv::meanStdDev(older.rowRange(all), mean, olderSpread, changed.rowRange(all));
        cv::meanStdDev(newer.rowRange(all), mean, newerSpread, changed.rowRange(all));
        const bool wasEmpty = olderSpread[0] < 3 && newerSpread[0] > olderSpread[0] + 3;
        if (wasEmpty || has > had * 1.2 + (end - y)) {
            // Include faint rows at the edges of a picture.
            while (y > 0 && cv::countNonZero(anyChange.row(y - 1)) > 0) {
                --y;
            }
            while (end < overlap && cv::countNonZero(anyChange.row(end)) > 0) {
                ++end;
            }
            for (int row = y; row < end; ++row) {
                replaceRow(top + header + shift + row, image.constScanLine(header + row));
            }
            filledIn += end - y;
        }
        y = end;
    }
    return filledIn;
}

void ScrollStitcher::replaceRow(int row, const uchar *data)
{
    if (row < m_taken) {
        return;
    }
    // The images overlap where a footer was assumed, so there can be more than one with this row.
    if (row < m_first.height()) {
        std::memcpy(m_first.scanLine(row), data, m_first.bytesPerLine());
    }
    int bottom = m_first.height();
    for (auto &strip : m_strips) {
        bottom += strip.shift;
        const int top = bottom - strip.footer - strip.shift;
        if (row >= top && row < bottom && !strip.image.isNull()) {
            std::memcpy(strip.image.scanLine(row - top), data, strip.image.bytesPerLine());
        }
    }
}

bool ScrollStitcher::looksIncomplete(const QImage &image) const
{
    if (m_gaps.isEmpty()) {
        return false; // nothing to compare with
    }
    const auto gaps = longestGaps(reduced(image));
    for (size_t i = 0; i < gaps.size(); ++i) {
        std::vector<int> usual;
        for (const auto &before : m_gaps) {
            usual.push_back(before[i]);
        }
        std::nth_element(usual.begin(), usual.begin() + usual.size() / 2, usual.end());
        const int median = usual[usual.size() / 2];
        // Columns that are mostly empty say nothing.
        if (median < image.height() / 5 && gaps[i] > median * 2 + 40) {
            return true;
        }
    }
    return false;
}

int ScrollStitcher::lastFilledIn() const
{
    return m_lastFilledIn;
}

int ScrollStitcher::lastShift() const
{
    return m_lastShift;
}

int ScrollStitcher::scrollingHeight() const
{
    return m_first.height() - m_header - m_footer;
}

QSize ScrollStitcher::size() const
{
    return {m_first.width(), totalHeight() - m_taken};
}

int ScrollStitcher::totalHeight() const
{
    int height = m_first.height();
    for (const auto &strip : m_strips) {
        height += strip.shift;
    }
    return height;
}

QImage ScrollStitcher::result() const
{
    if (m_strips.isEmpty()) {
        return m_first;
    }
    return rows(m_taken, totalHeight() - m_footer, true);
}

QImage ScrollStitcher::takeTop(int count)
{
    const int end = std::min(m_taken + count, totalHeight() - m_footer);
    const QImage top = rows(m_taken, end, false);
    if (top.isNull()) {
        return top;
    }
    m_taken = end;
    // Free what isn't needed anymore. Keep the heights, which say where the other strips are.
    int bottom = m_first.height();
    for (auto &strip : m_strips) {
        bottom += strip.shift;
        if (bottom > m_taken) {
            break;
        }
        strip.image = {};
    }
    return top;
}

// Rows of the whole stitched image, not counting the footer, which can be added at the end.
QImage ScrollStitcher::rows(int from, int to, bool withFooter) const
{
    QImage out(m_first.width(), to - from + (withFooter ? m_footer : 0), m_first.format());
    if (out.isNull()) {
        return {};
    }
    out.setDevicePixelRatio(m_first.devicePixelRatio());
    out.setColorSpace(m_first.colorSpace());

    int outRow = 0;
    int top = 0; // where the next piece starts in the whole image
    auto copyRows = [&](const QImage &image, int first, int count) {
        const auto bytes = std::min(image.bytesPerLine(), out.bytesPerLine());
        for (int row = std::max(0, from - top); row < std::min(count, to - top); ++row) {
            std::memcpy(out.scanLine(outRow++), image.constScanLine(first + row), bytes);
        }
        top += count;
    };
    copyRows(m_first, 0, m_first.height() - m_footer);
    for (const auto &strip : m_strips) {
        // A footer that turned out smaller later on means this strip starts lower.
        copyRows(strip.image, strip.footer - m_footer, strip.shift);
    }
    if (withFooter) {
        for (int row = m_last.height() - m_footer; row < m_last.height(); ++row) {
            std::memcpy(out.scanLine(outRow++), m_last.constScanLine(row), std::min(m_last.bytesPerLine(), out.bytesPerLine()));
        }
    }
    return out;
}

bool ScrollStitcher::isSame(const QImage &a, const QImage &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    const cv::Mat changed = difference(reduced(a), reduced(b));
    return double(cv::countNonZero(changed)) < double(changed.total()) * NoChange;
}
