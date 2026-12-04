/*-------------------------------------------------------------------*/
#include <stdio.h>
#include <sys/time.h>
#include <string.h>
#include <strings.h>
#include <netinet/in.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include "common.h"
#include "dist-vec.h"

/* my DNS name */
char myname[NAME_SIZE];

/* my MAC address */
HwAddr myhwaddr;

/* my IP addresses in network byte-order */
in_addr_t myipaddrs[ADDR_NUM];
int myipaddrs_num;

/* my subnet mask in network byte-order */
int mynetmasks[ADDR_NUM];
int mynetmasks_num;

/* my configint which is the time interval for DV message advertisement */
int myconfigint;

/* sockets to hubs */
int sds[ADDR_NUM];
int sds_num;
/*--------------------------------------------------------------------*/

void router_cleanup(int sig)
{
    int i;
    (void)sig;

    if (myconfigint > 0)
        dv_advertise_routes(DV_BREAKAGE);

    for (i = 0; i < sds_num; i++)
    {
        if (sds[i] != -1)
        {
            close(sds[i]);
            sds[i] = -1;
        }
    }

    exit(0);
}

void print_menu()
{
    printf("#############################################\n");
    printf("show rt          : show routing table\n");
    printf("show ft          : show forwarding table\n");
    printf("hostname message : send a message to the host\n");
    printf("help             : print the menu\n");
    printf("#############################################\n");
    fflush(NULL);
}

/*--------------------------------------------------------------------*/
/* process packet data */
int processe_data(char* dat, int len, int type, in_addr_t src_addr)
{
    if (type == DATA_CHAT)
    {
        char name[NAME_SIZE];

        /* for us. display contents */
        ipaddrtoname(src_addr, name);
        dat[len] = '\0';

        printf("%s : %s\n", name, dat);
        fflush(NULL);
    }
    else if (type == DATA_DV)
    {
        dv_update_routing_info(dat, len, src_addr);
    }

    return (1);
}

/* process the keyboard input */
int processtext(char* text)
{
    char* destname;
    in_addr_t dst_addrs[ADDR_NUM];
    int dst_num = 0;
    int type;
    int len;

    /* figure out the dest host */
    destname = text;
    text = index(text, ' ');
    if (text == NULL)
    {
        fprintf(stderr, "error: message undecipherable\n");
        return (0);
    }
    *text = '\0';
    text++;

    if (!dns_name_to_ipaddr(destname, dst_addrs, &dst_num))
    {
        fprintf(stderr, "error: unknown destination '%s'\n", destname);
        return (0);
    }

    /* prepare for IP packet header information */
    len = strlen(text);
    type = DATA_CHAT;

    /* send user data through router forwarding logic */
    dv_send_from_router(dst_addrs[0], (ushort)len, (u_char)type, text);

    return (1);
}

/*--------------------------------------------------------------------*/


