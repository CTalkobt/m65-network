/* proto.c — SFTP's packets over the channel: the bytes that come read as
 * they are needed (a directory's names or a file's data are not kept
 * whole), the requests made in ob; and the characters (ASCII and PETSCII) */
#include "sftp.h"

ssh_t ssh;
signed int sock = -1;
unsigned char drive = 8;
unsigned char dead;
unsigned char ob[2 * PATH + 24];        /* (RENAME: two paths) */
unsigned int op;
unsigned char dbuf[WRITE_SIZE];
char cwd[PATH], path[PATH], path2[PATH], text[128];
unsigned char handle[32], hlen;
unsigned char shown;
unsigned char errs;

static unsigned char rb[256];           /* what ssh_recv gave, not yet read */
static unsigned int rp, rn;
static unsigned long left;              /* the packet's bytes not yet read */
static unsigned long id;

/* ---- characters --------------------------------------------------------------- */

/* cc45's PETSCII in ASCII: letters swap case (PETSCII $41 is 'a') */
char to_ascii(char ch) {
    unsigned char u = (unsigned char)ch;
    if (u >= 0x41 && u <= 0x5A) return (char)(u + 0x20);
    if (u >= 0xC1 && u <= 0xDA) return (char)(u - 0x80);
    return ch;
}

char to_pet(char ch) {
    unsigned char u = (unsigned char)ch;
    if (u >= 0x61 && u <= 0x7A) return (char)(u - 0x20);
    if (u >= 0x41 && u <= 0x5A) return (char)(u + 0x80);
    if (u < 0x20 || u > 0x7E) return '.';
    return ch;
}

/* ASCII on the screen */
void aputs(const char *s) {
    while (*s) putchar(to_pet(*s++));
}

void cv_ascii(char *s) {
    for (; *s; s++) *s = to_ascii(*s);
}

/* the cursor n columns back (PETSCII's '\r' is a new row) */
void back(unsigned char n) {
    while (n--) putchar((char)0x9D);
}

/* a key, waited for */
unsigned char key(void) {
    unsigned char k;
    while (!(k = input_key()))
        ;
    return k;
}

/* a pause every screenful: 0 to go on, 1 when 'q' stops it */
unsigned char row(void) {
    unsigned char k;
    putchar('\n');
    if (++shown < 23) return 0;
    shown = 0;
    printf("-- more (q: stop) --");
    k = key();
    back(20);
    printf("                    ");
    back(20);
    return k == 'q';
}

/* ---- the channel's bytes ------------------------------------------------------ */

unsigned char rbyte(void) {
    signed int n;
    if (rp == rn) {
        if (dead) return 0;
        n = ssh_recv(&ssh, rb, sizeof rb);
        if (n <= 0) {
            dead = 1;
            return 0;
        }
        rn = (unsigned int)n;
        rp = 0;
    }
    return rb[rp++];
}

/* n bytes of the packet to dst (NULL: passed over) */
void in_read(unsigned char *dst, unsigned int n) {
    unsigned int k;
    signed int r;
    if (n > left) {
        dead = 1;
        n = (unsigned int)left;
    }
    left -= n;
    while (n && !dead) {
        if (rp < rn) {
            k = rn - rp;
            if (k > n) k = n;
            if (dst) {
                memcpy(dst, rb + rp, k);
                dst += k;
            }
            rp += k;
            n -= k;
        } else if (dst && n >= sizeof rb) {
            r = ssh_recv(&ssh, dst, n);   /* straight into dst */
            if (r <= 0) dead = 1;
            else {
                dst += r;
                n -= (unsigned int)r;
            }
        } else {
            r = ssh_recv(&ssh, rb, sizeof rb);
            if (r <= 0) dead = 1;
            else {
                rn = (unsigned int)r;
                rp = 0;
            }
        }
    }
}

static unsigned char in_u8(void) {
    unsigned char b = 0;
    in_read(&b, 1);
    return b;
}

unsigned long in_u32(void) {
    unsigned char b[4];
    in_read(b, 4);
    return ((unsigned long)b[0] << 24) | ((unsigned long)b[1] << 16) | ((unsigned int)b[2] << 8) | b[3];
}

void in_skip(unsigned long n) {
    while (n > 0x4000) {
        in_read(0, 0x4000);
        n -= 0x4000;
    }
    in_read(0, (unsigned int)n);
}

/* a string into dst (size bytes with its 0; the rest passed over): its length */
unsigned long in_str(char *dst, unsigned int size) {
    unsigned long n = in_u32();
    unsigned int k = n < size ? (unsigned int)n : size - 1;
    in_read((unsigned char *)dst, k);
    dst[k] = 0;
    in_skip(n - k);
    return n;
}

