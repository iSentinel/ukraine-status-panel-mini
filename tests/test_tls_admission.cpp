#include "MiniTlsAdmission.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace uspmini;
int main(){
  TlsAdmission a;
  static_assert(sizeof(a)<=32,"power receipt RAM budget");
  assert(a.stage==TlsAdmissionStage::None);
  a.before(31000,20000,29012,6400);
  assert(a.stage==TlsAdmissionStage::PreTrust && a.preFree==31000);
  a.after(26000,12000,26964,4);
  assert(a.stage==TlsAdmissionStage::PostTrust && a.roots==4);
  assert(a.postFree<a.postNeed && a.postBlock>a.blockNeed);
  a.admit();
  assert(!strcmp(admissionName(a.stage),"admitted"));
  a=TlsAdmission{};
  assert(!a.preFree && !a.roots && !a.postNeed);
  a.before(31000,20000,29012,6400);
  a.after(31000,20000,26964,0);
  assert(!strcmp(admissionName(a.stage),"trust-empty"));
  a=TlsAdmission{};
  a.before(180000,100000,60000,17000);
  assert(a.preFree==180000 && a.preBlock==100000);
  std::puts("PASS: power TLS admission receipt, full-width and reset");
}
