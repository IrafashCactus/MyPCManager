/**
 * @file network.c
 * @brief Native Win32 network adapter inspection, diagnostics, and DNS flush.
 */

#include "modules/network.h"

/* Winsock2 must always be included before windows.h / iphlpapi.h. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "modules/logger.h"

/* Exported by dnsapi.dll (libdnsapi.a); not always declared in MinGW windns.h. */
extern BOOL WINAPI DnsFlushResolverCache(void);

#define MPM_NET_DEFAULT_TIMEOUT_MS 3000u
#define MPM_NET_DEFAULT_PING_IP    L"1.1.1.1"
#define MPM_NET_MAX_RESOLVED_IPS   4

static void net_copy_wstr(wchar_t *dst, size_t dst_cap, const wchar_t *src) {
    size_t len;

    if (dst == NULL || dst_cap == 0) {
        return;
    }

    if (src == NULL) {
        dst[0] = L'\0';
        return;
    }

    len = wcslen(src);
    if (len >= dst_cap) {
        len = dst_cap - 1;
    }

    memcpy(dst, src, len * sizeof(wchar_t));
    dst[len] = L'\0';
}

static void net_append_wstr(wchar_t *dst, size_t dst_cap, const wchar_t *src) {
    size_t cur_len;
    size_t src_len;
    size_t copy_len;

    if (dst == NULL || src == NULL || dst_cap == 0) {
        return;
    }

    cur_len = wcslen(dst);
    if (cur_len >= dst_cap - 1) {
        return;
    }

    src_len = wcslen(src);
    copy_len = dst_cap - 1 - cur_len;
    if (src_len < copy_len) {
        copy_len = src_len;
    }

    memcpy(dst + cur_len, src, copy_len * sizeof(wchar_t));
    dst[cur_len + copy_len] = L'\0';
}

static const wchar_t *if_type_to_string(IFTYPE if_type) {
    switch (if_type) {
        case IF_TYPE_ETHERNET_CSMACD:   return L"Ethernet";
        case IF_TYPE_IEEE80211:         return L"Wi-Fi";
        case IF_TYPE_SOFTWARE_LOOPBACK: return L"Loopback";
        case IF_TYPE_TUNNEL:            return L"Tunnel / VPN";
        case IF_TYPE_PPP:               return L"PPP";
        default:                        return L"Other";
    }
}

static int sockaddr_to_wstr(const SOCKADDR *sa,
                            wchar_t *buffer,
                            size_t buffer_cap) {
    if (sa == NULL || buffer == NULL || buffer_cap == 0) {
        return 0;
    }

    buffer[0] = L'\0';

    if (sa->sa_family == AF_INET) {
        const SOCKADDR_IN *sin = (const SOCKADDR_IN *)sa;
        return InetNtopW(AF_INET,
                         (void *)&sin->sin_addr,
                         buffer,
                         buffer_cap) != NULL;
    }

    if (sa->sa_family == AF_INET6) {
        const SOCKADDR_IN6 *sin6 = (const SOCKADDR_IN6 *)sa;
        return InetNtopW(AF_INET6,
                         (void *)&sin6->sin6_addr,
                         buffer,
                         buffer_cap) != NULL;
    }

    return 0;
}

static void format_mac_address(const BYTE *bytes,
                               ULONG length,
                               wchar_t *buffer,
                               size_t buffer_cap) {
    ULONG i;

    if (buffer == NULL || buffer_cap == 0) {
        return;
    }

    buffer[0] = L'\0';
    if (bytes == NULL || length == 0) {
        net_copy_wstr(buffer, buffer_cap, L"Unavailable");
        return;
    }

    for (i = 0; i < length; ++i) {
        wchar_t part[8];
        swprintf(part,
                 sizeof(part) / sizeof(part[0]),
                 (i == 0) ? L"%02X" : L":%02X",
                 (unsigned int)bytes[i]);
        net_append_wstr(buffer, buffer_cap, part);
    }
}

