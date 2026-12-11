/* sftp.c — an SFTP client on the MEGA65: files to and from an SSH server
 *
 *     RUN "SFTP" : REM USER@HOST[:PORT]
 *
 * (or RUN "SFTP" alone: it asks). It starts the network (DHCP), connects,
 * shows the server's host key (its SHA-256 in hex) and checks it against
 * KNOWN_HOSTS on drive 8 as sshterm does, logs in with a private key from
 * drive 8 (sshkeygen's id_ed25519, or ssh-keygen -t ed25519's without a
 * passphrase) or a password, and talks SFTP version 3 (what OpenSSH's
 * sftp-server speaks) with these commands:
 *
 *   ls [path]              the remote directory, as ls -l
 *   cd [path]  pwd         the remote directory (cd alone: home)
 *   get remote [local]     a file from the server to the drive
 *   put local [remote]     a file from the drive to the server
 *   rm path  mkdir path  rmdir path  rename old new
 *   lls  lcd [8-11]        the drive's directory, the drive used
 *   help  quit
 *
 * Names: what you type is sent as ASCII with <ssh.h>'s rule (unshifted
 * letters small, shifted capitals); a name with spaces goes in quotes.
 * get saves "name.prg" as the PRG file NAME and anything else as a SEQ file
 * of its whole name (16 characters at most), replacing one there; put sends
 * a PRG file as "name.prg" and a SEQ, USR file as "name". The bytes go as
 * they are, so a .prg from a PC loads after get, and a PRG from the disk
 * runs in xemu after put (its first two bytes the load address).
 *
 * The SFTP subsystem: <ssh.h> opens a shell only (a session channel with
 * a pseudo-terminal), so sftp asks the shell to put the terminal into raw
 * mode (stty raw -echo: every byte through as it is) and run sftp-server in
 * its place; the first bytes after a marker are SFTP's. When <ssh.h> can
 * ask for the "sftp" subsystem itself (M65Compiler #1126, v2.0) this
 * goes; #1127 keeps stderr out of the data.
 */
#include "sftp.h"

/* Fitting bank 0: the CPU's own stack (page 1) and not a 4 KB one at the
 * top; both network frames at $1600 (memory BASIC 65 leaves to programs),
 * 1150 bytes each: TCP segments of 1096. The connecting is __far (connect.c),
 * and this file's code, which never runs while an overlay is mapped, may go
 * under the window ln45 maps them in. */
#pragma cc45 no_stack16
NET_FRAME_SIZE(1150);
/* SSH's connection, DNS's lookup, the demo's reports; rings of 8 KB (TCP's
 * window is the receive ring's room: a faster transfer) */
NET_SOCKETS(3, 8192);

static char line[82];
static char *arg[4];
static unsigned char nargs;

#ifdef DEMO
static char want[16];                   /* ls: the name looked for (ASCII), */
static unsigned char seen;              /*   found */
#endif

/* ---- the commands ------------------------------------------------------------- */

static void cmd_ls(void) {
    unsigned char t, stop = 0;
    unsigned long n;
    static char name[64];
    resolve(path, nargs > 1 ? arg[1] : "");
    out_begin(FX_OPENDIR);
    out_str(path);
    if (!out_send(0) || !get_handle("ls")) return;
    shown = 0;
    for (;;) {
        out_begin(FX_READDIR);
        out_handle();
        if (!out_send(0)) return;
        t = in_begin();
        if (t != FX_NAME) {
            n = (unsigned long)status(t);
            if (n != FX_EOF) report("ls", (signed long)n);
            break;
        }
        for (n = in_u32(); n && !dead; n--) {
            in_str(name, sizeof name);
            in_str(text, sizeof text);
            in_attrs();
#ifdef DEMO
            if (!strcmp(name, want)) seen = 1;
#endif
            if (stop || !strcmp(name, ".") || !strcmp(name, "..")) continue;
            aputs(text[0] ? text : name);
            stop = row();
        }
        in_end();
    }
    close_handle();
}

