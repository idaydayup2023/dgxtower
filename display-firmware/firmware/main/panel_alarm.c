#include "panel_alarm.h"
#include <limits.h>
panel_level_t panel_classify(bool fresh, bool ever_fed, bool configured_problem,
                             int32_t temp_c, int32_t queue, bool gpu_stuck, bool fan_fault)
{
    if (fan_fault || (!fresh && ever_fed)) return PANEL_CRITICAL;
    if (!fresh) return configured_problem ? PANEL_WARNING : PANEL_NORMAL;
    if (gpu_stuck || temp_c > 80 || temp_c <= 0 || temp_c > 150) return PANEL_CRITICAL;
    if (temp_c >= 75 || queue > 5) return PANEL_WARNING;
    return PANEL_NORMAL;
}
void panel_alarm_set(panel_alarm_t *a, panel_level_t l, uint32_t now)
{
    if (a->level != l) { a->level = l; a->since_ms = now; }
}
bool panel_alarm_bright(const panel_alarm_t *a, uint32_t now)
{
    return a->level != PANEL_CRITICAL || ((now - a->since_ms) % 1000u) < 500u;
}
bool panel_alarm_flash(const panel_alarm_t *a, uint32_t now)
{
    return a->level == PANEL_CRITICAL && (now - a->since_ms) < 3000u && panel_alarm_bright(a, now);
}
