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
// Both contain only rows and columns that scroll.
int findShift(const cv::Mat &before, const cv::Mat &after, int expectedShift)
{
    const int height = before.rows;
    // Without some overlap there is nothing to compare.
    const int maxShift = height - std::max(8, height / 10);
    if (maxShift < 1) {
        return -1;
    }
    const cv::Mat edgesBefore = edges(before);
    const cv::Mat edgesAfter = edges(after);
    const double allEdges = (cv::countNonZero(edgesBefore) + cv::countNonZero(edgesAfter)) / 2.0;
    if (allEdges < 20) {
        return -1; // blank
    }

    // Only pixels at edges are compared: flat areas match nearly everywhere, and a row that lights
    // up under the pointer is a flat change. The prior keeps a small overlap with little in it
    // from winning by chance.
    const double prior = allEdges * 0.03;
    std::vector<double> scores(maxShift + 1);
    std::vector<double> mismatches(maxShift + 1);
    cv::Mat diff;
    cv::Mat either;
    for (int shift = 0; shift <= maxShift; ++shift) {
        const int overlap = height - shift;
        const int step = std::max(1, overlap / 400);
        cv::absdiff(sampleRows(before, shift, overlap, step), sampleRows(after, 0, overlap, step), diff);
        cv::threshold(diff, diff, Tolerance, 255, cv::THRESH_BINARY);
        cv::bitwise_or(sampleRows(edgesBefore, shift, overlap, step), sampleRows(edgesAfter, 0, overlap, step), either);
        const double total = double(cv::countNonZero(either)) * step;
        cv::bitwise_and(diff, either, diff);
        const double wrong = double(cv::countNonZero(diff)) * step;
        scores[shift] = (wrong + prior) / (total + prior);
        mismatches[shift] = wrong / std::max(total, 1.0);
    }

    const int best = std::min_element(scores.cbegin(), scores.cend()) - scores.cbegin();
    if (scores[best] > MaxMismatch) {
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
    const cv::Mat after = reduced(image);
    if (m_first.isNull()) {
        m_first = m_last = image;
        m_lastReduced = after;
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
            shift = findShift(selectColumns(before.rowRange(rows), columns), selectColumns(after.rowRange(rows), columns), expectedShift);
        }
    }
    if (shift == 0 || (shift < 0 && changedFraction < NoChange * 5)) {
        return Unmoved;
    }
    if (shift < 0) {
        return NoMatch;
    }

    // Something is only sticky if it never moved.
    m_header = m_strips.isEmpty() ? header : std::min(m_header, header);
    m_footer = m_strips.isEmpty() ? footer : std::min(m_footer, footer);
    m_strips.append({image.copy(0, image.height() - m_footer - shift, image.width(), shift + m_footer), shift, m_footer});
    m_lastShift = shift;
    m_last = image;
    m_lastReduced = after;
    return Added;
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
