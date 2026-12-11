/* connect.c — the connection made: all of it __far (run in mapped
 * overlays from SFTP.OV1, with the library's code used only here), so the
 * program fits bank 0 */
#include "sftp.h"

#ifndef PC_IP
#define PC_IP "192.168.1.96"
#endif

static char host[48], user[32], pass[64], kfile[20];
static ssh_key_t ukey;

static __far void ask(const char *prompt, char *to, unsigned char size) {
    printf("%s", prompt);
    if (!gets_s(to, size)) to[0] = 0;
}

/* a password, not shown */
static __far void ask_secret(const char *prompt, char *to, unsigned char size) {
    unsigned char k, i = 0;
    printf("%s", prompt);
    while ((k = key()) != CH_RETURN) {
        if (k == CH_DELETE) {
            if (i) i--;
        } else if (i < size - 1 && (k >= 0x20 && k < 0x80 || k >= 0xC1 && k <= 0xDA))
            to[i++] = (char)k;
    }
    to[i] = 0;
    putchar('\n');
}

/* the host key: its SHA-256, then KNOWN_HOSTS (#914); 1 to go on */
static __far unsigned char trusted(unsigned int port) {
    unsigned char fp[32], i, k;
    signed int r;
    ssh_fingerprint(&ssh, fp);
    printf("\nhost key sha256:\n");
    for (i = 0; i < 32; i++) printf("%02x", fp[i]);
    putchar('\n');
    r = ssh_known_host(&ssh, "known_hosts", 8, host, port);
    if (r == SSH_HOST_KNOWN) {
        printf("(a known host)\n");
        return 1;
    }
    if (r == SSH_HOST_CHANGED) {
        printf("\nTHE HOST KEY HAS CHANGED: someone may be answering in the\n"
               "host's place. Not logging in (KNOWN_HOSTS has the old key).\n");
        return 0;
    }
    printf(r < 0 ? "(KNOWN_HOSTS not read: a drive error)\n" : "a new host: ");
    printf("keep its key in KNOWN_HOSTS (y/n)? ");
    while ((k = key()) != 'y' && k != 'n')
        ;
    putchar(k);
    putchar('\n');
    if (k == 'n') return 0;
    if (ssh_known_host_add(&ssh, "known_hosts", 8, host, port)) printf("(not saved: a drive error)\n");
    return 1;
}

/* SFTP through the shell (see sftp.c's top): the terminal raw, sftp-server
 * run in its place; sftp.c waits for the marker */
static __far unsigned char start_sftp(void) {
    static const char cmd[] =
        a"exec /bin/sh -c 'stty raw -echo -iexten; printf \"\\001SFTP\\001\"; "
        a"for p in /usr/lib/openssh/sftp-server /usr/libexec/openssh/sftp-server /usr/lib/ssh/sftp-server "
        a"/usr/libexec/sftp-server /usr/lib/sftp-server; do [ -x $p ] && exec $p; done; "
        a"printf \"\\002NOSFTP\\002\"'\r";
    if (ssh_shell(&ssh, "dumb", 80, 25)) return 0;
    return ssh_send(&ssh, cmd, sizeof cmd - 1) == (signed int)(sizeof cmd - 1);
}

static __far unsigned char connect_to(unsigned int port) {
    struct hostent *h;
    struct sockaddr_in a;
    signed int r = -1;
    printf("dhcp...");
    if (net_init() || net_dhcp()) {
        printf(" no network (errno %d)\n", errno);
        return 0;
    }
    h = gethostbyname(host);
    if (!h) {
        printf(" %s: unknown host (errno %d)\n", host, errno);
        return 0;
    }
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    memcpy(&a.sin_addr.s_addr, h->h_addr_list[0], 4);
    printf(" connecting...");
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0 || connect(sock, (struct sockaddr *)&a, sizeof a)) {
        printf(" failed (errno %d)\n", errno);
        return 0;
    }
    printf(" ssh...");
    if (ssh_connect(&ssh, sock)) {
        printf(" failed (errno %d)\n", errno);
        return 0;
    }
#ifdef DEMO
    printf("\n(demo: the host key not checked)\n");
#else
    if (!trusted(port)) return 0;
#endif
    if (kfile[0]) {
        printf("key login...");
        r = ssh_auth_publickey(&ssh, user, &ukey);
        memset(&ukey, 0, sizeof ukey);
        printf(r ? " refused\n" : " ok\n");
    }
    if (r) {
#ifdef DEMO
        strcpy(pass, "Secret1");
#else
        ask_secret("password: ", pass, sizeof pass);
#endif
        r = ssh_auth_password(&ssh, user, pass);
        memset(pass, 0, sizeof pass);
    }
    if (r) {
        printf("login failed (errno %d)\n", errno);
        return 0;
    }
    printf("sftp...");
    if (!start_sftp()) {
        printf(" not started\n");
        return 0;
    }
    return 1;
}

__far unsigned char sftp_open(int argc, char **argv) {
    unsigned int port = 22;
    char *p;

    putchar(14);                        /* upper and lower case */
    printf("sftp\n\n");
#ifdef DEMO
    /* no keyboard: the PC's container (examples/c/sshterm's Dockerfile) */
    strcpy(host, PC_IP);
    strcpy(user, "tester");
    if (connect_to(2222)) return 1;
    if (sock >= 0) {
        ssh_close(&ssh);
        closesocket(sock);
    }
    return 0;
#endif
    if (argc > 1 && argv[1][0]) {       /* user@host[:port] */
        p = strchr(argv[1], '@');
        if (p) {
            *p++ = 0;
            strncpy(user, argv[1], sizeof user - 1);
        } else p = argv[1];
        strncpy(host, p, sizeof host - 1);
    }
    if (!host[0]) ask("host[:port]: ", host, sizeof host);
    if (!user[0]) ask("user: ", user, sizeof user);
    if ((p = strchr(host, ':')) != 0) {
        *p++ = 0;
        port = (unsigned int)atoi(p);
    }
    ask("private key file on drive 8 (return: a password): ", kfile, sizeof kfile);
    if (kfile[0] && ssh_key_load(&ukey, 0, 0, kfile, 8)) {
        printf("the key not read (errno %d): a password then\n", errno);
        kfile[0] = 0;
    }
    if (connect_to(port)) return 1;
    if (sock >= 0) {
        ssh_close(&ssh);
        closesocket(sock);
    }
    return 0;
}
