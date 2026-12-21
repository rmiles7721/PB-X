/*
 * PB-X: the Squish / *.MSG message API as squish.cpp uses it.
 *
 * ProBoard 2.22 was written against Scott Dudley's MSGAPI 2.00.  PB-X uses
 * the Husky project's SMAPI (the same API, LGPL, still maintained), but its
 * headers come with huskylib, whose platform headers redefine open(),
 * dword and other names ProBoard uses.  So SMAPI is only included in
 * pbx_sqapi.c, and squish.cpp sees this header: the same names and fields
 * as MSGAPI, with opaque area and message handles.
 */
#ifndef PBX_SQAPI_H
#define PBX_SQAPI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* pbx_sqapi.c, which includes SMAPI itself, defines PBX_SQAPI_IMPL and
   sees only the pbx_sq_* names */
#ifndef PBX_SQAPI_IMPL
typedef struct pbx_sq_area SQMSG;      /* MSGAPI's area handle            */
typedef struct pbx_sq_msg  MSGH;       /* MSGAPI's message handle         */
typedef uint32_t           UMSGID;

#define MSGAREA_NORMAL   0x00
#define MSGAREA_CREATE   0x01
#define MSGAREA_CRIFNEC  0x02

#define MSGTYPE_SDM      0x01
#define MSGTYPE_SQUISH   0x02
#define MSGTYPE_ECHO     0x80

#define MOPEN_CREATE     0
#define MOPEN_READ       1
#define MOPEN_WRITE      2
#define MOPEN_RW         3

#define UID_EXACT        0x00
#define UID_NEXT         0x01
#define UID_PREV         0x02

#define MSGPRIVATE 0x0001
#define MSGCRASH   0x0002
#define MSGREAD    0x0004
#define MSGSENT    0x0008
#define MSGFILE    0x0010
#define MSGFWD     0x0020
#define MSGORPHAN  0x0040
#define MSGKILL    0x0080
#define MSGLOCAL   0x0100
#define MSGHOLD    0x0200
#define MSGXX2     0x0400
#define MSGFRQ     0x0800
#define MSGRRQ     0x1000
#define MSGCPT     0x2000
#define MSGARQ     0x4000
#define MSGURQ     0x8000
#define MSGSCANNED 0x00010000UL

#endif /* !PBX_SQAPI_IMPL */

#define PBX_SQ_MAX_REPLY 9

struct pbx_sq_netaddr { uint16_t zone, net, node, point; };

struct pbx_sq_stamp                     /* DOS date/time, as in MSGAPI   */
{
   struct { unsigned da : 5; unsigned mo : 4; unsigned yr : 7; } date;
   struct { unsigned ss : 5; unsigned mm : 6; unsigned hh : 5; } time;
};

struct pbx_sq_xmsg                      /* MSGAPI's XMSG                  */
{
   uint32_t              attr;
   unsigned char         from[36];
   unsigned char         to[36];
   unsigned char         subj[72];
   struct pbx_sq_netaddr orig;
   struct pbx_sq_netaddr dest;
   struct pbx_sq_stamp   date_written;
   struct pbx_sq_stamp   date_arrived;
   int16_t               utc_ofs;
   uint32_t              replyto;
   uint32_t              replies[PBX_SQ_MAX_REPLY];
   unsigned char         ftsc_date[20];
};

int      pbx_sq_open_api(uint16_t def_zone);
void     pbx_sq_close_api(void);

struct pbx_sq_area *pbx_sq_open_area(const char *path, int mode, int type);
int      pbx_sq_close_area(struct pbx_sq_area *a);
void     pbx_sq_set_max_msg(struct pbx_sq_area *a, uint32_t max_msgs, uint32_t skip_msgs, uint32_t days);
uint32_t pbx_sq_num_msg(struct pbx_sq_area *a);
uint32_t pbx_sq_high_msg(struct pbx_sq_area *a);
uint32_t   pbx_sq_msgn_to_uid(struct pbx_sq_area *a, uint32_t msgn);
uint32_t pbx_sq_uid_to_msgn(struct pbx_sq_area *a, uint32_t uid, int type);
int      pbx_sq_kill_msg(struct pbx_sq_area *a, uint32_t msgn);

struct pbx_sq_msg *pbx_sq_open_msg(struct pbx_sq_area *a, int mode, uint32_t msgn);
int      pbx_sq_close_msg(struct pbx_sq_msg *m);
int32_t  pbx_sq_read_msg(struct pbx_sq_msg *m, struct pbx_sq_xmsg *x, uint32_t ofs, uint32_t bytes, unsigned char *text,
                         uint32_t clen, unsigned char *ctxt);
int      pbx_sq_write_msg(struct pbx_sq_msg *m, int append, struct pbx_sq_xmsg *x, unsigned char *text, uint32_t textlen,
                          uint32_t totlen, uint32_t clen, unsigned char *ctxt);

uint32_t pbx_sq_hash(const char *name);

#ifdef __cplusplus
}
#endif

#ifndef PBX_SQAPI_IMPL
typedef struct pbx_sq_xmsg XMSG;
#define MAX_REPLY PBX_SQ_MAX_REPLY

/* MSGAPI's names, as squish.cpp calls them */
#define MsgOpenArea(p,m,t)            pbx_sq_open_area((const char *)(p),(m),(t))
#define MsgCloseArea(a)               pbx_sq_close_area(a)
#define SquishSetMaxMsg(a,n,s,d)      pbx_sq_set_max_msg((a),(n),(s),(d))
#define MsgGetNumMsg(a)               pbx_sq_num_msg(a)
#define MsgGetHighMsg(a)              pbx_sq_high_msg(a)
#define MsgMsgnToUid(a,n)             pbx_sq_msgn_to_uid((a),(n))
#define MsgUidToMsgn(a,u,t)           pbx_sq_uid_to_msgn((a),(u),(t))
#define MsgKillMsg(a,n)               pbx_sq_kill_msg((a),(n))
#define MsgOpenMsg(a,m,n)             pbx_sq_open_msg((a),(m),(n))
#define MsgCloseMsg(m)                pbx_sq_close_msg(m)
#define MsgReadMsg(m,x,o,b,t,cl,ct)   pbx_sq_read_msg((m),(x),(o),(b),(unsigned char *)(t),(cl),(unsigned char *)(ct))
#define MsgWriteMsg(m,a,x,t,tl,tot,cl,ct) pbx_sq_write_msg((m),(a),(x),(unsigned char *)(t),(tl),(tot),(cl),(unsigned char *)(ct))
#define SquishHash(n)                 pbx_sq_hash((const char *)(n))
#endif /* !PBX_SQAPI_IMPL */

#endif
