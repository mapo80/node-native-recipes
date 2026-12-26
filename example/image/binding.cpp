// Node-API 8 boundary. Check every argument here, then call the core with plain pointers and sizes.
// There is no global state. The main thread and any number of workers can load the same file.
#include <node_api.h>
#include <cmath>
#include <new>
#include "core/image.h"

namespace {

napi_value typeError(napi_env env, const char *message) { napi_throw_type_error(env, nullptr, message); return nullptr; }
napi_value rangeError(napi_env env, const char *message) { napi_throw_range_error(env, nullptr, message); return nullptr; }

// Report a failed Node-API call unless it already left a JavaScript exception.
napi_value failed(napi_env env) {
    bool pending = false;
    napi_is_exception_pending(env, &pending);
    if (!pending) napi_throw_error(env, nullptr, "Node-API call failed");
    return nullptr;
}

template <size_t N>
bool arguments(napi_env env, napi_callback_info info, napi_value (&values)[N]) {
    size_t count = N;
    return napi_get_cb_info(env, info, &count, values, nullptr, nullptr) == napi_ok && count >= N;
}

// The pointer already includes the byte offset of the view. It is valid during this call only.
template <typename T>
bool view(napi_env env, napi_value value, napi_typedarray_type expected, T *&data, size_t &length) {
    bool typed = false;
    napi_typedarray_type type;
    void *start = nullptr;
    if (napi_is_typedarray(env, value, &typed) != napi_ok || !typed ||
        napi_get_typedarray_info(env, value, &type, &length, &start, nullptr, nullptr) != napi_ok || type != expected) return false;
    data = static_cast<T *>(start);
    return true;
}

// napi_get_value_uint32 silently wraps and truncates. Read a double to reject 1.5, -1, NaN and 2 ** 32.
bool side(napi_env env, napi_value value, uint32_t &result) {
    double number = 0;
    if (napi_get_value_double(env, value, &number) != napi_ok) return false;
    if (!(number >= 1 && number <= image::maxSide) || number != std::floor(number)) return false;
    result = static_cast<uint32_t>(number);
    return true;
}

bool fits(uint32_t width, uint32_t height) { return static_cast<uint64_t>(width) * height <= image::maxPixels; }

// JavaScript owns the result from the start. The core writes straight into it.
bool createBytes(napi_env env, size_t length, napi_value &result, uint8_t *&data) {
    napi_value buffer;
    void *start = nullptr;
    if (napi_create_arraybuffer(env, length, &start, &buffer) != napi_ok ||
        napi_create_typedarray(env, napi_uint8_array, length, buffer, 0, &result) != napi_ok) return false;
    data = static_cast<uint8_t *>(start);
    return true;
}

napi_value premultiply(napi_env env, napi_callback_info info) {
    napi_value args[1];
    uint8_t *pixels = nullptr;
    size_t length = 0;
    if (!arguments(env, info, args) || !view(env, args[0], napi_uint8_array, pixels, length)) return typeError(env, "Expected a Uint8Array");
    if (length % 4 != 0) return rangeError(env, "Expected four bytes per pixel");
    image::premultiply(pixels, length / 4);
    return args[0];
}

napi_value downscale(napi_env env, napi_callback_info info) {
    napi_value args[5], result;
    uint8_t *source = nullptr, *target = nullptr;
    size_t length = 0;
    uint32_t width, height, targetWidth, targetHeight;
    if (!arguments(env, info, args) || !view(env, args[0], napi_uint8_array, source, length)) return typeError(env, "Expected a Uint8Array and four sizes");
    if (!side(env, args[1], width) || !side(env, args[2], height) || !side(env, args[3], targetWidth) || !side(env, args[4], targetHeight) ||
        !fits(width, height)) return rangeError(env, "Invalid image size");
    if (length != static_cast<size_t>(width) * height * 4) return rangeError(env, "Pixel data does not match the size");
    if (targetWidth > width || targetHeight > height) return rangeError(env, "The target must not be larger than the source");
    if (!createBytes(env, static_cast<size_t>(targetWidth) * targetHeight * 4, result, target)) return failed(env);
    try {
        image::downscale(source, width, height, target, targetWidth, targetHeight);
    } catch (const std::bad_alloc &) {
        napi_throw_error(env, nullptr, "Out of memory");
        return nullptr;
    }
    return result;
}

napi_value coverage(napi_env env, napi_callback_info info) {
    napi_value args[3], result;
    double *points = nullptr;
    uint8_t *mask = nullptr;
    size_t length = 0;
    uint32_t width, height;
    if (!arguments(env, info, args) || !view(env, args[0], napi_float64_array, points, length)) return typeError(env, "Expected a Float64Array and two sizes");
    if (!side(env, args[1], width) || !side(env, args[2], height) || !fits(width, height)) return rangeError(env, "Invalid mask size");
    if (length % 2 != 0 || length / 2 > image::maxPoints) return rangeError(env, "Invalid number of coordinates");
    for (size_t i = 0; i < length; ++i) {
        // Written this way, the comparison also rejects NaN.
        if (!(std::abs(points[i]) <= image::maxCoordinate)) return rangeError(env, "Invalid coordinate");
    }
    if (!createBytes(env, static_cast<size_t>(width) * height, result, mask)) return failed(env);
    try {
        image::coverage(points, length / 2, mask, width, height);
    } catch (const std::bad_alloc &) {
        napi_throw_error(env, nullptr, "Out of memory");
        return nullptr;
    }
    return result;
}

}

NAPI_MODULE_INIT() {
    const napi_property_descriptor methods[] = {
        { "premultiply", nullptr, premultiply, nullptr, nullptr, nullptr, napi_enumerable, nullptr },
        { "downscale", nullptr, downscale, nullptr, nullptr, nullptr, napi_enumerable, nullptr },
        { "coverage", nullptr, coverage, nullptr, nullptr, nullptr, napi_enumerable, nullptr },
    };
    if (napi_define_properties(env, exports, sizeof methods / sizeof *methods, methods) != napi_ok) return failed(env);
    return exports;
}
