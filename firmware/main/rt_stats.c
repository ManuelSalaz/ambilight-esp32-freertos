#include "rt_stats.h"
#include "rt_shared.h"
#include <string.h>
#include <stdlib.h>

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static rt_stats_t   s;

static void reset_window(void)
{
    s.refresh_count = 0;
    s.period_min_us = INT64_MAX;
    s.period_max_us = 0;
    s.period_sum_us = 0;
    s.jitter_max_us = 0;
    s.jitter_sum_us = 0;
    s.exec_max_us   = 0;
    s.e2e_sum_us    = 0;
    s.e2e_count     = 0;
    s.rx_packets    = 0;
    s.rx_frames     = 0;
}

void rt_stats_init(void)
{
    memset(&s, 0, sizeof(s));
    reset_window();
}

void rt_stats_refresh_sample(int64_t period_us, int64_t exec_us, bool missed)
{
    int64_t jitter = llabs(period_us - REFRESH_PERIOD_US);

    taskENTER_CRITICAL(&s_lock);
    s.refresh_count++;
    s.total_refresh++;
    if (period_us > 0) {
        if (period_us < s.period_min_us) s.period_min_us = period_us;
        if (period_us > s.period_max_us) s.period_max_us = period_us;
        s.period_sum_us += period_us;
        if (jitter > s.jitter_max_us) s.jitter_max_us = jitter;
        s.jitter_sum_us += jitter;
    }
    if (exec_us > s.exec_max_us) s.exec_max_us = exec_us;
    if (exec_us > s.wcet_us)     s.wcet_us     = exec_us;
    if (missed) s.deadline_misses++;
    taskEXIT_CRITICAL(&s_lock);
}

void rt_stats_e2e_sample(int64_t latency_us)
{
    taskENTER_CRITICAL(&s_lock);
    s.e2e_sum_us += latency_us;
    s.e2e_count++;
    taskEXIT_CRITICAL(&s_lock);
}

void rt_stats_rx_packet(bool valid)
{
    taskENTER_CRITICAL(&s_lock);
    s.rx_packets++;
    s.total_rx_packets++;
    if (!valid) s.total_bad_packets++;
    taskEXIT_CRITICAL(&s_lock);
}

void rt_stats_rx_frame(uint32_t lost_frames)
{
    taskENTER_CRITICAL(&s_lock);
    s.rx_frames++;
    s.total_rx_frames++;
    s.total_lost_frames += lost_frames;
    taskEXIT_CRITICAL(&s_lock);
}

void rt_stats_button(int64_t react_us, int64_t resp_us)
{
    taskENTER_CRITICAL(&s_lock);
    s.button_events++;
    s.btn_react_last_us = react_us;
    s.btn_resp_last_us  = resp_us;
    if (resp_us > s.btn_resp_max_us) s.btn_resp_max_us = resp_us;
    taskEXIT_CRITICAL(&s_lock);
}

void rt_stats_snapshot(rt_stats_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    *out = s;
    reset_window();
    taskEXIT_CRITICAL(&s_lock);
}
