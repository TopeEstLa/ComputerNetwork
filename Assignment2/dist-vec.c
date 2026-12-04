/** File name: dist-vec.c

*/

#include <stdint.h>
#include <time.h>
#include "dist-vec.h"

net_table_entry* g_net_table; //Network address table in which a router has subnet addresses
int g_net_table_size; //size of g_net_table

fw_table_entry* g_fw_table; //Forwarding table which is used for forwarding packets
int g_fw_table_size; //size of g_fw_table

rt_table_entry* g_rt_table; //Routing table
int g_rt_table_size; //size of g_rt_table

dv_table_entry* g_dv_table; //Distance Vector table
int g_dv_table_size; //size of g_dv_table

typedef struct _dv_neighbor
{
    in_addr_t addr;
    time_t last_seen;
    int active;
} dv_neighbor;

static in_addr_t g_local_addrs[NET_TABLE_SIZE];
static dv_neighbor g_neighbors[MAXNODES];
static int g_neighbors_num = 0;
static int g_configint = 0;

static void dv_rebuild_fw_table(void);
static int dv_recompute_rt_table(void);
static int dv_send_down_routes_breakage(void);

void dv_set_configint(int configint)
{
    g_configint = configint;
}

static int is_own_ip(in_addr_t ip)
{
    int i;
    for (i = 0; i < g_net_table_size; i++)
    {
        if (g_local_addrs[i] == ip)
            return 1;
    }
    return 0;
}

static int is_local_subnet(in_addr_t dest, int mask)
{
    int i;
    for (i = 0; i < g_net_table_size; i++)
    {
        if (g_net_table[i].net == dest && g_net_table[i].mask == mask)
            return 1;
    }
    return 0;
}

static int find_local_itf_for_neighbor(in_addr_t neighbor)
{
    int i;
    for (i = 0; i < g_net_table_size; i++)
    {
        if (g_rt_table[i].status == RTE_UP && g_rt_table[i].itf != -1 &&
            (neighbor & g_net_table[i].mask) == g_net_table[i].net)
        {
            return i;
        }
    }
    return -1;
}

static void touch_neighbor(in_addr_t neighbor)
{
    int i;
    time_t now = time(NULL);

    for (i = 0; i < g_neighbors_num; i++)
    {
        if (g_neighbors[i].addr == neighbor)
        {
            g_neighbors[i].last_seen = now;
            g_neighbors[i].active = 1;
            return;
        }
    }

    if (g_neighbors_num < MAXNODES)
    {
        g_neighbors[g_neighbors_num].addr = neighbor;
        g_neighbors[g_neighbors_num].last_seen = now;
        g_neighbors[g_neighbors_num].active = 1;
        g_neighbors_num++;
    }
}

int dv_init_tables(in_addr_t* addr, int* mask, int addr_num, int* sock)
{
    //initialize g_rt_table with the router's network information
    char itf_prefix[4] = "eth";
    in_addr_t net_addr;
    char buf[10];
    int i;

    g_rt_table = (rt_table_entry*)calloc(RT_TABLE_SIZE, sizeof(rt_table_entry));
    g_fw_table = (fw_table_entry*)calloc(RT_TABLE_SIZE, sizeof(fw_table_entry));
    g_net_table = (net_table_entry*)calloc(NET_TABLE_SIZE, sizeof(net_table_entry));
    g_dv_table = (dv_table_entry*)calloc(DV_TABLE_SIZE, sizeof(dv_table_entry));

    if (g_rt_table == NULL || g_fw_table == NULL || g_net_table == NULL || g_dv_table == NULL)
    {
        perror("routing tables cannot be allocated memory");
        exit(1);
    }

    g_rt_table_size = 0;
    g_dv_table_size = 0;
    g_net_table_size = 0;
    g_fw_table_size = 0;
    g_neighbors_num = 0;

    for (i = 0; i < addr_num; i++)
    {
        net_addr = addr[i] & mask[i];
        g_local_addrs[i] = addr[i];

        g_rt_table[i].dest = net_addr;
        g_rt_table[i].mask = mask[i];
        g_rt_table[i].next = 0;
        g_rt_table[i].hop = 1;
        g_rt_table[i].itf = sock[i];
        strcpy(g_rt_table[i].itf_name, itf_prefix);
        sprintf(buf, "%d", i);
        strcat(g_rt_table[i].itf_name, buf);
        g_rt_table[i].status = RTE_UP;
        g_rt_table_size++;

        g_net_table[i].net = net_addr;
        g_net_table[i].mask = mask[i];
        g_net_table_size++;

        g_fw_table[i].dest = net_addr;
        g_fw_table[i].mask = mask[i];
        g_fw_table[i].next = 0;
        g_fw_table[i].itf = sock[i];
        strcpy(g_fw_table[i].itf_name, g_rt_table[i].itf_name);
        g_fw_table_size++;
    }

    return 0;
}

