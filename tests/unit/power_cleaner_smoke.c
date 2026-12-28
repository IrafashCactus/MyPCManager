#include "modules/cleaner.h"
#include "modules/power.h"
#include "modules/storage.h"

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

static int check_storage_format(void) {
    wchar_t text[32];
    mpm_storage_format_size(1024u, text, 32);
    if (wcscmp(text, L"1.00 KB") != 0) {
        return 0;
    }
    mpm_storage_format_size(0u, text, 32);
    return wcscmp(text, L"0 B") == 0;
}

int main(void) {
    MpmCleanupPlan plan = {0};
    mpm_cleaner_plan_free(&plan);
    return check_power_delay() &&
                   check_cleaner_confirmation() &&
                   check_storage_format()
               ? 0
               : 1;
}
