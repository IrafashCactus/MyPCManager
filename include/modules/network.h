#ifndef MPM_MODULES_NETWORK_H
#define MPM_MODULES_NETWORK_H

/**
 * @file network.h
 * @brief Read-only network adapter info, diagnostics, and DNS cache flush.
 */

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MPM_NET_NAME_MAX     128
#define MPM_NET_DESC_MAX     256
#define MPM_NET_ADDR_MAX     64
#define MPM_NET_DNS_LIST_MAX 256
#define MPM_NET_MAC_MAX      32
#define MPM_NET_MSG_MAX      512

/**
 * @brief Snapshot of a single Windows network adapter.
 */
typedef struct MpmNetworkAdapter {
    wchar_t friendly_name[MPM_NET_NAME_MAX];
    wchar_t description[MPM_NET_DESC_MAX];
    wchar_t type_name[32];
    int is_connected;
    int is_virtual;
    int has_gateway;
    wchar_t ipv4_address[MPM_NET_ADDR_MAX];
    wchar_t subnet_mask[MPM_NET_ADDR_MAX];
    wchar_t default_gateway[MPM_NET_ADDR_MAX];
    wchar_t dns_servers[MPM_NET_DNS_LIST_MAX];
    wchar_t mac_address[MPM_NET_MAC_MAX];
} MpmNetworkAdapter;

/**
 * @brief Result of an ICMP connectivity check or DNS hostname lookup.
 */
typedef struct MpmNetworkTestResult {
    int succeeded;
    uint32_t elapsed_ms;
    uint32_t win32_or_ip_status;
    wchar_t target[MPM_NET_DESC_MAX];
    wchar_t summary[MPM_NET_MSG_MAX];
    wchar_t details[MPM_NET_MSG_MAX];
} MpmNetworkTestResult;

/**
 * @brief Enumerates local network adapters in read-only mode.
 *
 * Uses GetAdaptersAddresses(), ConvertLengthToIpv4Mask(), and GetIfEntry2().
 *
 * @param adapters Caller-allocated array receiving adapter snapshots.
 * @param capacity Maximum number of entries that fit in adapters.
 * @param out_count Output receiving the number of adapters written.
 * @return MPM_OK on success, MPM_ERR_INVALID_ARG on bad parameters, or
 *         MPM_ERR_SYSTEM / MPM_ERR_OUT_OF_MEMORY on failure.
 */
MpmStatus mpm_network_list_adapters(MpmNetworkAdapter *adapters,
                                    size_t capacity,
                                    size_t *out_count);

/**
 * @brief Tests IPv4 connectivity to a target IP using IcmpSendEcho2().
 *
 * @param target_ipv4 Dotted-quad IPv4 string (e.g., L"1.1.1.1").
 * @param timeout_ms Timeout in milliseconds (defaults to 3000 if 0).
 * @param result Output receiving success state, RTT, and readable explanation.
 * @return MPM_OK if the check ran (inspect result->succeeded), or
 *         MPM_ERR_INVALID_ARG / MPM_ERR_SYSTEM if it could not be initiated.
 */
MpmStatus mpm_network_test_connectivity(const wchar_t *target_ipv4,
                                        uint32_t timeout_ms,
                                        MpmNetworkTestResult *result);

/**
 * @brief Tests DNS resolution for a hostname using GetAddrInfoW().
 *
 * @param hostname Domain/hostname string (e.g., L"example.com").
 * @param result Output receiving resolved addresses, time, and explanation.
 * @return MPM_OK if the lookup ran (inspect result->succeeded), or
 *         MPM_ERR_INVALID_ARG / MPM_ERR_SYSTEM if Winsock could not initialize.
 */
MpmStatus mpm_network_test_dns(const wchar_t *hostname,
                               MpmNetworkTestResult *result);

/**
 * @brief Flushes the local Windows DNS resolver cache.
 *
 * Does NOT modify DNS server settings, adapter configuration, or Winsock.
 *
 * @return MPM_OK if DnsFlushResolverCache() succeeded, else MPM_ERR_SYSTEM.
 */
MpmStatus mpm_network_flush_dns(void);

/**
 * @brief Runs a basic connectivity diagnostic using default public target.
 */
MpmStatus mpm_network_run_diagnostics(void);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_NETWORK_H */
