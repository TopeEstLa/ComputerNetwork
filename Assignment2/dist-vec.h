/** File name: dist-vec.h

*/

#ifndef __DIST_VECTOR_H__
#define __DIST_VECTOR_H__

#include <stdio.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include "common.h"

#define RT_TABLE_SIZE 50
//size of routing table

#define DV_TABLE_SIZE 100
//size of distance vector table

#define NET_TABLE_SIZE 10
//size of network address table

#define ITF_NAME_SIZE 20
//size of interface name

#define DV_INFINITY 16
//unreachable hop count metric

/* status of routing table entry */
enum RTE_STATUS
{
    RTE_DOWN = 0,
    RTE_UP = 1
};

/* DV Command for DV Exchange Message */
enum DV_COMMAND
{
    DV_ADVERTISE = 0, //DV Advertisement Message
    DV_BREAKAGE = 1 //DV Link Breakage Message
};

typedef struct _rt_table_entry
{
    in_addr_t dest; //destination IP network address
    int mask; //subnet mask of destination IP network address
    in_addr_t next; //IP address of next-hop router toward destination network
    int hop; //hop count from the router to the destination network
    int itf; //network interface (port) attached toward network
    char itf_name[ITF_NAME_SIZE]; //interface name
    int status; //the status of the entry = {RTE_DOWN, RTE_UP}
} rt_table_entry;

typedef struct _net_table_entry
{
    in_addr_t net; //IP network address
    int mask; //subnet mask of IP network address  
} net_table_entry;

/* forwarding table entry */
typedef struct _fw_table_entry
{
    in_addr_t dest; //destination IP network address
    int mask; //subnet mask of destination IP network address
    in_addr_t next; //IP address of next-hop router toward destination network
    int itf; //corresponding socket
    char itf_name[ITF_NAME_SIZE]; //interface name
} fw_table_entry;

typedef struct _dv_table_entry
{
    in_addr_t dest; //destination IP network address
    int mask; //subnet mask of destination IP network address
    in_addr_t next; //IP address of a router adjacent to the router towards destination network
    int hop; //hop count from the router to the destination network
} dv_table_entry;


typedef struct _dv_entry
{
    in_addr_t dest; //destination IP network address
    int mask; //net mask of destination IP network address
    int hop; //hop count from the router to the destination network
} dv_entry;


int dv_init_tables(in_addr_t* addr, int* mask, int addr_num, int* sock);
//initialize g_rt_table with the router's network information

int dv_remove_dv_table(); //remove g_dv_table

int dv_update_dv_table(in_addr_t neighbor, dv_entry* dv, int dv_entry_num);
//update g_dv_table with dv entries sent by neighbor

int dv_update_routing_info(char* dat, int dat_len, in_addr_t src); //update routing table and forwarding table

int dv_forward(IPPkt* ippkt); //forward the packet to the appropriate next hop router or host

void dv_show_routing_table(); //show routing table

void dv_show_forwarding_table(); //show forwarding table

void dv_set_configint(int configint); //set DV advertisement interval

int dv_advertise_routes(ushort cmd); //broadcast DV routing message on active interfaces

int dv_handle_link_breakage(int broken_sock); //update tables and advertise link breakage when a hub goes down

int dv_check_timeout(int timeout_sec); //expire routes learned from silent neighbor routers

int dv_send_from_router(in_addr_t dst, ushort len, u_char type, char* dat);
//send an application packet originated by the router

#endif
