/*
 * pppctl - configure PPP interfaces over the Astia netlink socket.
 *
 * The PPP kernel module registers ASTIA_NL_PPP_* message types; this tool
 * sends them and prints the replies.
 */
#include <astia/api/netlink.h>
#include <astia/api/ppp.h>
#include <astia/utils/args.h>
#include <astia/utils/help.h>

#include <sys/socket.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char synopsis[] = "COMMAND [ARGS]";

static const char details[] = "Commands:\n"
                              "  up TTY [local=ADDR] [peer=ADDR] [default] [passive]\n"
                              "    start a PPP session on the TTY device node\n"
                              "  down [IFNAME]\n"
                              "    stop the running session\n"
                              "  status [IFNAME]\n"
                              "    show the session phase and negotiated addresses";

static int parse_address(const char* text, uint32_t* out) {
    unsigned parts[4] = {0, 0, 0, 0};
    char     tail     = 0;

    if (sscanf(text, "%u.%u.%u.%u%c", &parts[0], &parts[1], &parts[2], &parts[3],
               &tail) != 4) {
        return -1;
    }

    unsigned char bytes[4];

    for (int index = 0; index < 4; ++index) {
        if (parts[index] > 255) {
            return -1;
        }

        bytes[index] = (unsigned char) parts[index];
    }

    memcpy(out, bytes, sizeof bytes);

    return 0;
}

static void print_address(uint32_t value) {
    unsigned char bytes[4];

    memcpy(bytes, &value, sizeof bytes);

    printf("%u.%u.%u.%u", bytes[0], bytes[1], bytes[2], bytes[3]);
}

static int open_socket(void) {
    int fd = socket(AF_NETLINK, SOCK_DGRAM, 0);

    if (fd < 0) {
        return -1;
    }

    struct astia_sockaddr_nl address;

    memset(&address, 0, sizeof address);

    address.nl_family = AF_NETLINK;

    if (bind(fd, (struct sockaddr*) &address, sizeof address) < 0) {
        close(fd);

        return -1;
    }

    return fd;
}

static int send_message(int fd, uint16_t type, const void* body, uint32_t length,
                        uint32_t seq) {
    static unsigned char buffer[sizeof(astia_nlmsghdr) + 64];

    astia_nlmsghdr* header = (astia_nlmsghdr*) buffer;

    if (length > sizeof buffer - sizeof *header) {
        errno = E2BIG;

        return -1;
    }

    header->length = sizeof *header + length;
    header->type   = type;
    header->flags  = 0;
    header->seq    = seq;
    header->pid    = 0;

    if (length != 0) {
        memcpy(buffer + sizeof *header, body, length);
    }

    struct astia_sockaddr_nl address;

    memset(&address, 0, sizeof address);

    address.nl_family = AF_NETLINK;

    if (sendto(fd, buffer, header->length, 0, (struct sockaddr*) &address,
               sizeof address) < 0) {
        return -1;
    }

    return 0;
}

static long receive_message(int fd, unsigned char* buffer, unsigned long capacity) {
    return recvfrom(fd, buffer, capacity, 0, 0, 0);
}

static int send_request(int fd, uint16_t type, const void* body, uint32_t length) {
    if (send_message(fd, type, body, length, 1) < 0) {
        return -1;
    }

    unsigned char reply[256];

    const long received = receive_message(fd, reply, sizeof reply);

    if (received < (long) sizeof(astia_nlmsghdr)) {
        errno = EIO;

        return -1;
    }

    const astia_nlmsghdr* header = (const astia_nlmsghdr*) reply;

    if (header->type == ASTIA_NLMSG_ERROR &&
        received >= (long) (sizeof *header + sizeof(astia_nlmsgerr))) {
        astia_nlmsgerr error;

        memcpy(&error, reply + sizeof *header, sizeof error);

        if (error.error != 0) {
            errno = -error.error;

            return -1;
        }
    }

    return 0;
}

