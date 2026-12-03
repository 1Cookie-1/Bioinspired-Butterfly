#include "app_scheduler.h"

#include "app_config.h"
#include "common_time.h"

_Static_assert(APP_STATE_UPDATE_PERIOD_MS > 0U &&
               APP_STATE_UPDATE_PERIOD_MS <= UINT32_MAX / 2U,
               "Invalid application update period.");

void App_Scheduler_Init(App_Scheduler_t *scheduler, TimeMs_t now)
{
    if (scheduler != NULL) {
        scheduler->last_update_ms = now;
    }
}

bool App_Scheduler_Poll(App_Scheduler_t *scheduler, TimeMs_t now)
{
    if (scheduler == NULL ||
        Common_Time_ElapsedMs(now, scheduler->last_update_ms) < APP_STATE_UPDATE_PERIOD_MS) {
        return false;
    }
    scheduler->last_update_ms = now;
    return true;
}
