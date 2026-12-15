#include "scheme.hh"

// The compiler can select a narrower launch ABI. Older images and
// open realms obtain the default launcher from another archive member.
extern "C" int (*const scheme_js_launch_v1)(int,char **,void *);

int main(int argc,char **argv) {
    return scheme_js_launch_v1(argc,argv,sc::scheme_image);
}
