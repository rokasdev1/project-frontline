#include "../src/platform/platform.h"
#include <mach/mach.h>
#include <mach/mach_time.h>

double platform_time_sec(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) mach_timebase_info(&tb);
    uint64_t t = mach_absolute_time();
    return (double)t * (double)tb.numer / ((double)tb.denom * 1e9);
}

size_t platform_rss_bytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                  (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (size_t)info.resident_size;
    }
    return 0;
}

const char *platform_os_name(void) { return "macOS ARM64 (Headless Test)"; }
