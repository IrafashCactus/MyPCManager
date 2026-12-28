/**
 * @file battery.c
 * @brief Battery status and capacity reporting using native Windows APIs.
 */

#include "modules/battery.h"

#include <windows.h>
#include <setupapi.h>
#include <stdlib.h>
#include <string.h>
#include <winioctl.h>
#include <poclass.h>

/* Windows battery interface GUID, not exposed by all MinGW header versions. */
static const GUID MPM_GUID_DEVINTERFACE_BATTERY = {
    0x72631e54, 0x78a4, 0x11d0,
    {0xbc, 0xf7, 0x00, 0xaa, 0x00, 0xb7, 0xb3, 0x2a}
};

/* Win32 SYSTEM_POWER_STATUS constants. */
#define MPM_AC_OFFLINE       0
#define MPM_AC_ONLINE        1
#define MPM_BATTERY_CHARGING 8
#define MPM_BATTERY_NONE     128
#define MPM_BATTERY_UNKNOWN  255

static void query_battery_capacity(MpmBatteryInfo *info) {
    HDEVINFO devices;
    SP_DEVICE_INTERFACE_DATA interface_data;
    DWORD index;

    devices = SetupDiGetClassDevsW(&MPM_GUID_DEVINTERFACE_BATTERY,
                                   NULL,
                                   NULL,
                                   DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) {
        return;
    }

    memset(&interface_data, 0, sizeof(interface_data));
    interface_data.cbSize = sizeof(interface_data);

    for (index = 0;
         SetupDiEnumDeviceInterfaces(devices,
                                     NULL,
                                     &MPM_GUID_DEVINTERFACE_BATTERY,
                                     index,
                                     &interface_data);
         ++index) {
        DWORD required_size = 0;
        PSP_DEVICE_INTERFACE_DETAIL_DATA_W detail;
        HANDLE battery;
        ULONG timeout_ms = 0;
        ULONG battery_tag = 0;
        DWORD bytes_returned = 0;
        BATTERY_QUERY_INFORMATION query;
        BATTERY_INFORMATION battery_info;

        SetupDiGetDeviceInterfaceDetailW(devices,
                                         &interface_data,
                                         NULL,
                                         0,
                                         &required_size,
                                         NULL);
        if (required_size == 0) {
            continue;
        }

        detail = (PSP_DEVICE_INTERFACE_DETAIL_DATA_W)malloc(required_size);
        if (detail == NULL) {
            break;
        }
        detail->cbSize = sizeof(*detail);

        if (!SetupDiGetDeviceInterfaceDetailW(devices,
                                              &interface_data,
                                              detail,
                                              required_size,
                                              NULL,
                                              NULL)) {
            free(detail);
            continue;
        }

        battery = CreateFileW(detail->DevicePath,
                              GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              NULL,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL,
                              NULL);
        free(detail);
        if (battery == INVALID_HANDLE_VALUE) {
            continue;
        }

        if (!DeviceIoControl(battery,
                             IOCTL_BATTERY_QUERY_TAG,
                             &timeout_ms,
                             sizeof(timeout_ms),
                             &battery_tag,
                             sizeof(battery_tag),
                             &bytes_returned,
                             NULL) || battery_tag == 0) {
            CloseHandle(battery);
            continue;
        }

        memset(&query, 0, sizeof(query));
        query.BatteryTag = battery_tag;
        query.InformationLevel = BatteryInformation;
        memset(&battery_info, 0, sizeof(battery_info));

        if (DeviceIoControl(battery,
                            IOCTL_BATTERY_QUERY_INFORMATION,
                            &query,
                            sizeof(query),
                            &battery_info,
                            sizeof(battery_info),
                            &bytes_returned,
                            NULL) &&
            bytes_returned >= sizeof(battery_info) &&
            battery_info.DesignedCapacity != 0 &&
            battery_info.FullChargedCapacity != 0 &&
            battery_info.DesignedCapacity != BATTERY_UNKNOWN_CAPACITY &&
            battery_info.FullChargedCapacity != BATTERY_UNKNOWN_CAPACITY &&
            (battery_info.Capabilities & BATTERY_CAPACITY_RELATIVE) == 0) {
            info->design_capacity_mwh = battery_info.DesignedCapacity;
            info->full_charge_capacity_mwh = battery_info.FullChargedCapacity;
            info->capacity_valid = 1;
            CloseHandle(battery);
            break;
        }

        CloseHandle(battery);
    }

    SetupDiDestroyDeviceInfoList(devices);
}

MpmStatus mpm_battery_query(MpmBatteryInfo *info) {
    SYSTEM_POWER_STATUS power_status;

    if (info == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(info, 0, sizeof(*info));
    info->is_plugged_in = -1;

    if (!GetSystemPowerStatus(&power_status)) {
        return MPM_ERR_SYSTEM;
    }

    if (power_status.ACLineStatus == MPM_AC_ONLINE) {
        info->is_plugged_in = 1;
    } else if (power_status.ACLineStatus == MPM_AC_OFFLINE) {
        info->is_plugged_in = 0;
    }

    if (power_status.BatteryFlag != MPM_BATTERY_UNKNOWN &&
        (power_status.BatteryFlag & MPM_BATTERY_NONE) != 0) {
        return MPM_OK;
    }

    if (power_status.BatteryFlag == MPM_BATTERY_UNKNOWN &&
        power_status.BatteryLifePercent == MPM_BATTERY_UNKNOWN) {
        return MPM_OK;
    }

    info->is_present = 1;
    if (power_status.BatteryFlag != MPM_BATTERY_UNKNOWN &&
        (power_status.BatteryFlag & MPM_BATTERY_CHARGING) != 0) {
        info->is_charging = 1;
    }

    if (power_status.BatteryLifePercent <= 100) {
        info->percent_valid = 1;
        info->charge_percent = power_status.BatteryLifePercent;
    }

    query_battery_capacity(info);
    return MPM_OK;
}
