#include "cava/cavacore.h"

#include <fftw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <numbers>
#include <vector>

namespace {

constexpr int k_size = 4096;

// FFTW's planner is not thread safe
std::mutex s_planner;

} // namespace

struct cava_plan {
    int bars;
    unsigned int rate;
    bool autosens;
    double noiseReduction;
    double gain = 1.0;
    bool ramping = true;
    std::vector<double> history;
    std::vector<double> window;
    std::vector<int> low;
    std::vector<int> high;
    std::vector<double> weight;
    std::vector<double> previous;
    std::vector<double> peak;
    std::vector<double> fall;
    std::vector<double> memory;
    double* in = nullptr;
    fftw_complex* out = nullptr;
    fftw_plan fft = nullptr;
    std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
};

cava_plan* cava_init(
    int bars, unsigned int rate, int, int autosens, double noise_reduction, int low_cut_off, int high_cut_off) {
    auto* p = new cava_plan;
    const auto n = static_cast<size_t>(bars);
    p->bars = bars;
    p->rate = rate;
    p->autosens = autosens != 0;
    p->noiseReduction = noise_reduction;
    p->history.assign(k_size, 0.0);
    p->window.resize(k_size);
    for (int i = 0; i < k_size; ++i)
        p->window[static_cast<size_t>(i)] = 0.5 * (1 - std::cos(2 * std::numbers::pi * i / (k_size - 1)));
    p->low.resize(n);
    p->high.resize(n);
    p->weight.resize(n);
    p->previous.assign(n, 0.0);
    p->peak.assign(n, 0.0);
    p->fall.assign(n, 0.0);
    p->memory.assign(n, 0.0);

    const double span = static_cast<double>(high_cut_off) / low_cut_off;
    int next = 1;
    for (size_t i = 0; i < n; ++i) {
        const double from = low_cut_off * std::pow(span, static_cast<double>(i) / bars);
        const double to = low_cut_off * std::pow(span, static_cast<double>(i + 1) / bars);
        const int a = std::max(next, static_cast<int>(from * k_size / rate));
        const int b = std::max(a + 1, static_cast<int>(to * k_size / rate));
        p->low[i] = std::min(a, k_size / 2 - 1);
        p->high[i] = std::min(b, k_size / 2);
        next = p->high[i];
        // Music has less energy higher up. Lift it so the bars look even
        p->weight[i] = std::pow(from, 0.85) / (p->high[i] - p->low[i]);
    }

    const std::scoped_lock lock(s_planner);
    p->in = fftw_alloc_real(k_size);
    p->out = fftw_alloc_complex(k_size / 2 + 1);
    p->fft = fftw_plan_dft_r2c_1d(k_size, p->in, p->out, FFTW_ESTIMATE);
    return p;
}

void cava_execute(double* in, int samples, double* out, cava_plan* p) {
    const auto now = std::chrono::steady_clock::now();
    const double fps = 1.0 / std::clamp(std::chrono::duration<double>(now - p->last).count(), 1.0 / 240, 1.0 / 10);
    p->last = now;

    samples = std::clamp(samples, 0, k_size);
    std::rotate(p->history.begin(), p->history.begin() + samples, p->history.end());
    std::copy_n(in, samples, p->history.end() - samples);
    const bool silent = std::ranges::all_of(p->history, [](double v) {
        return std::abs(v) < 1e-5;
    });
    for (size_t i = 0; i < k_size; ++i)
        p->in[i] = p->history[i] * p->window[i];
    fftw_execute(p->fft);

    const double gravity = std::pow(60.0 / fps, 2.5) * 1.54 / std::max(p->noiseReduction, 0.1);
    const double integral = std::pow(p->noiseReduction * 0.9, 60.0 / fps);
    bool overshoot = false;
    for (size_t i = 0; i < static_cast<size_t>(p->bars); ++i) {
        double sum = 0;
        for (int bin = p->low[i]; bin < p->high[i]; ++bin)
            sum += std::hypot(p->out[bin][0], p->out[bin][1]);
        double value = sum * p->weight[i] / k_size * p->gain;

        if (value < p->previous[i]) {
            value = std::max(0.0, p->peak[i] * (1.0 - p->fall[i] * p->fall[i] * gravity));
            p->fall[i] += 0.028;
        } else {
            p->peak[i] = value;
            p->fall[i] = 0;
        }
        p->previous[i] = value;

        value = p->memory[i] * integral + value * (1 - integral);
        p->memory[i] = value;
        if (value > 1.0) {
            overshoot = true;
            value = 1.0;
        }
        out[i] = value;
    }

    if (p->autosens) {
        if (overshoot) {
            p->gain *= 1 - 0.02 * 60 / fps;
            p->ramping = false;
        } else if (!silent) {
            p->gain *= 1 + (p->ramping ? 0.1 : 0.001) * 60 / fps;
        }
        p->gain = std::clamp(p->gain, 1e-4, 1e4);
    }
}

void cava_destroy(cava_plan* p) {
    {
        const std::scoped_lock lock(s_planner);
        fftw_destroy_plan(p->fft);
        fftw_free(p->in);
        fftw_free(p->out);
    }
    delete p;
}
