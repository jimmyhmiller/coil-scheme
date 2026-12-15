#include "string-ops.hh"
#include <CoreFoundation/CoreFoundation.h>

namespace js {
namespace {
// JavaScript strings store UTF-16 code units, including unpaired
// surrogates. Keep them intact across the platform Unicode operations.
struct UnicodeString {
    CFMutableStringRef value;
    explicit UnicodeString(Text input) {
        std::vector<UniChar> units(input.begin(),input.end());
        value=CFStringCreateMutable(nullptr,0);
        if(!value) throw std::bad_alloc();
        if(!units.empty()) CFStringAppendCharacters(value,units.data(),units.size());
    }
    UnicodeString(const UnicodeString &)=delete;
    UnicodeString &operator=(const UnicodeString &)=delete;
    ~UnicodeString() { CFRelease(value); }
    V result(VM &vm) const {
        CFIndex n=CFStringGetLength(value);
        std::vector<UniChar> units(n);
        if(n) CFStringGetCharacters(value,CFRangeMake(0,n),units.data());
        return vm.string(String(units.begin(),units.end()));
    }
};
V normalize(VM &vm,V &self,Slots args,bool) {
    Roots r(vm.ctx);
    V &s=r.keep(receiverString(vm,self));
    Text form=at(args)==undef?Text(U"NFC"):text(vm.stringOf(args[0]));
    CFStringNormalizationForm kind;
    if(form==U"NFC") kind=kCFStringNormalizationFormC;
    else if(form==U"NFD") kind=kCFStringNormalizationFormD;
    else if(form==U"NFKC") kind=kCFStringNormalizationFormKC;
    else if(form==U"NFKD") kind=kCFStringNormalizationFormKD;
    else throw GuestError(ErrorKind::Range,"invalid normalization form");
    Text input=text(s);
    if(std::all_of(input.begin(),input.end(),[](char32_t c){return c<128;})) return s;
    UnicodeString value(input);
    CFStringNormalize(value.value,kind);
    return value.result(vm);
}
// The ECMA-262 locale methods use the system locale, as for Date.
V localeCompare(VM &vm,V &self,Slots args,bool) {
    UnicodeString left(text(receiverString(vm,self)));
    UnicodeString right(text(vm.stringOf(at(args))));
    auto locale=CFLocaleCopyCurrent();
    auto result=CFStringCompareWithOptionsAndLocale(left.value,right.value,
        CFRangeMake(0,CFStringGetLength(left.value)),kCFCompareNonliteral,locale);
    CFRelease(locale);
    return fix(result);
}
}

JS_NATIVE(StringPrototype,normalize,normalize);
JS_NATIVE(StringPrototype,localeCompare,localeCompare,1);
}