static void cmd_cd(void) {
    unsigned char t;
    resolve(path, nargs > 1 ? arg[1] : ".");   /* (".": home, where the server started) */
    if (nargs < 2) strcpy(path, ".");
    if (!realpath_of(path, path2, "cd")) return;
    out_begin(FX_STAT);
    out_str(path2);
    if (!out_send(0)) return;
    t = in_begin();
    if (t != FX_ATTRS) {
        report("cd", status(t));
        return;
    }
    in_attrs();
    in_end();
    if ((a_perm & 0xF000) != 0x4000) {
        printf("cd: not a directory\n");
        return;
    }
    strcpy(cwd, path2);
}

#ifdef DEMO
/* The demo uses no drive: put reads DEMO_SIZE bytes of a pattern, get
 * checks what comes against it (dbad, dpos: its length) */
#define DEMO_SIZE 40000UL
static unsigned long dpos;
static unsigned char dbad;
static signed int derr;
static unsigned char pattern(unsigned long i) {
    return (unsigned char)((unsigned int)i * 7 + (unsigned char)(i >> 8));
}
static fd_t open_local(const char *name, char type, unsigned char write, unsigned char quiet) {
    (void)name, (void)type, (void)write, (void)quiet;
    dpos = 0;
    dbad = 0;
    return 1;
}
static signed int lread(fd_t fd, unsigned char *p, unsigned int n) {
    unsigned int i;
    (void)fd;
    if (n > DEMO_SIZE - dpos) n = (unsigned int)(DEMO_SIZE - dpos);
    for (i = 0; i < n; i++) p[i] = pattern(dpos++);
    return (signed int)n;
}
static signed int lwrite(fd_t fd, const unsigned char *p, unsigned int n) {
    unsigned int i;
    (void)fd;
    for (i = 0; i < n; i++)
        if (p[i] != pattern(dpos++)) dbad = 1;
    return (signed int)n;
}
#define lclose(fd) ((void)0)
#else
/* the drive's file opened: "@0:name,t,w" or "0:name,t,r"; its fd, or -1
 * with the drive's error shown (quiet: not, the error in derr) */
static signed int derr;
static fd_t open_local(const char *name, char type, unsigned char write, unsigned char quiet) {
    static char dos[32];
    fd_t fd;
    signed int st;
    strcpy(dos, write ? "@0:" : "0:");
    strcat(dos, name);
    strcat(dos, type == 'p' ? ",p" : type == 'u' ? ",u" : ",s");
    strcat(dos, write ? ",w" : ",r");
    fd = cbm_open_ext(drive, dos, CBM_T_SEQ, 0xFF);
    st = fd < 0 ? -1 : cbm_drive_status(drive);
    if (st < 0 || st >= 20) {
        if (fd >= 0) cbm_close(fd);
        derr = st;
        if (!quiet) printf("drive %u: error %d\n", drive, st);
        return -1;
    }
    return fd;
}

#define lread cbm_read
#define lwrite cbm_write
#define lclose cbm_close
#endif

/* the bytes so far, the cursor back to the row's start (16 columns) */
static void progress(unsigned long n) {
    printf("%10lu bytes", n);
    back(16);
}

