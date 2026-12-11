/* sftp.h — what sftp.c (the commands), proto.c (SFTP's packets) and
 * connect.c (connecting, __far) share */
#ifndef SFTP_H
#define SFTP_H
#include <net.h>
#include <ssh.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <input.h>
#include <stdlib.h>

/* SFTP version 3 (draft-ietf-secsh-filexfer-02) */
#define FX_INIT 1
#define FX_VERSION 2
#define FX_OPEN 3
#define FX_CLOSE 4
#define FX_READ 5
#define FX_WRITE 6
#define FX_OPENDIR 11
#define FX_READDIR 12
#define FX_REMOVE 13
#define FX_MKDIR 14
#define FX_RMDIR 15
#define FX_REALPATH 16
#define FX_STAT 17
#define FX_RENAME 18
#define FX_STATUS 101
#define FX_HANDLE 102
#define FX_DATA 103
#define FX_NAME 104
#define FX_ATTRS 105

#define FXF_READ 0x01
#define FXF_WRITE 0x02
#define FXF_CREAT 0x08
#define FXF_TRUNC 0x10

#define FX_OK 0
#define FX_EOF 1

#define ATTR_SIZE 0x01
#define ATTR_UIDGID 0x02
#define ATTR_PERMISSIONS 0x04
#define ATTR_ACMODTIME 0x08
#define ATTR_EXTENDED 0x80000000UL

#define READ_SIZE 16384UL               /* a READ's length */
#define WRITE_SIZE 1024                 /* a WRITE's (dbuf) */
#define WRITES_AHEAD 8                  /* WRITEs sent before their answers */
#define PATH 160                        /* a remote path's buffer */

extern ssh_t ssh;
extern signed int sock;
extern unsigned char drive;
extern unsigned char dead;              /* the channel closed or failed */
extern unsigned char ob[];              /* a request being made */
extern unsigned int op;
extern unsigned char dbuf[WRITE_SIZE];  /* file data */
extern char cwd[PATH], path[PATH], path2[PATH], text[128];
extern unsigned char handle[32], hlen;
extern unsigned long a_size, a_perm;    /* in_attrs' */
extern unsigned char shown;             /* rows since the last pause */
extern unsigned char errs;              /* errors shown (the demo counts them) */

char to_ascii(char ch);
char to_pet(char ch);
void aputs(const char *s);
void cv_ascii(char *s);
unsigned char row(void);
void back(unsigned char n);
unsigned char key(void);
unsigned char rbyte(void);
void in_read(unsigned char *dst, unsigned int n);
unsigned long in_u32(void);
void in_skip(unsigned long n);
unsigned long in_str(char *dst, unsigned int size);
unsigned char in_begin(void);
void in_end(void);
void in_attrs(void);
void out_u32(unsigned long v);
void out_begin(unsigned char type);
void out_str(const char *s);
void out_handle(void);
unsigned char out_send(unsigned int extra);
void lost(void);
signed long status(unsigned char t);
void report(const char *what, signed long code);
unsigned char ok(const char *what);
unsigned char get_handle(const char *what);
void close_handle(void);
void resolve(char *dst, const char *a);
const char *base(const char *p);
unsigned char realpath_of(const char *p, char *dst, const char *what);

/* connect.c: the arguments or questions, the network, the login, SFTP
 * started: 1, else 0 (the reason shown) */
__far unsigned char sftp_open(int argc, char **argv);

#endif
