// Keep the arithmetic in step with ../reference.mjs. The tests compare every output byte.
#include "image.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace image {

void premultiply(uint8_t *rgba, size_t pixels) noexcept {
    for (size_t i = 0; i < pixels; ++i, rgba += 4) {
        const uint32_t alpha = rgba[3];
        for (int c = 0; c < 3; ++c) rgba[c] = static_cast<uint8_t>((rgba[c] * alpha + 127) / 255);
    }
}

// Scale the axis so that a source pixel spans `to` units and a target pixel spans `from` units.
// Overlaps are then whole numbers. The weights of one target pixel add up to `from`.
void downscale(const uint8_t *source, uint32_t width, uint32_t height,
               uint8_t *target, uint32_t targetWidth, uint32_t targetHeight) {
    const size_t cells = static_cast<size_t>(targetWidth) * 4;
    std::vector<uint32_t> row(cells);
    std::vector<uint64_t> sums(cells);
    const uint64_t area = static_cast<uint64_t>(width) * height;
    uint32_t y = 0, bottom = targetHeight;
    for (uint32_t ty = 0; ty < targetHeight; ++ty) {
        std::fill(sums.begin(), sums.end(), 0);
        const uint32_t end = (ty + 1) * height;
        uint32_t from = ty * height;
        while (from < end) {
            const uint32_t to = std::min(bottom, end), weight = to - from;
            // One source row can feed two target rows. Its horizontal sums are reused.
            if (from == bottom - targetHeight) {
                const uint8_t *pixel = source + static_cast<size_t>(y) * width * 4;
                uint32_t left = 0, right = targetWidth;
                for (uint32_t tx = 0; tx < targetWidth; ++tx) {
                    const uint32_t stop = (tx + 1) * width;
                    uint32_t r = 0, g = 0, b = 0, a = 0;
                    while (left < stop) {
                        const uint32_t next = std::min(right, stop), part = next - left;
                        r += pixel[0] * part;
                        g += pixel[1] * part;
                        b += pixel[2] * part;
                        a += pixel[3] * part;
                        left = next;
                        if (next == right) { pixel += 4; right += targetWidth; }
                    }
                    uint32_t *cell = row.data() + static_cast<size_t>(tx) * 4;
                    cell[0] = r; cell[1] = g; cell[2] = b; cell[3] = a;
                }
            }
            for (size_t i = 0; i < cells; ++i) sums[i] += static_cast<uint64_t>(row[i]) * weight;
            from = to;
            if (to == bottom) { ++y; bottom += targetHeight; }
        }
        for (size_t i = 0; i < cells; ++i) *target++ = static_cast<uint8_t>((sums[i] + area / 2) / area);
    }
}

namespace {

// Record how one edge changes coverage along a single pixel row. `cells` holds differences between neighbours.
// The edge runs from `left` to `right` inside the row and covers the signed height `rise`.
void addSpan(double *cells, double left, double right, double rise, double width) {
    if (left >= width) return;
    const double span = right - left;
    if (right > width) {
        // The part beyond the right border changes no visible pixel.
        rise = rise * ((width - left) / span);
        right = width;
    }
    if (left < 0) {
        // The part beyond the left border covers whole rows from the first pixel on.
        if (right <= 0) { cells[0] += rise; return; }
        const double outside = rise * (-left / (right - left));
        cells[0] += outside;
        rise -= outside;
        left = 0;
    }
    const double first = std::floor(left);
    if (right <= first + 1) {
        const double part = rise * (first + 1 - (left + right) / 2);
        const size_t i = static_cast<size_t>(first);
        cells[i] += part;
        cells[i + 1] += rise - part;
        return;
    }
    const double slope = rise / (right - left);
    double before = 0, x = first;
    for (; x < right; ++x) {
        const double a = std::max(left, x), b = std::min(right, x + 1);
        const double part = slope * ((a - left) + (b - a) * (x + 1 - (a + b) / 2));
        cells[static_cast<size_t>(x)] += part - before;
        before = part;
    }
    cells[static_cast<size_t>(x)] += rise - before;
}

}

void coverage(const double *points, size_t count, uint8_t *mask, uint32_t width, uint32_t height) {
    // The spare cell at the end of a row takes the remainder of an edge that touches the right border.
    const size_t stride = static_cast<size_t>(width) + 1;
    std::vector<double> cells(stride * height);
    for (size_t i = 0; i < count; ++i) {
        const size_t j = i + 1 == count ? 0 : i + 1;
        double x0 = points[i * 2], y0 = points[i * 2 + 1], x1 = points[j * 2], y1 = points[j * 2 + 1], sign = 1;
        if (y0 == y1) continue;
        if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); sign = -1; }
        // Interpolate with a ratio between 0 and 1. A precomputed slope can overflow for an almost flat edge.
        const double dx = x1 - x0, dy = y1 - y0;
        const double top = std::max(y0, 0.0), stop = std::min(y1, static_cast<double>(height));
        for (double y = std::floor(top); y < stop; ++y) {
            const double a = std::max(top, y), b = std::min(stop, y + 1);
            const double xa = x0 + dx * ((a - y0) / dy), xb = x0 + dx * ((b - y0) / dy);
            addSpan(cells.data() + static_cast<size_t>(y) * stride, std::min(xa, xb), std::max(xa, xb), (b - a) * sign, width);
        }
    }
    for (uint32_t y = 0; y < height; ++y) {
        const double *cell = cells.data() + y * stride;
        double sum = 0;
        for (uint32_t x = 0; x < width; ++x) {
            sum += cell[x];
            *mask++ = static_cast<uint8_t>(std::floor(std::min(std::abs(sum), 1.0) * 255 + 0.5));
        }
    }
}

}
