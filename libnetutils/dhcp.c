/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdint.h>

int do_dhcp(char* iname) {
    (void)iname;
    errno = ENOSYS;
    return -1;
}

void get_dhcp_info(uint32_t* ipaddr, uint32_t* gateway, uint32_t* prefixLength, uint32_t* dns1,
                   uint32_t* dns2, uint32_t* server, uint32_t* lease) {
    if (ipaddr) *ipaddr = 0;
    if (gateway) *gateway = 0;
    if (prefixLength) *prefixLength = 0;
    if (dns1) *dns1 = 0;
    if (dns2) *dns2 = 0;
    if (server) *server = 0;
    if (lease) *lease = 0;
}
