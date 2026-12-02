// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Jason (Freakdesign)

#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* Raw sensor quadrant, counterclockwise from +Y. -1 means ambiguous/moving/flat. */
static inline int orientation_quadrant(float x, float y, float z) {
    float norm=x*x+y*y+z*z, ax=fabsf(x), ay=fabsf(y);
    if(!isfinite(norm)||norm<0.75f*0.75f||norm>1.25f*1.25f) return -1;
    if(fmaxf(ax,ay)<0.65f||fabsf(z)>0.70f||fabsf(ax-ay)<0.25f) return -1;
    if(ay>ax) return y>0?0:2;
    return x>0?1:3;
}
typedef struct { int rotation, candidate; uint32_t since, last_sample; bool sampling; } orientation_filter_t;
static inline bool orientation_update(orientation_filter_t *s, int candidate, uint32_t now) {
    if(candidate<0||candidate>3) {s->candidate=-1;s->sampling=false;return false;}
    if(!s->sampling||candidate!=s->candidate||(uint32_t)(now-s->last_sample)>250) {
        s->candidate=candidate;s->since=now;s->sampling=true;
    }
    s->last_sample=now;
    if(candidate!=s->rotation&&(uint32_t)(now-s->since)>=1000) {
        s->rotation=candidate;return true;
    }
    return false;
}