int dv_create_dv_table()
{
    g_dv_table = (dv_table_entry*)calloc(DV_TABLE_SIZE, sizeof(dv_table_entry));
    if (g_dv_table == NULL)
    {
        perror("dv_table cannot be allocated memory");
        exit(1);
    }
    g_dv_table_size = 0;
    return 0;
}

int dv_remove_dv_table()
{
    free(g_dv_table);
    g_dv_table = 0;
    g_dv_table_size = 0;
    return 0;
}

/* Update per-neighbor distance vector entries before Bellman-Ford relaxation */
int dv_update_dv_table(in_addr_t neighbor, dv_entry* dv, int dv_entry_num)
{
    int i, k;

    for (i = 0; i < dv_entry_num; i++)
    {
        int new_hop;
        int found = 0;

        if (is_local_subnet(dv[i].dest, dv[i].mask))
            continue;

        if (dv[i].hop <= 0 || dv[i].hop >= DV_INFINITY || (dv[i].hop + 1) >= DV_INFINITY)
            new_hop = DV_INFINITY;
        else
            new_hop = dv[i].hop + 1;

        for (k = 0; k < g_dv_table_size; k++)
        {
            if (g_dv_table[k].dest == dv[i].dest &&
                g_dv_table[k].mask == dv[i].mask &&
                g_dv_table[k].next == neighbor)
            {
                g_dv_table[k].hop = new_hop;
                found = 1;
                break;
            }
        }

        if (!found && new_hop < DV_INFINITY && g_dv_table_size < DV_TABLE_SIZE)
        {
            g_dv_table[g_dv_table_size].dest = dv[i].dest;
            g_dv_table[g_dv_table_size].mask = dv[i].mask;
            g_dv_table[g_dv_table_size].next = neighbor;
            g_dv_table[g_dv_table_size].hop = new_hop;
            g_dv_table_size++;
        }
    }

    return 0;
}

static void dv_rebuild_fw_table(void)
{
    int i;
    g_fw_table_size = 0;

    for (i = 0; i < g_rt_table_size; i++)
    {
        if (g_rt_table[i].status == RTE_UP &&
            g_rt_table[i].hop < DV_INFINITY &&
            g_rt_table[i].itf != -1)
        {
            g_fw_table[g_fw_table_size].dest = g_rt_table[i].dest;
            g_fw_table[g_fw_table_size].mask = g_rt_table[i].mask;
            g_fw_table[g_fw_table_size].next = g_rt_table[i].next;
            g_fw_table[g_fw_table_size].itf = g_rt_table[i].itf;
            strcpy(g_fw_table[g_fw_table_size].itf_name, g_rt_table[i].itf_name);
            g_fw_table_size++;
        }
    }
}

