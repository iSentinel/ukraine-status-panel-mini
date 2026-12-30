#include "SunTimes.h"
#include <cstdio>
int main(){
  int y,m,d,off;
  float lat,lon;
  while(std::scanf("%f%f%d%d%d%d",&lat,&lon,&y,&m,&d,&off)==6){
    SunTimes s=sunTimes(lat,lon,y,m,d,off);
    std::printf("%d %d %d\n",s.kind,s.rise,s.set);
  }
}
