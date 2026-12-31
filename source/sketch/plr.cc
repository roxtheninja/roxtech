/* plr: one sound of Plaits (Emilie Gillet, MIT), offline. A line of arguments an event on stdin:
 *   engine secs note0 note1 harm0 harm1 timb0 timb1 morph0 morph1 trig_every decay colour   -> float32 stereo (out, aux) 48 kHz on stdout */
#include <cstdio>
#include <cmath>
#include <cstring>
#include "plaits/dsp/voice.h"
static char ram[65536]; static plaits::Voice v;
int main() {
  double a[13];
  while (scanf("%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf", a,a+1,a+2,a+3,a+4,a+5,a+6,a+7,a+8,a+9,a+10,a+11,a+12) == 13) {
    memset(ram,0,sizeof ram); stmlib::BufferAllocator al(ram,sizeof ram); v.Init(&al);
    const int B=12, n=(int)(a[1]*48000/B); double next=0;
    for (int i=0;i<n+40;i++) {
      const double t=i<40?0:(double)(i-40)/n, s=i<40?-1:(double)(i-40)*B/48000;
      plaits::Patch p; memset(&p,0,sizeof p); plaits::Modulations m; memset(&m,0,sizeof m);
      p.engine=(int)a[0]; p.note=a[2]+(a[3]-a[2])*t; p.harmonics=a[4]+(a[5]-a[4])*t; p.timbre=a[6]+(a[7]-a[6])*t; p.morph=a[8]+(a[9]-a[8])*t;
      p.decay=a[11]; p.lpg_colour=a[12];
      m.trigger_patched = a[10]!=0; m.trigger=0;
      if (a[10]!=0 && s>=next) { m.trigger=1; next = a[10]<0 ? 1e9 : next+a[10]; }
      plaits::Voice::Frame f[B]; v.Render(p,m,f,B);
      if (i>=40) for (int k=0;k<B;k++) { float o[2]={f[k].out/32768.f,f[k].aux/32768.f}; fwrite(o,4,2,stdout); }
    }
  }
}