static void cmd_get(void) {
    static char local[17];
    unsigned char t, type = 's', i, bad = 0;
    unsigned long off = 0, n;
    unsigned int k;
    const char *b;
    fd_t fd;
    signed int w;
    if (nargs < 2) {
        printf("get remote [local]\n");
        return;
    }
    resolve(path, arg[1]);
    b = base(path);
    n = strlen(b);
    if (n > 4 && b[n - 4] == '.' && (b[n - 3] | 0x20) == 'p' && (b[n - 2] | 0x20) == 'r' && (b[n - 1] | 0x20) == 'g') {
        type = 'p';
        n -= 4;
    }
    if (nargs > 2) {
        strncpy(local, arg[2], 16);
        local[16] = 0;
    } else {
        for (i = 0; i < n && i < 16; i++) local[i] = to_pet(b[i]);
        local[i] = 0;
    }
    if (!local[0]) {
        printf("get: no name for the file\n");
        return;
    }
    out_begin(FX_OPEN);
    out_str(path);
    out_u32(FXF_READ);
    out_u32(0);                         /* (no attributes) */
    if (!out_send(0) || !get_handle("get")) return;
    fd = open_local(local, (char)type, 1, 0);
    if (fd < 0) {
        close_handle();
        return;
    }
    for (;;) {
        out_begin(FX_READ);
        out_handle();
        out_u32(0);
        out_u32(off);
        out_u32(READ_SIZE);
        if (!out_send(0)) break;
        t = in_begin();
        if (t != FX_DATA) {
            n = (unsigned long)status(t);
            if (n != FX_EOF) report("get", (signed long)n);
            break;
        }
        for (n = in_u32(); n && !dead; n -= k) {
            k = n < sizeof dbuf ? (unsigned int)n : sizeof dbuf;
            in_read(dbuf, k);
            if (!bad) {                 /* (after a drive error the rest is read and dropped) */
                w = lwrite(fd, dbuf, k);
                if (w != (signed int)k) bad = 1;
                else off += k;
            }
        }
        in_end();
        if (dead || bad) break;
        progress(off);
    }
    lclose(fd);
    if (dead) {
        lost();
        return;
    }
    close_handle();
    if (bad) {
        printf("drive %u: write failed (%d)\n", drive, cbm_drive_status(drive));
        return;
    }
    printf("%10lu bytes to %s (%s)\n", off, local, type == 'p' ? "prg" : "seq");
}

static void cmd_put(void) {
    char type;
    unsigned long off = 0;
    unsigned char ahead = 0, bad = 0;
    signed int n;
    signed long r;
    fd_t fd;
    if (nargs < 2) {
        printf("put local [remote]\n");
        return;
    }
    /* its type: PRG, SEQ or USR (64: FILE TYPE MISMATCH for the others) */
    type = 'p';
    while ((fd = open_local(arg[1], type, 0, 1)) < 0 && derr == 64 && type != 'u') type = type == 'p' ? 's' : 'u';
    if (fd < 0) {
        printf("put: %s: drive %u error %d\n", arg[1], drive, derr);
        return;
    }
    if (nargs > 2) resolve(path, arg[2]);
    else {
        resolve(path, arg[1]);
        if (type == 'p') strcat(path, ".prg");
    }
    out_begin(FX_OPEN);
    out_str(path);
    out_u32(FXF_WRITE | FXF_CREAT | FXF_TRUNC);
    out_u32(0);
    if (!out_send(0) || !get_handle("put")) {
        lclose(fd);
        return;
    }
    for (;;) {
        n = lread(fd, dbuf, sizeof dbuf);
        if (n <= 0) break;
        out_begin(FX_WRITE);
        out_handle();
        out_u32(0);
        out_u32(off);
        out_u32((unsigned long)n);
        if (!out_send((unsigned int)n) || ssh_send(&ssh, dbuf, (unsigned int)n) != n) {
            dead = 1;
            break;
        }
        off += (unsigned int)n;
        if (++ahead == WRITES_AHEAD) {  /* the oldest WRITE's answer */
            ahead--;
            r = status(in_begin());
            if (r != FX_OK) {
                report("put", r);
                bad = 1;
                break;
            }
            progress(off);
        }
    }
    lclose(fd);
    while (ahead-- && !dead) {
        r = status(in_begin());
        if (r != FX_OK && !bad) {
            report("put", r);
            bad = 1;
        }
    }
    if (dead) {
        lost();
        return;
    }
    close_handle();
    printf("%10lu bytes to ", off);
    aputs(path);
    putchar('\n');
}

