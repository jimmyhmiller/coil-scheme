// Kept in a separate archive member so legacy HopC and open embedders
// select the general host without a weak symbol or runtime mode test.
extern "C" void scheme_js_install_vm();
extern "C" void (*const scheme_js_start_v1[])()={scheme_js_install_vm};