/* the next packet: its type (and its id read) */
unsigned char in_begin(void) {
    unsigned char t;
    unsigned char b[4];
    unsigned int i;
    for (i = 0; i < 4; i++) b[i] = rbyte();
    left = ((unsigned long)b[0] << 24) | ((unsigned long)b[1] << 16) | ((unsigned int)b[2] << 8) | b[3];
    t = in_u8();
    if (t != FX_VERSION) in_u32();
    return dead ? 0 : t;
}

void in_end(void) {
    in_skip(left);
}

/* ATTRS: the size (its low 32 bits) and the permissions */
unsigned long a_size, a_perm;
void in_attrs(void) {
    unsigned long f = in_u32(), n;
    a_size = a_perm = 0;
    if (f & ATTR_SIZE) {
        if (in_u32()) a_size = 0xFFFFFFFFUL;
        else a_size = in_u32();
    }
    if (f & ATTR_UIDGID) in_skip(8);
    if (f & ATTR_PERMISSIONS) a_perm = in_u32();
    if (f & ATTR_ACMODTIME) in_skip(8);
    if (f & ATTR_EXTENDED)
        for (n = in_u32() * 2; n && !dead; n--) in_skip(in_u32());
}

/* ---- requests ----------------------------------------------------------------- */

void out_u32(unsigned long v) {
    ob[op++] = (unsigned char)(v >> 24);
    ob[op++] = (unsigned char)(v >> 16);
    ob[op++] = (unsigned char)(v >> 8);
    ob[op++] = (unsigned char)v;
}

void out_begin(unsigned char type) {
    op = 4;
    ob[op++] = type;
    out_u32(++id);
}

static void out_mem(const void *p, unsigned int n) {
    out_u32(n);
    memcpy(ob + op, p, n);
    op += n;
}

void out_str(const char *s) {
    out_mem(s, (unsigned int)strlen(s));
}

void out_handle(void) {
    out_mem(handle, hlen);
}

/* sent, with extra bytes of data still to follow it */
unsigned char out_send(unsigned int extra) {
    unsigned long n = op - 4 + extra;
    ob[0] = 0;
    ob[1] = 0;
    ob[2] = (unsigned char)(n >> 8);
    ob[3] = (unsigned char)n;
    return ssh_send(&ssh, ob, op) == (signed int)op;
}

/* ---- answers ------------------------------------------------------------------ */

void lost(void) {
    errs++;
    printf("the connection is lost\n");
}

/* a STATUS: its code (its message in text), or -1 for anything else */
signed long status(unsigned char t) {
    unsigned long code;
    if (t != FX_STATUS) {
        in_end();
        if (dead) lost();
        else printf("an answer not expected (%u)\n", t);
        return -1;
    }
    code = in_u32();
    in_str(text, sizeof text);
    in_end();
    return (signed long)code;
}

/* a STATUS's message shown, after what failed */
void report(const char *what, signed long code) {
    if (code < 0) return;
    errs++;
    printf("%s: ", what);
    aputs(text[0] ? text : "failure");
    printf(" (%lu)\n", (unsigned long)code);
}

/* the answer that is only a status: 1 when it is OK */
unsigned char ok(const char *what) {
    signed long r = status(in_begin());
    if (r == FX_OK) return 1;
    report(what, r);
    return 0;
}

/* a HANDLE (into handle) after OPEN or OPENDIR: 1, else the status shown */
unsigned char get_handle(const char *what) {
    unsigned char t = in_begin();
    unsigned long n;
    if (t != FX_HANDLE) {
        report(what, status(t));
        return 0;
    }
    n = in_u32();
    hlen = n < sizeof handle ? (unsigned char)n : sizeof handle;
    in_read(handle, hlen);
    in_skip(n - hlen);
    in_end();
    return !dead;
}

void close_handle(void) {
    out_begin(FX_CLOSE);
    out_handle();
    if (out_send(0)) ok("close");
}

/* ---- paths -------------------------------------------------------------------- */

/* arg (PETSCII, typed) as a remote path in ASCII, in dst: under cwd unless
 * it starts with '/' */
void resolve(char *dst, const char *a) {
    unsigned int n;
    n = 0;
    dst[0] = 0;
    if (a[0] != '/') {
        strcpy(dst, cwd);
        n = (unsigned int)strlen(dst);
        if (n && dst[n - 1] != '/') dst[n++] = '/';
        dst[n] = 0;
    }
    strncat(dst, a, PATH - 1 - n);
    cv_ascii(dst + n);
}

/* the name after the last '/' */
const char *base(const char *p) {
    const char *b = strrchr(p, '/');
    return b ? b + 1 : p;
}

/* REALPATH of p into dst: 1, else the status shown */
unsigned char realpath_of(const char *p, char *dst, const char *what) {
    unsigned char t;
    out_begin(FX_REALPATH);
    out_str(p);
    if (!out_send(0)) return 0;
    t = in_begin();
    if (t != FX_NAME) {
        report(what, status(t));
        return 0;
    }
    in_u32();                           /* (one name) */
    in_str(dst, PATH);
    in_end();
    return !dead;
}

