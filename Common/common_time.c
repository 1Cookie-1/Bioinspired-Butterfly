#include "common_time.h"

TimeMs_t Common_Time_ElapsedMs(TimeMs_t now, TimeMs_t since)
{
    return now - since;
}
