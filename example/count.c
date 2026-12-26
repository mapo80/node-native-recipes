// One stateless Node-API extension. The host owns the input buffer. No V8 or C++ ABI is exposed.
#include <node_api.h>
#include <stdint.h>
static napi_value count(napi_env env, napi_callback_info info) {
    napi_value value, result;
    size_t argc = 1, length = 0;
    napi_typedarray_type type;
    void *data;
    if (napi_get_cb_info(env, info, &argc, &value, NULL, NULL) != napi_ok || argc != 1 ||
        napi_get_typedarray_info(env, value, &type, &length, &data, NULL, NULL) != napi_ok || type != napi_uint16_array) {
        napi_throw_type_error(env, NULL, "Expected a Uint16Array");
        return NULL;
    }
    const uint16_t *times = data;
    size_t slow = 0;
    for (size_t i = 0; i < length; ++i) if (times[i] > 20) ++slow;
    if (napi_create_double(env, (double)slow, &result) != napi_ok) return NULL;
    return result;
}
static napi_value init(napi_env env, napi_value exports) {
    napi_value callback;
    if (napi_create_function(env, "count", NAPI_AUTO_LENGTH, count, NULL, &callback) != napi_ok ||
        napi_set_named_property(env, exports, "count", callback) != napi_ok) return NULL;
    return exports;
}
NAPI_MODULE(counter, init)
