#include "links.hh"

// A dynamic program, a multi-object bundle or an older emitter may call
// any operation. Keep this fallback in a separate archive member so an
// image with its own table does not inherit any of these relocations.
namespace js {
extern "C" Operation const scheme_js_ops_v1[operationCount]{
#define OP(name) &scheme_js_op_##name,
#include "ops.def"
#undef OP
};
}
