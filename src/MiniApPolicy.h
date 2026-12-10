#pragma once
#include <stddef.h>
namespace uspmini {
// WPA2 passphrase length in bytes. Empty explicitly requests open AP.
inline bool validApPassword(const char* value,size_t length){
  if(!value || (length && (length<8 || length>63)))return false;
  for(size_t i=0;i<length;++i)if(value[i]=='\0')return false;
  return true;
}
}
