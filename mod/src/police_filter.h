#pragma once
#include <stdint.h>
#include <stddef.h>

/* In-place 2x2 box filter. Average coverage, not the RGB of transparent
   neighbours. Input/output are straight-alpha RGBA as in the HUD bridge. */
static void police_reduce(uint8_t *rgba, int w, int h)
{
    for (int y=0; y<h/2; ++y)
        for (int x=0; x<w/2; ++x) {
            const uint8_t *a = rgba + ((size_t)y*2*w + 2*x)*4;
            const uint8_t *b = a + w*4;
            unsigned sum = a[3]+a[7]+b[3]+b[7];
            uint8_t *out = rgba + ((size_t)y*(w/2)+x)*4;
            for (unsigned k=0;k<3;k++) {
                unsigned v = a[k]*a[3]+a[k+4]*a[7]+b[k]*b[3]+b[k+4]*b[7];
                out[k] = sum ? (uint8_t)((v+sum/2)/sum) : 0;
            }
            out[3] = (uint8_t)((sum+2)/4);
        }
}