/* Recompute routing table from g_dv_table using Bellman-Ford; returns 1 if changed */
static int dv_recompute_rt_table(void)
{
    int k, r;
    int changed = 0;

    for (k = 0; k < g_dv_table_size; k++)
    {
        int exists = 0;
        if (g_dv_table[k].hop >= DV_INFINITY || is_local_subnet(g_dv_table[k].dest, g_dv_table[k].mask))
            continue;

        for (r = 0; r < g_rt_table_size; r++)
        {
            if (g_rt_table[r].dest == g_dv_table[k].dest && g_rt_table[r].mask == g_dv_table[k].mask)
            {
                exists = 1;
                break;
            }
        }

        if (!exists && g_rt_table_size < RT_TABLE_SIZE)
        {
            g_rt_table[g_rt_table_size].dest = g_dv_table[k].dest;
            g_rt_table[g_rt_table_size].mask = g_dv_table[k].mask;
            g_rt_table[g_rt_table_size].next = 0;
            g_rt_table[g_rt_table_size].hop = DV_INFINITY;
            g_rt_table[g_rt_table_size].itf = -1;
            strcpy(g_rt_table[g_rt_table_size].itf_name, "-");
            g_rt_table[g_rt_table_size].status = RTE_DOWN;
            g_rt_table_size++;
            changed = 1;
        }
    }

    for (r = g_net_table_size; r < g_rt_table_size; r++)
    {
        int best_hop = DV_INFINITY;
        in_addr_t best_next = 0;
        int best_itf_idx = -1;
        int new_status, new_hop, new_itf;
        in_addr_t new_next;
        const char* new_name;

        for (k = 0; k < g_dv_table_size; k++)
        {
            int itf_idx;
            int cand_hop;

            if (g_dv_table[k].dest != g_rt_table[r].dest || g_dv_table[k].mask != g_rt_table[r].mask)
                continue;

            itf_idx = find_local_itf_for_neighbor(g_dv_table[k].next);
            if (itf_idx == -1)
                continue;

            cand_hop = g_dv_table[k].hop;
            if (cand_hop < best_hop ||
                (cand_hop == best_hop && cand_hop < DV_INFINITY && g_dv_table[k].next == g_rt_table[r].next))
            {
                best_hop = cand_hop;
                best_next = g_dv_table[k].next;
                best_itf_idx = itf_idx;
            }
        }

        if (best_hop < DV_INFINITY && best_itf_idx != -1)
        {
            new_status = RTE_UP;
            new_hop = best_hop;
            new_next = best_next;
            new_itf = g_rt_table[best_itf_idx].itf;
            new_name = g_rt_table[best_itf_idx].itf_name;
        }
        else
        {
            new_status = RTE_DOWN;
            new_hop = DV_INFINITY;
            new_next = 0;
            new_itf = -1;
            new_name = "-";
        }

        if (g_rt_table[r].status != new_status ||
            g_rt_table[r].hop != new_hop ||
            g_rt_table[r].next != new_next ||
            g_rt_table[r].itf != new_itf)
        {
            g_rt_table[r].status = new_status;
            g_rt_table[r].hop = new_hop;
            g_rt_table[r].next = new_next;
            g_rt_table[r].itf = new_itf;
            strcpy(g_rt_table[r].itf_name, new_name);
            changed = 1;
        }
    }

    dv_rebuild_fw_table();
    return changed;
}

/* Broadcast DV message on all active interfaces with Split Horizon and Poisoned Reverse */
int dv_advertise_routes(ushort cmd)
{
    int j, r;
    int entry_wire_size = sizeof(in_addr_t) + sizeof(int) + sizeof(int);

    if (g_rt_table_size <= 0)
        return 0;

    for (j = 0; j < g_net_table_size; j++)
    {
        ushort payload_len;
        ushort total_len;
        ushort net_cmd, net_len;
        char* buf;
        char* ptr;

        if (g_rt_table[j].status != RTE_UP || g_rt_table[j].itf == -1)
            continue;

        payload_len = (ushort)(g_rt_table_size * entry_wire_size);
        total_len = (ushort)(2 * sizeof(ushort) + payload_len);
        buf = (char*)calloc(total_len, sizeof(char));
        if (buf == NULL)
            continue;

        ptr = buf;
        net_cmd = htons(cmd);
        net_len = htons(payload_len);
        memcpy(ptr, &net_cmd, sizeof(ushort));
        ptr += sizeof(ushort);
        memcpy(ptr, &net_len, sizeof(ushort));
        ptr += sizeof(ushort);

        for (r = 0; r < g_rt_table_size; r++)
        {
            int adv_hop;
            int net_hop;

            if (cmd == DV_BREAKAGE)
            {
                adv_hop = DV_INFINITY;
            }
            else if (g_rt_table[r].status != RTE_UP || g_rt_table[r].hop >= DV_INFINITY)
            {
                adv_hop = DV_INFINITY;
            }
            else if (g_rt_table[r].next != 0 && g_rt_table[r].itf == g_rt_table[j].itf)
            {
                adv_hop = DV_INFINITY;
            }
            else
            {
                adv_hop = g_rt_table[r].hop;
            }

            net_hop = htonl(adv_hop);
            memcpy(ptr, &(g_rt_table[r].dest), sizeof(in_addr_t));
            ptr += sizeof(in_addr_t);
            memcpy(ptr, &(g_rt_table[r].mask), sizeof(int));
            ptr += sizeof(int);
            memcpy(ptr, &net_hop, sizeof(int));
            ptr += sizeof(int);
        }

        sendmessage(g_rt_table[j].itf, g_local_addrs[j], IP_BCASTADDR, total_len, DATA_DV, buf);
        free(buf);
    }

    return 1;
}