static const wchar_t *icmp_status_to_message(DWORD status) {
    switch (status) {
        case IP_SUCCESS:               return L"Reply received.";
        case IP_REQ_TIMED_OUT:         return L"Request timed out (no response).";
        case IP_DEST_NET_UNREACHABLE:  return L"Destination network is unreachable (no route/internet).";
        case IP_DEST_HOST_UNREACHABLE: return L"Destination host is unreachable.";
        case IP_DEST_PROT_UNREACHABLE: return L"Destination protocol is unreachable.";
        case IP_DEST_PORT_UNREACHABLE: return L"Destination port is unreachable.";
        case IP_GENERAL_FAILURE:       return L"General network failure (check connection/adapter).";
        case IP_TTL_EXPIRED_TRANSIT:   return L"TTL expired in transit.";
        default:                       return L"ICMP request did not succeed.";
    }
}

static const wchar_t *winsock_dns_error_to_message(int err) {
    switch (err) {
        case WSAHOST_NOT_FOUND: return L"Hostname not found by DNS server.";
        case WSATRY_AGAIN:      return L"Temporary DNS failure (server did not respond in time).";
        case WSANO_RECOVERY:    return L"Non-recoverable DNS server error.";
        case WSANO_DATA:        return L"Hostname exists, but has no IP address records.";
        case WSAENETDOWN:       return L"Network subsystem is down.";
        case WSAENETUNREACH:    return L"Network is unreachable.";
        case WSAETIMEDOUT:      return L"DNS lookup timed out.";
        default:                return L"DNS resolution failed.";
    }
}

