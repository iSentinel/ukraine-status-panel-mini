#pragma once
#include <stddef.h>
#include <string.h>
#include <pgmspace.h>
#define MINI_LABEL_LITERAL(s) PSTR(s)
namespace uspmini {
// Copy one selected label only, never read flash through a RAM-only API.
template<size_t N>
bool copyFlashLabel(char (&out)[N],const char* text){
    if(!text){out[0]=0;return false;}
    const size_t n=strlen_P(text);
    if(n>=N){out[0]=0;return false;}
    memcpy_P(out,text,n+1);
    return true;
}
}