static int dv_send_down_routes_breakage(void)
{
    int j, r;
    int down_count = 0;
    int entry_wire_size = sizeof(in_addr_t) + sizeof(int) + sizeof(int);

    for (r = 0; r < g_rt_table_size; r++)
    {
        if (g_rt_table[r].status == RTE_DOWN || g_rt_table[r].hop >= DV_INFINITY)
            down_count++;
    }

    if (down_count == 0)
        return 0;

    for (j = 0; j < g_net_table_size; j++)
    {
        ushort payload_len = (ushort)(down_count * entry_wire_size);
        ushort total_len = (ushort)(2 * sizeof(ushort) + payload_len);
        ushort net_cmd = htons(DV_BREAKAGE);
        ushort net_len = htons(payload_len);
        int net_hop = htonl(DV_INFINITY);
        char* buf;
        char* ptr;

        if (g_rt_table[j].status != RTE_UP || g_rt_table[j].itf == -1)
            continue;

        buf = (char*)calloc(total_len, sizeof(char));
        if (buf == NULL)
            continue;

        ptr = buf;
        memcpy(ptr, &net_cmd, sizeof(ushort));
        ptr += sizeof(ushort);
        memcpy(ptr, &net_len, sizeof(ushort));
        ptr += sizeof(ushort);

        for (r = 0; r < g_rt_table_size; r++)
        {
            if (g_rt_table[r].status == RTE_DOWN || g_rt_table[r].hop >= DV_INFINITY)
            {
                memcpy(ptr, &(g_rt_table[r].dest), sizeof(in_addr_t));
                ptr += sizeof(in_addr_t);
                memcpy(ptr, &(g_rt_table[r].mask), sizeof(int));
                ptr += sizeof(int);
                memcpy(ptr, &net_hop, sizeof(int));
                ptr += sizeof(int);
            }
        }

        sendmessage(g_rt_table[j].itf, g_local_addrs[j], IP_BCASTADDR, total_len, DATA_DV, buf);
        free(buf);
    }

    return 1;
}

int dv_handle_link_breakage(int broken_sock)
{
    int j, k, n;
    int broken_idx = -1;

    for (j = 0; j < g_net_table_size; j++)
    {
        if (g_rt_table[j].itf == broken_sock)
        {
            broken_idx = j;
            g_rt_table[j].status = RTE_DOWN;
            g_rt_table[j].hop = DV_INFINITY;
            g_rt_table[j].itf = -1;
            break;
        }
    }

    if (broken_idx == -1)
        return 0;

    for (k = 0; k < g_dv_table_size; k++)
    {
        if ((g_dv_table[k].next & g_net_table[broken_idx].mask) == g_net_table[broken_idx].net)
            g_dv_table[k].hop = DV_INFINITY;
    }

    for (n = 0; n < g_neighbors_num; n++)
    {
        if ((g_neighbors[n].addr & g_net_table[broken_idx].mask) == g_net_table[broken_idx].net)
            g_neighbors[n].active = 0;
    }

    dv_recompute_rt_table();

    if (g_configint > 0)
    {
        dv_send_down_routes_breakage();
        dv_advertise_routes(DV_ADVERTISE);
    }

    return 1;
}

