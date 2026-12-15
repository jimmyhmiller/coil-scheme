#include "scheme.hh"

// A Scheme image supplies its own host installer when the linker has
// proved a narrower dependency set. The normal realm is the default.
extern "C" void (*const scheme_js_start_v1[])();

static int launch(int argc,char **argv,void *image) {
    if(auto install=scheme_js_start_v1[0]) install();
    return sc::scheme_start(argc,argv,image);
}

extern "C" int (*const scheme_js_launch_v1)(int,char **,void *)=launch;
