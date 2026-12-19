#pragma once
#include <math.h>
/* Scale changes raster resolution only. Do not multiply by the OS DPI as
   well: the physical client/viewport ratio already includes virtualization. */
static float target_density(unsigned choice, unsigned renderer, float unit,
                            float w,float h,unsigned cw,unsigned ch)
{
    if (renderer == 1) return 2.0f;
    if (!choice) return unit >= 1.25f ? 2.0f : 1.0f;
    if (choice == 2 && w>0 && h>0 && cw && ch) {
        float rx=cw/w, ry=ch/h;
        if (rx>=0.75f && rx<=3.0f && fabsf(rx-ry)<0.01f*ry)
            unit *= ry;
    }
    /* Keep within the DIB and avoid textures taller than 1024. */
    return fmaxf(0.75f,fminf(1024.0f/520.0f,unit));
}
