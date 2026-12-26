// Pixel operations on caller-owned memory. No Node.js, platform or UI types belong in this folder.
// The caller validates every argument. A function never keeps a pointer after it returns.
#pragma once
#include <cstddef>
#include <cstdint>

namespace image {

constexpr uint32_t maxSide = 16384;
constexpr uint32_t maxPixels = 1u << 24;
constexpr uint32_t maxPoints = 1u << 20;
constexpr double maxCoordinate = 1 << 20;

// Multiply red, green and blue by alpha in place, rounded to the nearest integer.
void premultiply(uint8_t *rgba, size_t pixels) noexcept;

// Average each target pixel over its exact source area. Requires targetWidth <= width and targetHeight <= height.
// Expects premultiplied input. The two buffers must not overlap. May throw std::bad_alloc.
void downscale(const uint8_t *source, uint32_t width, uint32_t height,
               uint8_t *target, uint32_t targetWidth, uint32_t targetHeight);

// Write one coverage byte per pixel for a closed polygon given as x, y pairs. May throw std::bad_alloc.
void coverage(const double *points, size_t count, uint8_t *mask, uint32_t width, uint32_t height);

}