static int dump_status(int fd, const char* ifname) {
    if (send_message(fd, ASTIA_NL_PPP_GET, 0, 0, 1) < 0) {
        return -1;
    }

    int rows = 0;

    while (1) {
        unsigned char reply[512];

        const long received = receive_message(fd, reply, sizeof reply);

        if (received < (long) sizeof(astia_nlmsghdr)) {
            errno = EIO;

            return -1;
        }

        const astia_nlmsghdr* header = (const astia_nlmsghdr*) reply;

        if (header->type == ASTIA_NLMSG_DONE) {
            break;
        }

        if (header->type == ASTIA_NLMSG_ERROR) {
            astia_nlmsgerr error;

            memcpy(&error, reply + sizeof *header, sizeof error);

            if (error.error != 0) {
                errno = -error.error;

                return -1;
            }

            break;
        }

        astia_ppp_status row;

        if (received < (long) (sizeof *header + sizeof row)) {
            continue;
        }

        memcpy(&row, reply + sizeof *header, sizeof row);

        if (ifname != 0 && ifname[0] != '\0' && strcmp(ifname, row.ifname) != 0) {
            continue;
        }

        ++rows;

        static const char* const states[] = {"down", "lcp", "ipcp", "opened", "failed"};

        const char* state = row.state < 5 ? states[row.state] : "unknown";

        printf("%s: tty=%s state=%s", row.ifname, row.tty, state);

        if (row.local_address != 0) {
            printf(" local=");
            print_address(row.local_address);
        }

        if (row.peer_address != 0) {
            printf(" peer=");
            print_address(row.peer_address);
        }

        if (row.primary_dns != 0) {
            printf(" dns=");
            print_address(row.primary_dns);

            if (row.secondary_dns != 0) {
                printf(",");
                print_address(row.secondary_dns);
            }
        }

        printf("\n");
    }

    if (rows == 0) {
        printf("no ppp interface%s\n", ifname != 0 ? "" : "s");
    }

    return 0;
}

static int command_up(int fd, cu_args* args) {
    astia_ppp_up request;

    memset(&request, 0, sizeof request);

    const char* tty = cu_args_next(args);

    if (tty == 0)
        return cu_usage("pppctl", "up TTY [local=ADDR] [peer=ADDR] [default] [passive]");

    snprintf(request.tty, sizeof request.tty, "%s", tty);

    for (const char* argument = cu_args_next(args); argument != 0;
         argument             = cu_args_next(args)) {
        if (strcmp(argument, "default") == 0) {
            request.flags |= ASTIA_PPP_FLAG_DEFAULT_ROUTE;
        }
        else if (strcmp(argument, "passive") == 0) {
            request.flags |= ASTIA_PPP_FLAG_PASSIVE;
        }
        else if (strncmp(argument, "local=", 6) == 0) {
            if (parse_address(argument + 6, &request.local_address) < 0) {
                fprintf(stderr, "pppctl: bad address '%s'\n", argument + 6);

                return 1;
            }
        }
        else if (strncmp(argument, "peer=", 5) == 0) {
            if (parse_address(argument + 5, &request.peer_address) < 0) {
                fprintf(stderr, "pppctl: bad address '%s'\n", argument + 5);

                return 1;
            }
        }
        else {
            fprintf(stderr, "pppctl: unknown argument '%s'\n", argument);

            return 1;
        }
    }

    if (send_request(fd, ASTIA_NL_PPP_UP, &request, sizeof request) < 0) {
        perror("pppctl: up");

        return 1;
    }

    return 0;
}

static int command_down(int fd, cu_args* args) {
    astia_ppp_down request;

    memset(&request, 0, sizeof request);

    const char* ifname = cu_args_next(args);

    if (ifname != 0)
        snprintf(request.ifname, sizeof request.ifname, "%s", ifname);

    if (send_request(fd, ASTIA_NL_PPP_DOWN, &request, sizeof request) < 0) {
        perror("pppctl: down");

        return 1;
    }

    return 0;
}

int main(int argc, char** argv) {
    cu_args args;

    cu_args_init(&args, argc, argv);

    const char* command = cu_args_next(&args);

    if (command == 0)
        return cu_usage("pppctl", synopsis);

    if (cu_is_help(command))
        return cu_help("pppctl", synopsis, details);

    if (cu_is_version(command))
        return cu_version("pppctl", "Astia network utilities", "0.1");

    const int fd = open_socket();

    if (fd < 0) {
        perror("pppctl: socket");

        return 1;
    }

    int result;

    if (strcmp(command, "up") == 0)
        result = command_up(fd, &args);
    else if (strcmp(command, "down") == 0)
        result = command_down(fd, &args);
    else if (strcmp(command, "status") == 0)
        result = dump_status(fd, cu_args_next(&args)) == 0 ? 0 : 1;
    else {
        cu_try_help("pppctl");
        result = cu_usage("pppctl", synopsis);
    }

    close(fd);

    return result;
}
