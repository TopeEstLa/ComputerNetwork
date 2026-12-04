# Assignment 2 

## Details of the implementation

### router.c

- **Router initialization**:

  Reads the router name, DV advertisement interval, and attached LAN names from the command line. It connects to every LAN through `hooktolan()`, initializes the MAC, IP, and gateway configuration tables, matches each LAN interface to an IP address and subnet mask, and registers the router address information.

- **Router event loop**:

  Uses `select()` to monitor standard input and all active hub sockets. Router commands (`show rt`, `show ft`, `help`, and `<hostname> <message>`) are processed from the terminal, while IP and DV packets received from hubs are passed to `processe_data()`.

- **Router-originated messages**:

  Parses `hostname message`, resolves the destination name to an IP address, and sends the message through `dv_send_from_router()` so that normal router forwarding logic is used.

- **Hub/link failure handling**:

  When a hub becomes unavailable, `router.c` closes the corresponding socket and calls `dv_handle_link_breakage()`. On `SIGINT` or `SIGTERM`, `router_cleanup()` broadcasts unreachable-route information and closes all active sockets.

### dist-vec.c / dist-vec.h

- **Routing and forwarding tables**:

  `dv_init_tables()` initializes directly connected subnet entries in the routing table and distance-vector table. The forwarding table is rebuilt from valid routing-table entries.

- **Distance-vector exchange**:

  `dv_update_dv_table()` records distance-vector entries received from a neighbor with the neighbor address and hop count. `dv_recompute_rt_table()` applies Bellman-Ford relaxation, selects minimum-hop routes, updates route status, and rebuilds the forwarding table.

- **DV advertisements**:

  `dv_advertise_routes(DV_ADVERTISE)` broadcasts routing entries to all active interfaces using network-byte-order packet structures. It uses split horizon with poisoned reverse and treats an unreachable route as a metric of `DV_INFINITY` (`16`).

- **Packet forwarding**:

  `dv_forward()` performs longest-prefix matching on the forwarding table. Packets destined for directly attached hosts are sent to the destination MAC address, while remote packets are sent to the appropriate next-hop router MAC address. Packets with no usable route are discarded.

- **Routing-table display**:

  `dv_show_routing_table()` and `dv_show_forwarding_table()` display destination subnet, next hop, hop count, interface, and route status in a readable format.

- **Loop and timeout handling**:

  `dv_check_timeout()` expires routes learned from silent neighbors after `3 * configint` seconds. Route changes trigger triggered updates so that new or deleted routes propagate quickly.

## 2. Compile and Run

```bash
make clean && make
```

```bash
./hub <lan-name>
./router <router-name> <configint> <lan-name-1> [<lan-name-2> ...]
./host <host-name> <lan-name> <default-gateway>
```

Example multiple-router test:

```bash
./hub lan1
./hub lan2
./hub lan5
./router router1 30 lan1 lan2 lan5
./host mercury lan1 router1
./host atto lan2 router2
```

Commands (may change depending on the program):

- `show rt`: display the routing table
- `show ft`: display the forwarding table
- `<hostname> <message>`: send a chat packet to a host
- `help`: print the command menu

Press `Ctrl-C` to stop a process cleanly.

## 4. Fixes apply on the given template code

The following fixes were required for clean compilation on modern 64-bit Linux/GCC systems:

- Removed the obsolete `-lnsl` linker option from `Makefile`.
- Added standard C headers and utility prototypes to `common.h` to prevent pointer truncation in `recvmessage()`.
- Fixed `hub.c` disconnect handling and `main()` return type.
- Updated `recvmessage()` to use `int*` for packet length and return a null-terminated payload buffer.
- Added IP broadcast handling for distance-vector advertisements.
- Prevented Ethernet/IP frame lengths from being modified in place during hub forwarding and multi-port broadcast.
- Corrected router forwarding so local packets are delivered locally and remote unicast packets use `dv_forward()`.
