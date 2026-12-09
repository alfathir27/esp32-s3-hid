// test_jitter.cpp — exercise jitter::Generator on the host so the movement
// logic is proven before it ever touches firmware. Prints the stats that
// matter for looking human: interval spread and magnitude distribution.
//
// build:  g++ -O2 -std=c++17 test_jitter.cpp -o test_jitter
// run:    ./test_jitter
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>
#include <map>

#include "jitter.h"

int main() {
    jitter::Generator g;
    g.begin(0xC0FFEE);

    jitter::Config c;

    // ---- interval distribution -------------------------------------------
    std::vector<float> gaps;
    double sum = 0.0;
    const int N = 2000;
    for (int i = 0; i < N; ++i) {
        float gap = g.next_gap(c);
        gaps.push_back(gap);
        sum += gap;
    }
    double mean = sum / N;
    double var = 0.0;
    for (float v : gaps) var += (v - mean) * (v - mean);
    var /= N;
    double sd = std::sqrt(var);

    auto [mn, mx] = std::minmax_element(gaps.begin(), gaps.end());

    printf("INTERVALS  n=%d\n", N);
    printf("  mean   : %6.2f s   (target %.1f)\n", mean, c.interval_s);
    printf("  stddev : %6.2f s   (target %.1f)\n",
           sd, c.interval_s * c.jitter);
    printf("  cv     : %6.3f     (0 = robotic, >0.3 = human)\n", sd / mean);
    printf("  min/max: %6.2f / %6.2f s\n", *mn, *mx);

    // ---- magnitude distribution ------------------------------------------
    int band_drift = 0, band_travel = 0, band_repos = 0, zero = 0;
    long long total_dx = 0, total_dy = 0;
    std::map<int, int> mag_hist;
    for (int i = 0; i < 20000; ++i) {
        int16_t dx, dy;
        g.next_move(dx, dy);
        if (dx == 0 && dy == 0) { ++zero; continue; }
        int m = std::max(std::abs((int)dx), (int)dy ? std::abs((int)dy) : 0);
        mag_hist[m < 4 ? 1 : (m < 13 ? 2 : 3)]++;
        if (m <= 3) ++band_drift;
        else if (m <= 12) ++band_travel;
        else ++band_repos;
        total_dx += dx;
        total_dy += dy;
    }
    int nn = band_drift + band_travel + band_repos;
    printf("\nMAGNITUDE  n=%d (zero moves: %d, should be 0)\n", nn, zero);
    printf("  drift  1-3px : %5d  %5.1f%%  (target 85%%)\n",
           band_drift, 100.0 * band_drift / nn);
    printf("  travel 4-12px: %5d  %5.1f%%  (target 10%%)\n",
           band_travel, 100.0 * band_travel / nn);
    printf("  repos 13-40px: %5d  %5.1f%%  (target  5%%)\n",
           band_repos, 100.0 * band_repos / nn);
    printf("  net drift    : dx=%lld dy=%lld  (near 0 = no runaway)\n",
           total_dx, total_dy);

    // ---- key probability -------------------------------------------------
    int keys = 0;
    for (int i = 0; i < 10000; ++i) if (g.wants_key(c)) ++keys;
    printf("\nKEYS  %d/10000 = %.1f%%  (target %.0f%%)\n",
           keys, keys / 100.0, c.key_prob * 100);

    // ---- determinism -----------------------------------------------------
    jitter::Generator a, b;
    a.begin(1234); b.begin(1234);
    bool same = true;
    for (int i = 0; i < 100; ++i) {
        int16_t ax, ay, bx, by;
        a.next_move(ax, ay);
        b.next_move(bx, by);
        if (ax != bx || ay != by) { same = false; break; }
    }
    printf("\nDETERMINISM  same seed -> same stream: %s\n", same ? "yes" : "NO");

    // ---- verdict ---------------------------------------------------------
    bool ok = (sd / mean > 0.30)            // varies like a human
              && zero == 0                   // never emits a no-op
              && std::abs(total_dx) < 50000  // no runaway drift
              && same;
    printf("\nRESULT: %s\n", ok ? "SOLID - distribution is human-shaped"
                                : "FAIL - distribution too regular");
    return ok ? 0 : 1;
}
