#pragma once
#include <string.h>
namespace uspmini {
constexpr unsigned kOperatorIdMax=40,kGroupIdMax=12;
inline bool safeId(const char* id,bool group) {
  if(!id||!*id||strlen(id)>(group?kGroupIdMax:kOperatorIdMax))return false;
  unsigned dots=0;
  for(const char* p=id;*p;++p) {
    if(*p>='0'&&*p<='9')continue;
    if(group) {
      if(*p!='.'||p==id||!p[1]||++dots>1)return false;
    } else if(!(*p>='a'&&*p<='z')&&*p!='-')return false;
  }
  return group?dots==1:id[0]!='-'&&id[strlen(id)-1]!='-';
}
}
