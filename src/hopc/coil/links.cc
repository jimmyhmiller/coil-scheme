#include "links.hh"

// Legacy Scheme emitters provide no import table or source translator.
namespace js {
extern "C" const Links scheme_js_links_v8{
    nullptr, nullptr, &scheme_js_patterns, scheme_js_dates, scheme_js_resources, scheme_js_shadow,
    &scheme_js_binary, scheme_js_collections, scheme_js_json, scheme_js_clone, scheme_js_url, &scheme_js_modules,
    &scheme_js_process, scheme_js_commonjs, scheme_js_clock, &scheme_js_console, scheme_js_bigints,
    scheme_js_dynamic, scheme_js_generators, &scheme_js_jobs,
};
extern "C" const NativeMethod *const scheme_js_methods_v8[]{
#define METHOD(group,name) &scheme_js_##group##_##name,
#define STATIC_METHOD METHOD
#include "native.methods"
#undef STATIC_METHOD
#undef METHOD
    nullptr
};
}
