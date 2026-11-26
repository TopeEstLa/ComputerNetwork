/** File name: dist-vec.c

*/

#include "dist-vec.h"

net_table_entry* g_net_table; //Network address table in which a router has subnet addresses
int g_net_table_size; //size of g_net_table

fw_table_entry* g_fw_table; //Forwarding table which is used for forwarding packets
int g_fw_table_size; //size of g_fw_table

rt_table_entry* g_rt_table; //Routing table
int g_rt_table_size; //size of g_rt_table

dv_table_entry* g_dv_table; //Distance Vector table
int g_dv_table_size; //size of g_dv_table


int dv_init_tables(in_addr_t* addr, int* mask, int addr_num, int* sock)
{ //initialize g_rt_table with the router's network information
  char itf_prefix[4] = "eth"; //prefix of interface name
  in_addr_t net_addr; //network address
  char buf[10]; //buffer for interface serial number
  int i;

  g_dv_table = (dv_table_entry*) calloc(DV_TABLE_SIZE, sizeof(dv_table_entry));
  if(g_dv_table == NULL)
  {
    perror("rt_table cannot be allocated memory");
    exit(1);
  }
  
  g_dv_table_size = 0;
  g_net_table_size = 0;
  g_fw_table_size = 0;

  for(i = 0; i < addr_num; i++)
  {
    net_addr = addr[i] & mask[i]; //get network address through netmasking

    /* add a new dv table entry to g_rt_table */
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

    /* add a new subnet address to g_net_table */
    g_net_table[i].net = net_addr;
    g_net_table[i].mask = mask[i];
    g_net_table_size++;

    /* add a new port information to g_fw_table */
    g_fw_table[i].dest = net_addr;
    g_fw_table[i].mask = mask[i];
    g_fw_table[i].next = 0;
    g_fw_table[i].itf = sock[i];
    strcpy(g_fw_table[i].itf_name, g_rt_table[i].itf_name);
  }

  return 0;
}

int dv_create_dv_table()
{ //initialize g_dv_table with the router's network information

  g_dv_table = (dv_table_entry*) calloc(DV_TABLE_SIZE, sizeof(dv_table_entry));
  if(g_dv_table == NULL)
  {
    perror("dv_table cannot be allocated memory");
    exit(1);
  }
  
  g_dv_table_size = 0;

  return 0;
}

int dv_remove_dv_table()
{ //remove g_dv_table

  free(g_dv_table);
  g_dv_table = 0;

  g_dv_table_size = 0;

  return 0;
}

int dv_update_dv_table(in_addr_t neighbor, dv_entry* dv, int dv_entry_num)
{ //update g_dv_table with dv entries sent by neighbor
  in_addr_t net_addr; //network address
  int flag1 = 0; //flag to see if neighbor's network address is the same network
                 //as the network address of the incoming interface of the router

  int flag2 = 0; //flag to see if the new dv_entry exists in g_dv_table
  int i, j, k; //loop index

  for(i = 0; i < dv_entry_num; i++) //for-1
  {
      for(j = 0; j < g_net_table_size; j++) //for-2
      {
        net_addr = neighbor & g_net_table[j].mask;
        if(net_addr == g_net_table[j].net)
	{
          flag1 = 1;
	  break;
	}
      } //end of for-2

      if(flag1 == 1)
      {
	flag1 = 0;
	continue;
      }

      for(k = 0; k < g_dv_table_size; k++) //for-3
      {
	if((dv[i].dest == g_dv_table[k].dest) && (neighbor != g_dv_table[k].next))
	{
          if((dv[i].hop + 1) < g_dv_table[k].hop)
	  {
            g_dv_table[k].next = neighbor;
            g_dv_table[k].hop = dv[i].hop + 1;
            flag2 = 1;
	    break;
	  }
	}    
      } //end of for-3

      if(flag2 == 0) //there is not the new dv_entry dv[i] in g_dv_table
      {
        g_dv_table[g_dv_table_size].dest = dv[i].dest;
        g_dv_table[g_dv_table_size].mask = dv[i].mask;
        g_dv_table[g_dv_table_size].next = neighbor;
        g_dv_table[g_dv_table_size].hop = dv[i].hop + 1;
        g_dv_table_size++;
      }
      
  } //end of for-1 

}

/** FILL IN YOUR CODE */
int dv_update_routing_info(char* dat, int dat_len, in_addr_t src)
{ //update routing table and forwarding table

  return 1;
} 

int dv_forward(IPPkt* ippkt)
{ //forward the packet to the appropriate next hop router or host
 
  return 1;
}

void dv_show_routing_table()
{ //show routing table

}

void dv_show_forwarding_table()
{ //show forwarding table

}
