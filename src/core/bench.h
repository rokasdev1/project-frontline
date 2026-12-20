#ifndef FRONTLINE_BENCH_H
#define FRONTLINE_BENCH_H

#include "game.h"
#include "render.h"

int run_benchmark(const BattleConfig *cfg, double startup_ms);
int run_screenshot_tour(const BattleConfig *cfg);

#endif /* FRONTLINE_BENCH_H */