int dv_check_timeout(int timeout_sec)
{
    int n, k;
    int any_expired = 0;
    time_t now;

    if (timeout_sec <= 0)
        return 0;

    now = time(NULL);
    for (n = 0; n < g_neighbors_num; n++)
    {
        if (g_neighbors[n].active && (now - g_neighbors[n].last_seen) > timeout_sec)
        {
            g_neighbors[n].active = 0;
            any_expired = 1;
            for (k = 0; k < g_dv_table_size; k++)
            {
                if (g_dv_table[k].next == g_neighbors[n].addr)
                    g_dv_table[k].hop = DV_INFINITY;
            }
        }
    }

    if (any_expired)
    {
        int changed = dv_recompute_rt_table();
        if (changed && g_configint > 0)
            dv_advertise_routes(DV_ADVERTISE);
        return changed;
    }

    return 0;
}

int dv_update_routing_info(char* dat, int dat_len, in_addr_t src)
{
    //update routing table and forwarding table
    ushort net_cmd, net_len;
    ushort cmd, entries_bytes;
    int entry_wire_size = sizeof(in_addr_t) + sizeof(int) + sizeof(int);
    int num_entries, i, changed;
    dv_entry entries[RT_TABLE_SIZE];
    char* ptr;

    if (dat == NULL || dat_len < (int)(2 * sizeof(ushort)))
        return 0;

    if (is_own_ip(src) || find_local_itf_for_neighbor(src) == -1)
        return 0;

    ptr = dat;
    memcpy(&net_cmd, ptr, sizeof(ushort));
    ptr += sizeof(ushort);
    memcpy(&net_len, ptr, sizeof(ushort));
    ptr += sizeof(ushort);

    cmd = ntohs(net_cmd);
    entries_bytes = ntohs(net_len);

    if ((int)(2 * sizeof(ushort) + entries_bytes) > dat_len)
        return 0;

    num_entries = entries_bytes / entry_wire_size;
    if (num_entries > RT_TABLE_SIZE)
        num_entries = RT_TABLE_SIZE;

    for (i = 0; i < num_entries; i++)
    {
        int net_hop;
        memcpy(&(entries[i].dest), ptr, sizeof(in_addr_t));
        ptr += sizeof(in_addr_t);
        memcpy(&(entries[i].mask), ptr, sizeof(int));
        ptr += sizeof(int);
        memcpy(&net_hop, ptr, sizeof(int));
        ptr += sizeof(int);
        entries[i].hop = ntohl(net_hop);
    }

    if (cmd == DV_ADVERTISE)
        touch_neighbor(src);

    dv_update_dv_table(src, entries, num_entries);
    changed = dv_recompute_rt_table();

    if (changed && g_configint > 0)
    {
        if (cmd == DV_BREAKAGE)
            dv_send_down_routes_breakage();
        dv_advertise_routes(DV_ADVERTISE);
    }

    return 1;
}

int dv_forward(IPPkt* ippkt)
{
    //forward the packet to the appropriate next hop router or host
    int i;
    int best_idx = -1;
    uint32_t best_mask = 0;
    in_addr_t next_hop_ip;
    HwAddr dst_hwaddr;
    EthPkt* ethpkt;
    ushort ip_wire_len;
    ushort net_iplen;
    char* ptr;

    if (ippkt == NULL)
        return 0;

    for (i = 0; i < g_fw_table_size; i++)
    {
        if (g_fw_table[i].itf != -1 &&
            (ippkt->dst & g_fw_table[i].mask) == g_fw_table[i].dest)
        {
            uint32_t mask_val = ntohl((uint32_t)g_fw_table[i].mask);
            if (best_idx == -1 || mask_val >= best_mask)
            {
                best_idx = i;
                best_mask = mask_val;
            }
        }
    }

    if (best_idx == -1)
    {
        char dst_str[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &(ippkt->dst), dst_str, sizeof(dst_str));
        printf("dv_forward(): destination %s unreachable, packet discarded\n", dst_str);
        fflush(NULL);
        return 0;
    }

    next_hop_ip = (g_fw_table[best_idx].next == 0) ? ippkt->dst : g_fw_table[best_idx].next;
    if (!arp_ipaddr_to_hwaddr(next_hop_ip, dst_hwaddr))
        return 0;

    ip_wire_len = (ushort)(2 * sizeof(in_addr_t) + sizeof(ushort) + sizeof(u_char) + ippkt->len);
    ethpkt = (EthPkt*)calloc(1, sizeof(EthPkt));
    if (ethpkt == NULL)
        return 0;

    ethpkt->dat = (char*)calloc(ip_wire_len, sizeof(char));
    if (ethpkt->dat == NULL)
    {
        free(ethpkt);
        return 0;
    }

    hwaddrcpy(ethpkt->dst, dst_hwaddr);
    hwaddrcpy(ethpkt->src, g_myhwaddr);
    ethpkt->len = ip_wire_len;

    ptr = ethpkt->dat;
    memcpy(ptr, &(ippkt->dst), sizeof(in_addr_t));
    ptr += sizeof(in_addr_t);
    memcpy(ptr, &(ippkt->src), sizeof(in_addr_t));
    ptr += sizeof(in_addr_t);
    net_iplen = htons(ippkt->len);
    memcpy(ptr, &net_iplen, sizeof(ushort));
    ptr += sizeof(ushort);
    memcpy(ptr, &(ippkt->type), sizeof(u_char));
    ptr += sizeof(u_char);
    memcpy(ptr, ippkt->dat, ippkt->len);

    sendethpkt(g_fw_table[best_idx].itf, ethpkt);
    freeethpkt(ethpkt);

    return 1;
}

