#include "modules/cleaner.h"
#include "modules/power.h"

static int check_power_delay(void) {
    uint32_t seconds = 0;
    if (mpm_power_parse_delay(L"90", MPM_DELAY_SECONDS, &seconds) != MPM_OK ||
        seconds != 90) {
        return 0;
    }
    if (mpm_power_parse_delay(L"2", MPM_DELAY_MINUTES, &seconds) != MPM_OK ||
        seconds != 120) {
        return 0;
    }
    if (mpm_power_parse_delay(L"0", MPM_DELAY_MINUTES, &seconds) == MPM_OK) {
        return 0;
    }
    if (mpm_power_parse_delay(L"1x", MPM_DELAY_SECONDS, &seconds) == MPM_OK) {
        return 0;
    }
    return 1;
}

static int check_cleaner_confirmation(void) {
    MpmCleanupSummary summary;
    if (mpm_cleaner_execute(0, &summary) != MPM_ERR_CANCELLED) {
        return 0;
    }
    return 1;
}

int main(void) {
    return check_power_delay() && check_cleaner_confirmation() ? 0 : 1;
}