/* a request that is one path (or two) and a status */
static void simple(unsigned char type, const char *what, unsigned char paths) {
    if (nargs <= paths) {
        printf("%s needs %s\n", what, paths == 2 ? "two names" : "a name");
        return;
    }
    resolve(path, arg[1]);
    out_begin(type);
    out_str(path);
    if (paths == 2) {
        resolve(path2, arg[2]);
        out_str(path2);
    }
    if (type == FX_MKDIR) out_u32(0);
    if (out_send(0)) ok(what);
}

/* the drive's directory as BASIC lists it: "$" read as a program, each
 * line its link, its number (the blocks) and its text */
static void cmd_lls(void) {
    unsigned char h[4], b, stop = 0;
    fd_t fd = cbm_open(drive, "$", CBM_T_SEQ);
    if (fd < 0 || cbm_read(fd, h, 2) != 2) {
        printf("drive %u: no directory\n", drive);
        if (fd >= 0) cbm_close(fd);
        return;
    }
    shown = 0;
    while (!stop && cbm_read(fd, h, 4) == 4 && (h[0] | h[1])) {
        printf("%u ", h[2] | (unsigned int)h[3] << 8);
        while (cbm_read(fd, &b, 1) == 1 && b) putchar((char)b);
        stop = row();
    }
    cbm_close(fd);
}

static void help(void) {
    printf("ls [path]  cd [path]  pwd\n"
           "get remote [local]  put local [remote]\n"
           "rm path  mkdir path  rmdir path  rename old new\n"
           "lls  lcd [8-11]  help  quit\n");
}

/* the words of line into arg (a word in quotes may have spaces) */
static void split(void) {
    char *p = line;
    nargs = 0;
    while (*p && nargs < 4) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (*p == '"') {
            arg[nargs++] = ++p;
            while (*p && *p != '"') p++;
        } else {
            arg[nargs++] = p;
            while (*p && *p != ' ') p++;
        }
        if (*p) *p++ = 0;
    }
}

/* sftp-server's marker (start_sftp, connect.c), then INIT / VERSION and
 * the directory the server starts in: 1 when SFTP is up */
static unsigned char handshake(void) {
    static const unsigned char mark[6] = { 1, 0x53, 0x46, 0x54, 0x50, 1 }; /* \1SFTP\1 in ASCII */
    unsigned char m = 0, b;
    unsigned long v;
    while (m < sizeof mark) {
        b = rbyte();
        if (dead) break;
        if (b == 2) {
            printf(" the server has no sftp-server\n");
            return 0;
        }
        m = b == mark[m] ? m + 1 : b == mark[0] ? 1 : 0;
    }
    out_begin(FX_INIT);                 /* INIT has no id: its version in its place */
    op = 5;
    out_u32(3);
    if (dead || !out_send(0) || in_begin() != FX_VERSION) {
        lost();
        return 0;
    }
    v = in_u32();
    in_end();
    if (!realpath_of(".", cwd, "pwd")) return 0;
    printf(" version %lu\n", v);
    return 1;
}

/* the command in line run: 1 for quit */
static unsigned char run_line(void) {
    char *cmd;
    split();
    if (!nargs) return 0;
    cmd = arg[0];
    if (!strcmp(cmd, "ls") || !strcmp(cmd, "dir")) cmd_ls();
    else if (!strcmp(cmd, "cd")) cmd_cd();
    else if (!strcmp(cmd, "pwd")) {
        aputs(cwd);
        putchar('\n');
    } else if (!strcmp(cmd, "get")) cmd_get();
    else if (!strcmp(cmd, "put")) cmd_put();
    else if (!strcmp(cmd, "rm")) simple(FX_REMOVE, "rm", 1);
    else if (!strcmp(cmd, "mkdir")) simple(FX_MKDIR, "mkdir", 1);
    else if (!strcmp(cmd, "rmdir")) simple(FX_RMDIR, "rmdir", 1);
    else if (!strcmp(cmd, "rename")) simple(FX_RENAME, "rename", 2);
    else if (!strcmp(cmd, "lls")) cmd_lls();
    else if (!strcmp(cmd, "lcd")) {
        if (nargs > 1) drive = (unsigned char)atoi(arg[1]);
        printf("drive %u\n", drive);
    } else if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) help();
    else if (!strcmp(cmd, "quit") || !strcmp(cmd, "bye") || !strcmp(cmd, "exit")) return 1;
    else printf("%s: not a command (help)\n", cmd);
    return 0;
}