MpmStatus mpm_network_list_adapters(MpmNetworkAdapter *adapters,
                                    size_t capacity,
                                    size_t *out_count) {
    ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS |
                  GAA_FLAG_SKIP_MULTICAST |
                  GAA_FLAG_SKIP_ANYCAST;
    ULONG buf_size = 16384;
    IP_ADAPTER_ADDRESSES *head = NULL;
    IP_ADAPTER_ADDRESSES *curr;
    ULONG ret;
    int attempt;
    size_t count = 0;

    if (adapters == NULL || out_count == NULL || capacity == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    *out_count = 0;

    /* Retry up to 3 times if adapter list grows between calls. */
    for (attempt = 0; attempt < 3; ++attempt) {
        head = (IP_ADAPTER_ADDRESSES *)malloc(buf_size);
        if (head == NULL) {
            return MPM_ERR_OUT_OF_MEMORY;
        }

        ret = GetAdaptersAddresses(AF_UNSPEC, flags, NULL, head, &buf_size);
        if (ret == ERROR_BUFFER_OVERFLOW) {
            free(head);
            head = NULL;
            continue;
        }
        break;
    }

    if (head == NULL) {
        return MPM_ERR_SYSTEM;
    }

    if (ret == ERROR_NO_DATA) {
        free(head);
        return MPM_OK;
    }

    if (ret != NO_ERROR) {
        free(head);
        return MPM_ERR_SYSTEM;
    }

    for (curr = head; curr != NULL && count < capacity; curr = curr->Next) {
        MpmNetworkAdapter *entry = &adapters[count];
        MIB_IF_ROW2 if_row;
        IP_ADAPTER_UNICAST_ADDRESS *uc;
        IP_ADAPTER_GATEWAY_ADDRESS *gw;
        IP_ADAPTER_DNS_SERVER_ADDRESS *dns;
        size_t dns_count = 0;

        memset(entry, 0, sizeof(*entry));
        net_copy_wstr(entry->friendly_name,
                      MPM_NET_NAME_MAX,
                      curr->FriendlyName);
        net_copy_wstr(entry->description,
                      MPM_NET_DESC_MAX,
                      curr->Description);
        net_copy_wstr(entry->type_name,
                      sizeof(entry->type_name) / sizeof(entry->type_name[0]),
                      if_type_to_string(curr->IfType));

        entry->is_connected = (curr->OperStatus == IfOperStatusUp);
        entry->is_virtual = (curr->IfType == IF_TYPE_SOFTWARE_LOOPBACK ||
                             curr->IfType == IF_TYPE_TUNNEL);

        /* Use GetIfEntry2() to check whether the interface is hardware-backed. */
        memset(&if_row, 0, sizeof(if_row));
        if_row.InterfaceLuid = curr->Luid;
        if (GetIfEntry2(&if_row) == NO_ERROR) {
            if (!if_row.InterfaceAndOperStatusFlags.HardwareInterface) {
                entry->is_virtual = 1;
            }
        }

        /* First IPv4 unicast address + subnet mask. */
        for (uc = curr->FirstUnicastAddress; uc != NULL; uc = uc->Next) {
            if (uc->Address.lpSockaddr != NULL &&
                uc->Address.lpSockaddr->sa_family == AF_INET) {
                ULONG mask_u32 = 0;
                sockaddr_to_wstr(uc->Address.lpSockaddr,
                                 entry->ipv4_address,
                                 MPM_NET_ADDR_MAX);
                if (uc->OnLinkPrefixLength <= 32 &&
                    ConvertLengthToIpv4Mask(uc->OnLinkPrefixLength,
                                            &mask_u32) == NO_ERROR) {
                    struct in_addr mask_addr;
                    mask_addr.S_un.S_addr = mask_u32;
                    InetNtopW(AF_INET,
                              &mask_addr,
                              entry->subnet_mask,
                              MPM_NET_ADDR_MAX);
                }
                break;
            }
        }

        /* First IPv4 default gateway. */
        for (gw = curr->FirstGatewayAddress; gw != NULL; gw = gw->Next) {
            if (gw->Address.lpSockaddr != NULL &&
                gw->Address.lpSockaddr->sa_family == AF_INET) {
                if (sockaddr_to_wstr(gw->Address.lpSockaddr,
                                     entry->default_gateway,
                                     MPM_NET_ADDR_MAX)) {
                    entry->has_gateway = 1;
                    break;
                }
            }
        }

        /* Up to 4 DNS server addresses (preferring IPv4 entries first). */
        for (dns = curr->FirstDnsServerAddress;
             dns != NULL && dns_count < 4;
             dns = dns->Next) {
            wchar_t addr_buf[MPM_NET_ADDR_MAX];
            if (dns->Address.lpSockaddr != NULL &&
                dns->Address.lpSockaddr->sa_family == AF_INET &&
                sockaddr_to_wstr(dns->Address.lpSockaddr,
                                 addr_buf,
                                 sizeof(addr_buf) / sizeof(addr_buf[0]))) {
                if (dns_count > 0) {
                    net_append_wstr(entry->dns_servers, MPM_NET_DNS_LIST_MAX, L", ");
                }
                net_append_wstr(entry->dns_servers, MPM_NET_DNS_LIST_MAX, addr_buf);
                dns_count++;
            }
        }
        if (dns_count == 0) {
            for (dns = curr->FirstDnsServerAddress;
                 dns != NULL && dns_count < 4;
                 dns = dns->Next) {
                wchar_t addr_buf[MPM_NET_ADDR_MAX];
                if (dns->Address.lpSockaddr != NULL &&
                    dns->Address.lpSockaddr->sa_family == AF_INET6 &&
                    sockaddr_to_wstr(dns->Address.lpSockaddr,
                                     addr_buf,
                                     sizeof(addr_buf) / sizeof(addr_buf[0]))) {
                    if (dns_count > 0) {
                        net_append_wstr(entry->dns_servers, MPM_NET_DNS_LIST_MAX, L", ");
                    }
                    net_append_wstr(entry->dns_servers, MPM_NET_DNS_LIST_MAX, addr_buf);
                    dns_count++;
                }
            }
        }

        format_mac_address(curr->PhysicalAddress,
                           curr->PhysicalAddressLength,
                           entry->mac_address,
                           MPM_NET_MAC_MAX);

        count++;
    }

    free(head);
    *out_count = count;
    return MPM_OK;
}

MpmStatus mpm_network_test_connectivity(const wchar_t *target_ipv4,
                                        uint32_t timeout_ms,
                                        MpmNetworkTestResult *result) {
    struct in_addr dest_addr;
    HANDLE icmp_handle;
    char send_data[32] = "MyPCManagerConnectivityCheck";
    DWORD reply_size;
    void *reply_buffer;
    DWORD replies;
    ULONGLONG start_ms;
    ULONGLONG end_ms;

    if (target_ipv4 == NULL || target_ipv4[0] == L'\0' || result == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(result, 0, sizeof(*result));
    net_copy_wstr(result->target, MPM_NET_DESC_MAX, target_ipv4);

    if (timeout_ms == 0) {
        timeout_ms = MPM_NET_DEFAULT_TIMEOUT_MS;
    }

    if (InetPtonW(AF_INET, target_ipv4, &dest_addr) != 1) {
        net_copy_wstr(result->summary,
                      MPM_NET_MSG_MAX,
                      L"Invalid IPv4 address.");
        net_copy_wstr(result->details,
                      MPM_NET_MSG_MAX,
                      L"Enter a dotted IPv4 address such as 1.1.1.1 or 8.8.8.8.");
        return MPM_ERR_INVALID_ARG;
    }

    icmp_handle = IcmpCreateFile();
    if (icmp_handle == INVALID_HANDLE_VALUE) {
        result->win32_or_ip_status = (uint32_t)GetLastError();
        net_copy_wstr(result->summary,
                      MPM_NET_MSG_MAX,
                      L"Could not initialize ICMP connectivity test.");
        return MPM_ERR_SYSTEM;
    }

    reply_size = (DWORD)(sizeof(ICMP_ECHO_REPLY) + sizeof(send_data) + 16);
    reply_buffer = malloc(reply_size);
    if (reply_buffer == NULL) {
        IcmpCloseHandle(icmp_handle);
        return MPM_ERR_OUT_OF_MEMORY;
    }

    memset(reply_buffer, 0, reply_size);
    start_ms = GetTickCount64();

    replies = IcmpSendEcho2(icmp_handle,
                            NULL,
                            NULL,
                            NULL,
                            (IPAddr)dest_addr.S_un.S_addr,
                            send_data,
                            (WORD)sizeof(send_data),
                            NULL,
                            reply_buffer,
                            reply_size,
                            (DWORD)timeout_ms);
    end_ms = GetTickCount64();

    if (replies > 0) {
        const ICMP_ECHO_REPLY *echo = (const ICMP_ECHO_REPLY *)reply_buffer;
        result->win32_or_ip_status = (uint32_t)echo->Status;
        result->elapsed_ms = (uint32_t)echo->RoundTripTime;

        if (echo->Status == IP_SUCCESS) {
            result->succeeded = 1;
            swprintf(result->summary,
                     MPM_NET_MSG_MAX,
                     L"Connectivity OK — %ls responded in ~%u ms.",
                     target_ipv4,
                     (unsigned int)result->elapsed_ms);
            swprintf(result->details,
                     MPM_NET_MSG_MAX,
                     L"ICMP echo reply received (TTL=%u). Note: some networks block ICMP even when HTTPS works.",
                     (unsigned int)echo->Options.Ttl);
        } else {
            swprintf(result->summary,
                     MPM_NET_MSG_MAX,
                     L"Connectivity test failed for %ls.",
                     target_ipv4);
            swprintf(result->details,
                     MPM_NET_MSG_MAX,
                     L"%ls (status %u).",
                     icmp_status_to_message(echo->Status),
                     (unsigned int)echo->Status);
        }
    } else {
        DWORD err = GetLastError();
        result->win32_or_ip_status = (uint32_t)err;
        result->elapsed_ms = (uint32_t)(end_ms - start_ms);
        swprintf(result->summary,
                 MPM_NET_MSG_MAX,
                 L"Connectivity test failed for %ls.",
                 target_ipv4);
        swprintf(result->details,
                 MPM_NET_MSG_MAX,
                 L"%ls (status %u, elapsed %u ms). This indicates a general connectivity issue or firewall blocking ICMP.",
                 icmp_status_to_message(err),
                 (unsigned int)err,
                 (unsigned int)result->elapsed_ms);
    }

    free(reply_buffer);
    IcmpCloseHandle(icmp_handle);
    return MPM_OK;
}

MpmStatus mpm_network_test_dns(const wchar_t *hostname,
                               MpmNetworkTestResult *result) {
    WSADATA wsa_data;
    ADDRINFOW hints;
    ADDRINFOW *res_list = NULL;
    ADDRINFOW *curr;
    ULONGLONG start_ms;
    ULONGLONG end_ms;
    int wsa_err;
    int gai_err;
    int ip_count = 0;

    if (hostname == NULL || hostname[0] == L'\0' || result == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(result, 0, sizeof(*result));
    net_copy_wstr(result->target, MPM_NET_DESC_MAX, hostname);

    wsa_err = WSAStartup(MAKEWORD(2, 2), &wsa_data);
    if (wsa_err != 0) {
        result->win32_or_ip_status = (uint32_t)wsa_err;
        net_copy_wstr(result->summary,
                      MPM_NET_MSG_MAX,
                      L"Could not initialize Windows Sockets for DNS test.");
        return MPM_ERR_SYSTEM;
    }

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    start_ms = GetTickCount64();
    gai_err = GetAddrInfoW(hostname, NULL, &hints, &res_list);
    end_ms = GetTickCount64();
    result->elapsed_ms = (uint32_t)(end_ms - start_ms);

    if (gai_err != 0) {
        result->win32_or_ip_status = (uint32_t)gai_err;
        swprintf(result->summary,
                 MPM_NET_MSG_MAX,
                 L"DNS resolution FAILED for %ls.",
                 hostname);
        swprintf(result->details,
                 MPM_NET_MSG_MAX,
                 L"%ls (error %d, elapsed %u ms). If IP connectivity works, the issue is specific to DNS.",
                 winsock_dns_error_to_message(gai_err),
                 gai_err,
                 (unsigned int)result->elapsed_ms);
        WSACleanup();
        return MPM_OK;
    }

    result->succeeded = 1;
    net_copy_wstr(result->details, MPM_NET_MSG_MAX, L"Resolved addresses: ");

    for (curr = res_list;
         curr != NULL && ip_count < MPM_NET_MAX_RESOLVED_IPS;
         curr = curr->ai_next) {
        wchar_t ip_buf[MPM_NET_ADDR_MAX];
        if (sockaddr_to_wstr(curr->ai_addr,
                             ip_buf,
                             sizeof(ip_buf) / sizeof(ip_buf[0]))) {
            if (ip_count > 0) {
                net_append_wstr(result->details, MPM_NET_MSG_MAX, L", ");
            }
            net_append_wstr(result->details, MPM_NET_MSG_MAX, ip_buf);
            ip_count++;
        }
    }

    swprintf(result->summary,
             MPM_NET_MSG_MAX,
             L"DNS OK — %ls resolved in ~%u ms (%d address(es)).",
             hostname,
             (unsigned int)result->elapsed_ms,
             ip_count);

    FreeAddrInfoW(res_list);
    WSACleanup();
    return MPM_OK;
}

MpmStatus mpm_network_flush_dns(void) {
    BOOL ok = DnsFlushResolverCache();

    mpm_logger_write(ok ? MPM_LOG_INFO : MPM_LOG_ERROR,
                     "network",
                     ok ? L"Flushed Windows DNS resolver cache."
                        : L"Failed to flush Windows DNS resolver cache.");

    return ok ? MPM_OK : MPM_ERR_SYSTEM;
}

MpmStatus mpm_network_run_diagnostics(void) {
    MpmNetworkTestResult result;
    MpmStatus status = mpm_network_test_connectivity(MPM_NET_DEFAULT_PING_IP,
                                                     MPM_NET_DEFAULT_TIMEOUT_MS,
                                                     &result);
    if (status != MPM_OK) {
        return status;
    }
    return result.succeeded ? MPM_OK : MPM_ERR_SYSTEM;
}
