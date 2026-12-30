#pragma once
#include <string.h>
#include "MiniFlashText.h"   // USP_TEXT_IS
namespace uspmini {
constexpr unsigned kOperatorIdMax=40,kGroupIdMax=12;
/**
 * True when `id` may safely go into an address: an operator ("dtek-kem"), or
 * with `group` one number or two ("1", "1.1"). Which of them an operator
 * really has: validPowerChoice().
 */
inline bool safeId(const char* id,bool group) {
  if(!id||!*id||strlen(id)>(group?kGroupIdMax:kOperatorIdMax))return false;
  unsigned dots=0;
  for(const char* p=id;*p;++p) {
    if(*p>='0'&&*p<='9')continue;
    if(group) {
      if(*p!='.'||p==id||!p[1]||++dots>1)return false;
    } else if(!(*p>='a'&&*p<='z')&&*p!='-')return false;
  }
  return group||(id[0]!='-'&&id[strlen(id)-1]!='-');
}
/**
 * True when the operator can have this group. Chernivtsi has the groups "1"
 * to "12", every other operator names a group with two numbers ("1.1").
 * The settings page has the same rule (powerLocation() in webui.html).
 */
inline bool validPowerChoice(const char* op,const char* group) {
  if(!safeId(op,false)||!safeId(group,true))return false;
  if(!USP_TEXT_IS(op,"chernivtsioblenergo"))return strchr(group,'.')!=nullptr;
  if(group[0]<'1'||group[0]>'9')return false;
  return !group[1]||(group[0]=='1'&&group[1]<='2'&&group[1]>='0'&&!group[2]);
}
}
