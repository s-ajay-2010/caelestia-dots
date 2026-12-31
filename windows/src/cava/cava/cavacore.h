// The three cavacore calls the shell uses, for MSYS2, whose cava package has no
// library. Same signature and feel (log-spaced bars, gravity fall-off, automatic
// gain), implemented on FFTW.
#pragma once

struct cava_plan;

cava_plan* cava_init(int bars, unsigned int rate, int channels, int autosens, double noise_reduction,
    int low_cut_off, int high_cut_off);
void cava_execute(double* in, int samples, double* out, cava_plan* plan);
void cava_destroy(cava_plan* plan);
