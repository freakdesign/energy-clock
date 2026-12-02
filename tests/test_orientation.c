// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Jason (Freakdesign)

#include <assert.h>
#include <stdio.h>
#include "../firmware/main/orientation.h"
int main(void) {
    assert(orientation_quadrant(0,1,0)==0);
    assert(orientation_quadrant(1,0,0)==1);
    assert(orientation_quadrant(0,-1,0)==2);
    assert(orientation_quadrant(-1,0,0)==3);
    assert(orientation_quadrant(0,0,1)==-1);
    assert(orientation_quadrant(.70f,.70f,0)==-1);
    assert(orientation_quadrant(0,2,0)==-1);
    assert(orientation_quadrant(0,0,0)==-1);
    assert(orientation_quadrant(NAN,1,0)==-1);
    orientation_filter_t s={.candidate=-1};
    for(uint32_t t=0;t<1000;t+=100) assert(!orientation_update(&s,2,t));
    assert(orientation_update(&s,2,1000)); assert(s.rotation==2);
    assert(!orientation_update(&s,-1,1100)); assert(s.rotation==2);
    for(uint32_t t=1200;t<2000;t+=100) assert(!orientation_update(&s,(t/100)%2,t));
    assert(s.rotation==2);
    assert(!orientation_update(&s,1,2100));
    assert(!orientation_update(&s,1,4000)); /* missing samples cannot satisfy dwell */
    assert(s.rotation==2);
    for(uint32_t t=4100;t<5000;t+=100) assert(!orientation_update(&s,1,t));
    assert(orientation_update(&s,1,5000));
    s=(orientation_filter_t){.candidate=-1};
    for(uint32_t delta=0;delta<1000;delta+=100) assert(!orientation_update(&s,3,UINT32_MAX-500+delta));
    assert(orientation_update(&s,3,UINT32_MAX-500+1000));
    puts("Orientation: axes, flat/diagonal/motion rejection, dwell, dropout and timer wrap passed");
}