#ifdef DEMO
#include <time.h>
#ifndef PC_IP
#define PC_IP "192.168.1.96"
#endif
static signed int us = -1;
static struct sockaddr_in ua;

/* a line to the PC (UDP port 6666), ASCII */
static void say(const char *s) {
    static char b[80];
    unsigned char n = 0;
    while (*s && n < sizeof b) b[n++] = to_ascii(*s++);
    if (us >= 0) sendto(us, b, n, 0, (struct sockaddr *)&ua, sizeof ua);
}

static void sayn(const char *what, unsigned long v) {
    static char b[60];
    sprintf(b, "%s %lu", what, v);
    say(b);
}

/* a command as typed, its errors counted: 1 when it made none */
static unsigned char step(const char *cmd) {
    unsigned char e = errs;
    strcpy(line, cmd);
    printf("sftp> %s\n", cmd);
    run_line();
    return errs == e && !dead;
}

static void check(const char *what, unsigned char ok) {
    static char b[80];
    sprintf(b, "%s %s", what, ok ? "OK" : "FAIL");
    say(b);
}

/* the demo: the commands as a user would type them, against the PC's
 * OpenSSH container (examples/c/sshterm's Dockerfile, port 2222) */
static void demo(void) {
    unsigned long t;
    check("1. pwd", step("pwd"));
    say(cwd);
    check("2. mkdir sftpdemo", step("mkdir sftpdemo"));
    check("3. cd sftpdemo", step("cd sftpdemo"));
    t = clock_us();
    check("4. put 40000 bytes", step("put data data.bin"));
    sayn("4. put ms", (clock_us() - t) / 1000);
    strcpy(want, "data.bin");
    cv_ascii(want);
    seen = 0;
    check("5. ls shows data.bin", step("ls") && seen);
    t = clock_us();
    check("6. get data.bin", step("get data.bin back"));
    sayn("6. get ms", (clock_us() - t) / 1000);
    sayn("6. get bytes", dpos);
    check("6. get bytes match", !dbad && dpos == DEMO_SIZE);
    check("7. rename data.bin keep.bin", step("rename data.bin keep.bin"));
    strcpy(want, "keep.bin");
    cv_ascii(want);
    seen = 0;
    check("8. ls shows keep.bin", step("ls") && seen);
    check("9. put gone.bin", step("put data gone.bin"));
    check("9. rm gone.bin", step("rm gone.bin"));
    check("10. cd ..", step("cd .."));
    check("10. pwd", step("pwd"));
    say(cwd);
    check("11. cd /nonexistent refused", !step("cd /nonexistent") && !dead);
    check("12. still connected", !dead);
}
#endif

int main(int argc, char **argv) {
    unsigned char quit = 0;

    if (!sftp_open(argc, argv)) return 1;
#ifdef DEMO
    us = socket(AF_INET, SOCK_DGRAM, 0);
    ua.sin_family = AF_INET;
    ua.sin_port = htons(6666);
    ua.sin_addr.s_addr = inet_addr(PC_IP);
    say("--- SFTP DEMO");
#endif
    if (!handshake()) {
#ifdef DEMO
        say("handshake FAIL");
        say("--END--");
#endif
        ssh_close(&ssh);
        closesocket(sock);
        return 1;
    }
#ifdef DEMO
    say("handshake OK");
    demo();
    say("--END--");
    quit = 1;
#else
    help();
#endif
    while (!quit && !dead) {
        printf("sftp> ");
        if (!gets_s(line, sizeof line)) continue;
        quit = run_line();
    }
    if (dead) lost();
    ssh_close(&ssh);
    closesocket(sock);
    return 0;
}
