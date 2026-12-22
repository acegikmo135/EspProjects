#include "../common/strip.h"
#include <cstdio>
static char ch(const uint8_t* c){ if(!c[0]&&!c[1]&&!c[2]) return '.'; if(c[0]>200&&c[1]<60&&c[2]<60) return 'R'; if(c[0]>200&&c[1]>60&&c[1]<150&&!c[2]) return 'O'; if(c[0]>140&&c[1]>200) return 'Y'; if(c[1]>150&&c[0]<60&&c[2]<60) return 'G'; if(c[1]>0&&c[0]<60&&c[2]<60) return 'g'; if(c[2]>150&&c[0]>100) return 'M'; if(c[2]>150&&c[1]>150) return 'C'; if(c[2]>150) return 'B'; return '?'; }
static void show(const char* n, sl::Ctx x, sl::Side h, sl::Side r){ uint8_t a[4][3], b[4][3]; sl::side(x,h,a); sl::side(x,r,b); char f[9]; f[8]=0;
 for(int p=0;p<4;p++){ f[sl::phys(0,p,false)]=ch(a[p]); f[sl::phys(1,p,false)]=ch(b[p]); } printf("%-34s [%s]\n",n,f);}
int main(){ sl::Ctx x{1000,true,false,false,false,false,true,5.0f}; sl::Side h{true,true,true,true,0,-50}, r{false,true,true,true,0,-50};
 show("idle (heartbeat)",x,h,r); x.now=1100; show("idle heartbeat flash",x,h,r); x.now=1000;
 h.z=2.0; show("hub side z=2 (not present)",x,h,r);
 x.present=true; h.z=3.0; r.z=6.0; show("present, hub 3.0 rx 6.0",x,h,r);
 h.z=5.5; r.z=2.6; show("present, hub 5.5 rx 2.6",x,h,r);
 h.z=9; r.z=9; show("full bars",x,h,r);
 x.present=false; r.nodeOk=false; x.now=300; show("RX offline (magenta blink)",x,h,r); r.nodeOk=true;
 h.linkOk=false; x.now=600; show("hub hears no TX",x,h,r); h.linkOk=true;
 x.calib=true; x.now=130; show("calibrating",x,h,r); x.calib=false;
 x.baseValid=false; x.now=600; show("no baseline",x,h,r); x.baseValid=true;
 x.presMode=false; h.rssi=-48; r.rssi=-79; show("RSSI hub -48 rx -79",x,h,r); h.rssi=-62; r.rssi=-90; x.now=600; show("RSSI hub -62 rx -90",x,h,r);
 return 0;}