int dv_send_from_router(in_addr_t dst, ushort len, u_char type, char* dat)
{
    IPPkt ippkt;
    in_addr_t src_ip = g_local_addrs[0];
    int i, j;

    for (i = 0; i < g_fw_table_size; i++)
    {
        if (g_fw_table[i].itf != -1 && (dst & g_fw_table[i].mask) == g_fw_table[i].dest)
        {
            for (j = 0; j < g_net_table_size; j++)
            {
                if (g_rt_table[j].itf == g_fw_table[i].itf)
                {
                    src_ip = g_local_addrs[j];
                    break;
                }
            }
            break;
        }
    }

    ippkt.dst = dst;
    ippkt.src = src_ip;
    ippkt.len = len;
    ippkt.type = type;
    ippkt.dat = dat;

    return dv_forward(&ippkt);
}

void dv_show_routing_table()
{
    //show routing table
    int i;
    char dest_str[INET_ADDRSTRLEN];
    char mask_str[INET_ADDRSTRLEN];
    char next_str[INET_ADDRSTRLEN];

    printf("========================================================================\n");
    printf("%-16s %-16s %-16s %-5s %-6s %-6s\n",
           "Destination", "Netmask", "Next Hop", "Hop", "Itf", "Status");
    printf("------------------------------------------------------------------------\n");

    for (i = 0; i < g_rt_table_size; i++)
    {
        inet_ntop(AF_INET, &(g_rt_table[i].dest), dest_str, sizeof(dest_str));
        inet_ntop(AF_INET, &(g_rt_table[i].mask), mask_str, sizeof(mask_str));
        inet_ntop(AF_INET, &(g_rt_table[i].next), next_str, sizeof(next_str));
        printf("%-16s %-16s %-16s %-5d %-6s %-6s\n",
               dest_str,
               mask_str,
               next_str,
               g_rt_table[i].hop,
               (g_rt_table[i].status == RTE_UP) ? g_rt_table[i].itf_name : "-",
               (g_rt_table[i].status == RTE_UP) ? "UP" : "DOWN");
    }

    printf("========================================================================\n");
    fflush(NULL);
}

void dv_show_forwarding_table()
{
    //show forwarding table
    int i;
    char dest_str[INET_ADDRSTRLEN];
    char mask_str[INET_ADDRSTRLEN];
    char next_str[INET_ADDRSTRLEN];

    printf("==========================================================\n");
    printf("%-16s %-16s %-16s %-6s\n",
           "Destination", "Netmask", "Next Hop", "Itf");
    printf("----------------------------------------------------------\n");

    for (i = 0; i < g_fw_table_size; i++)
    {
        inet_ntop(AF_INET, &(g_fw_table[i].dest), dest_str, sizeof(dest_str));
        inet_ntop(AF_INET, &(g_fw_table[i].mask), mask_str, sizeof(mask_str));
        inet_ntop(AF_INET, &(g_fw_table[i].next), next_str, sizeof(next_str));
        printf("%-16s %-16s %-16s %-6s\n",
               dest_str,
               mask_str,
               next_str,
               g_fw_table[i].itf_name);
    }

    printf("==========================================================\n");
    fflush(NULL);
}