/*--------------------------------------------------------------------*/
int main(int argc, char* argv[])
{
    in_addr_t raw_ipaddrs[ADDR_NUM];
    int raw_netmasks[ADDR_NUM];
    int raw_num = 0;
    int ret_val;
    int i, k;
    int stdin_open = 1;
    time_t last_adv;

    /* check usage */
    if (argc < 4 || (argc - 3) > ADDR_NUM)
    {
        printf("usage : %s <my-name> <configint> <lan-name-1> [<lan-name-2> ... ]\n", argv[0]);
        exit(1);
    }

    /* print menu */
    print_menu();

    sds_num = 0;
    /* get hooked on to the lans */
    for (i = 0; i < argc - 3; i++)
    {
        if ((sds[i] = hooktolan(argv[3 + i])) == -1)
            exit(1);

        sds_num++;
    }

    /* set station kind */
    set_station_kind(STATION_ROUTER);

    /* set up configint for DV message exchange */
    myconfigint = atoi(argv[2]);

    /* init mac address configuration table */
    if (!init_mac_table(MAC_FILE))
        exit(1);

    /* init IP address configuration table */
    if (!init_ip_table(IP_FILE))
        exit(1);

    /* init default gateway configuration table */
    if (!init_gw_table(GW_FILE))
        exit(1);

    /* note my DNS name */
    strcpy(myname, argv[1]);

    /* note my own MAC address */
    if (!nametohwaddr(argv[1], myhwaddr))
    {
        fprintf(stderr, "error : unable to identify my MAC address\n");
        exit(1);
    }

    /* note my own IP addresses */
    if (!dns_name_to_ipaddr(myname, raw_ipaddrs, &raw_num))
    {
        printf("there is no entry for %s in DNS system\n", myname);
        exit(1);
    }

    /* note my own subnet masks */
    ret_val = get_netmasks_for_addrs(raw_ipaddrs, raw_num, raw_netmasks);

    if (ret_val != raw_num)
    {
        fprintf(stderr, "error : unable to identify all my subnet masks\n");
        exit(1);
    }

    /* align router IP addresses and netmasks with the attached LAN sockets */
    myipaddrs_num = 0;
    mynetmasks_num = 0;
    for (i = 0; i < sds_num; i++)
    {
        in_addr_t lan_ip = 0;
        int lan_mask = 0;
        int matched = 0;

        if (nametoipaddr(argv[3 + i], &lan_ip) && nametonetmask(argv[3 + i], &lan_mask))
        {
            for (k = 0; k < raw_num; k++)
            {
                if ((raw_ipaddrs[k] & raw_netmasks[k]) == (lan_ip & lan_mask))
                {
                    myipaddrs[i] = raw_ipaddrs[k];
                    mynetmasks[i] = raw_netmasks[k];
                    matched = 1;
                    break;
                }
            }
        }

        if (!matched)
        {
            if (i < raw_num)
            {
                myipaddrs[i] = raw_ipaddrs[i];
                mynetmasks[i] = raw_netmasks[i];
            }
            else
            {
                fprintf(stderr, "error : no IP address configured on %s for '%s'\n", myname, argv[3 + i]);
                exit(1);
            }
        }

        myipaddrs_num++;
        mynetmasks_num++;
    }

    /* register my address information with g_myhwaddr and g_myipaddr */
    set_router_addrinfo(myhwaddr, myipaddrs, myipaddrs_num, mynetmasks);

    /* initialize routing and forwarding tables */
    dv_set_configint(myconfigint);
    dv_init_tables(myipaddrs, mynetmasks, myipaddrs_num, sds);

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, router_cleanup);
    signal(SIGTERM, router_cleanup);

    last_adv = time(NULL);
    if (myconfigint > 0)
        dv_advertise_routes(DV_ADVERTISE);

    /* keep moving packets around */
    while (1)
    {
        fd_set readset;
        struct timeval tv;
        struct timeval* tv_ptr = NULL;
        int max_sd = 0;
        int sel_ret;

        /* watch stdin and active sockets */
        FD_ZERO(&readset);
        if (stdin_open)
            FD_SET(0, &readset);

        for (i = 0; i < sds_num; i++)
        {
            if (sds[i] != -1)
            {
                FD_SET(sds[i], &readset);
                if (sds[i] > max_sd)
                    max_sd = sds[i];
            }
        }

        if (myconfigint > 0)
        {
            time_t now = time(NULL);
            time_t elapsed = now - last_adv;
            time_t rem = (elapsed >= myconfigint) ? 0 : (myconfigint - elapsed);
            tv.tv_sec = (rem > 1) ? 1 : rem;
            tv.tv_usec = 0;
            tv_ptr = &tv;
        }

        sel_ret = select(max_sd + 1, &readset, NULL, NULL, tv_ptr);
        if (sel_ret == -1)
        {
            if (errno == EINTR)
                continue;
            perror("select");
            exit(1);
        }

        /* any keyboard input? */
        if (stdin_open && FD_ISSET(0, &readset))
        {
            char bufr[MAXSTRING];
            int len;

            if (fgets(bufr, MAXSTRING, stdin) == NULL)
            {
                stdin_open = 0;
            }
            else
            {
                len = strlen(bufr);
                if (len > 0 && bufr[len - 1] == '\n')
                    bufr[len - 1] = '\0';

                if (bufr[0] != '\0')
                {
                    if (strcasecmp(bufr, "show rt") == 0)
                        dv_show_routing_table();
                    else if (strcasecmp(bufr, "show ft") == 0)
                        dv_show_forwarding_table();
                    else if (strcasecmp(bufr, "help") == 0)
                        print_menu();
                    else
                        processtext(bufr);
                }
            }
        }

        /* something from the hub? */
        for (i = 0; i < sds_num; i++)
        {
            if (sds[i] != -1 && FD_ISSET(sds[i], &readset))
            {
                in_addr_t src_addr;
                int len = 0;
                char* dat = NULL;
                u_char type = 0;

                set_hub_up();

                dat = (char*)recvmessage(sds[i], &src_addr, &len, &type);

                if (dat == NULL && (hub_status() == HUB_DOWN))
                {
                    int broken_sd = sds[i];
                    fprintf(stderr, "error: hub for '%s' is down\n", argv[3 + i]);
                    close(sds[i]);
                    sds[i] = -1;
                    dv_handle_link_breakage(broken_sd);
                }
                else if (dat != NULL)
                {
                    processe_data(dat, len, type, src_addr);
                    free(dat);
                }
            }
        }

        if (myconfigint > 0)
        {
            time_t now = time(NULL);
            if ((now - last_adv) >= myconfigint)
            {
                dv_advertise_routes(DV_ADVERTISE);
                last_adv = now;
            }
            dv_check_timeout(myconfigint * 3);
        }
    }
}

/*--------------------------------------------------------------------*/
