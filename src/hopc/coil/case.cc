#include "string-ops.hh"
#include <unicode/locid.h>
#include <unicode/unistr.h>

namespace js {
namespace {
template<bool upper,bool localized,bool probe>
V mapCase(VM &vm,V str) {
    auto s=text(str);
    bool changed=false;
    for(auto c:s) {
        if(localized||c>=128) {
            if(probe) return retryCall;
            // Contextual mappings such as final sigma require the full
            // input, including surrounding case-ignorable characters.
            const auto &locale=localized?icu::Locale::getDefault():icu::Locale::getRoot();
            std::u16string input(s.begin(),s.end());
            icu::UnicodeString value(input.data(),int32_t(input.size()));
            if(upper) value.toUpper(locale);
            else value.toLower(locale);
            if(value.isBogus()) throw std::bad_alloc();
            return vm.string(String(value.getBuffer(),value.getBuffer()+value.length()));
        }
        if(upper?(c>='a'&&c<='z'):(c>='A'&&c<='Z')) changed=true;
    }
    if(!changed) return str;
    V out;
    if constexpr(probe) {
        // A leaf probe has no published stack frontier. Reserving even
        // one root here would overwrite a caller's live Scheme slots.
        if(!roomForString(vm,s.size())) return retryCall;
        out=vm.ctx->newString(s.size());
    } else {
        Roots r(vm.ctx);
        V &src=r.keep(str);
        out=vm.ctx->newString(s.size());
        s=text(src);
    }
    auto dst=reinterpret_cast<char32_t *>(data(out));
    for(auto c:s) {
        if(upper) *dst++=c>='a'&&c<='z'?c-32:c;
        else *dst++=c>='A'&&c<='Z'?c+32:c;
    }
    return out;
}
template<bool upper,bool localized=false>
V changeCase(VM &vm,V &self,Slots,bool) {
    return mapCase<upper,localized,false>(vm,receiverString(vm,self));
}
template<bool upper>
V tryChangeCase(VM &vm,V str,V,V) {
    return isStr(str)?mapCase<upper,false,true>(vm,str):retryCall;
}
}

JS_NATIVE(StringPrototype,toLocaleLowerCase,changeCase<false,true>);
JS_NATIVE(StringPrototype,toLocaleUpperCase,changeCase<true,true>);
JS_NATIVE(StringPrototype,toLowerCase,changeCase<false>,0,tryChangeCase<false>);
JS_NATIVE(StringPrototype,toUpperCase,changeCase<true>,0,tryChangeCase<true>);
}
