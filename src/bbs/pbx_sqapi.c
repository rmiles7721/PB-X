/*
 * PB-X: squish.cpp's message API (include/pbx_sqapi.h) on top of the
 * Husky project's SMAPI.  The only file of the BBS that includes SMAPI.
 */
#include <string.h>
#include <stdlib.h>

#include <huskylib/compiler.h>
#include <huskylib/huskylib.h>
#include "msgapi.h"

#define PBX_SQAPI_IMPL
#include "pbx_sqapi.h"

/* sq_misc.c defines it under this name; msgapi.h declares an old one */
void _XPENTRY apiSquishSetMaxMsg(HAREA ha, dword dwMaxMsgs, dword dwSkipMsgs, dword dwMaxDays);

#define AREA(a) ((HAREA)(void *)(a))
#define MSG(m)  ((HMSG)(void *)(m))

int pbx_sq_open_api(uint16_t def_zone)
{
   struct _minf mi;
   memset(&mi, 0, sizeof mi);
   mi.req_version = 0;
   mi.def_zone    = def_zone;
   return MsgOpenApi(&mi);
}

void pbx_sq_close_api(void) { MsgCloseApi(); }

struct pbx_sq_area *pbx_sq_open_area(const char *path, int mode, int type)
{
   return (struct pbx_sq_area *)(void *)MsgOpenArea((byte *)path, (word)mode, (word)type);
}

int pbx_sq_close_area(struct pbx_sq_area *a) { return MsgCloseArea(AREA(a)); }

void pbx_sq_set_max_msg(struct pbx_sq_area *a, uint32_t max_msgs, uint32_t skip_msgs, uint32_t days)
{
   apiSquishSetMaxMsg(AREA(a), max_msgs, skip_msgs, days);
}

uint32_t pbx_sq_num_msg(struct pbx_sq_area *a)  { return MsgGetNumMsg(AREA(a)); }
uint32_t pbx_sq_high_msg(struct pbx_sq_area *a) { return MsgGetHighMsg(AREA(a)); }

uint32_t pbx_sq_msgn_to_uid(struct pbx_sq_area *a, uint32_t msgn) { return MsgMsgnToUid(AREA(a), msgn); }

uint32_t pbx_sq_uid_to_msgn(struct pbx_sq_area *a, uint32_t uid, int type)
{
   return MsgUidToMsgn(AREA(a), uid, (word)type);
}

int pbx_sq_kill_msg(struct pbx_sq_area *a, uint32_t msgn) { return MsgKillMsg(AREA(a), msgn); }

struct pbx_sq_msg *pbx_sq_open_msg(struct pbx_sq_area *a, int mode, uint32_t msgn)
{
   return (struct pbx_sq_msg *)(void *)MsgOpenMsg(AREA(a), (word)mode, msgn);
}

int pbx_sq_close_msg(struct pbx_sq_msg *m) { return MsgCloseMsg(MSG(m)); }

static void addr_in(NETADDR *d, const struct pbx_sq_netaddr *s)
{ d->zone = s->zone; d->net = s->net; d->node = s->node; d->point = s->point; }

static void addr_out(struct pbx_sq_netaddr *d, const NETADDR *s)
{ d->zone = s->zone; d->net = s->net; d->node = s->node; d->point = s->point; }

static void stamp_in(struct _stamp *d, const struct pbx_sq_stamp *s)
{
   d->date.da = s->date.da; d->date.mo = s->date.mo; d->date.yr = s->date.yr;
   d->time.ss = s->time.ss; d->time.mm = s->time.mm; d->time.hh = s->time.hh;
}

static void stamp_out(struct pbx_sq_stamp *d, const struct _stamp *s)
{
   d->date.da = s->date.da; d->date.mo = s->date.mo; d->date.yr = s->date.yr;
   d->time.ss = s->time.ss; d->time.mm = s->time.mm; d->time.hh = s->time.hh;
}

static void xmsg_in(struct _xmsg *d, const struct pbx_sq_xmsg *s)
{
   int i;
   memset(d, 0, sizeof *d);
   d->attr = s->attr;
   memcpy(d->from, s->from, sizeof d->from);
   memcpy(d->to,   s->to,   sizeof d->to);
   memcpy(d->subj, s->subj, sizeof d->subj);
   addr_in(&d->orig, &s->orig);
   addr_in(&d->dest, &s->dest);
   stamp_in(&d->date_written, &s->date_written);
   stamp_in(&d->date_arrived, &s->date_arrived);
   d->utc_ofs = s->utc_ofs;
   d->replyto = s->replyto;
   for(i = 0; i < PBX_SQ_MAX_REPLY; i++) d->replies[i] = s->replies[i];
   memcpy(d->__ftsc_date, s->ftsc_date, sizeof d->__ftsc_date);
}

static void xmsg_out(struct pbx_sq_xmsg *d, const struct _xmsg *s)
{
   int i;
   memset(d, 0, sizeof *d);
   d->attr = s->attr;
   memcpy(d->from, s->from, sizeof d->from);
   memcpy(d->to,   s->to,   sizeof d->to);
   memcpy(d->subj, s->subj, sizeof d->subj);
   addr_out(&d->orig, &s->orig);
   addr_out(&d->dest, &s->dest);
   stamp_out(&d->date_written, &s->date_written);
   stamp_out(&d->date_arrived, &s->date_arrived);
   d->utc_ofs = s->utc_ofs;
   d->replyto = s->replyto;
   for(i = 0; i < PBX_SQ_MAX_REPLY; i++) d->replies[i] = s->replies[i];
   memcpy(d->ftsc_date, s->__ftsc_date, sizeof d->ftsc_date);
}

int32_t pbx_sq_read_msg(struct pbx_sq_msg *m, struct pbx_sq_xmsg *x, uint32_t ofs, uint32_t bytes, unsigned char *text,
                        uint32_t clen, unsigned char *ctxt)
{
   struct _xmsg sx;
   dword r = MsgReadMsg(MSG(m), x ? &sx : NULL, ofs, bytes, text, clen, ctxt);
   if(x) xmsg_out(x, &sx);
   return (int32_t)r;
}

int pbx_sq_write_msg(struct pbx_sq_msg *m, int append, struct pbx_sq_xmsg *x, unsigned char *text, uint32_t textlen,
                     uint32_t totlen, uint32_t clen, unsigned char *ctxt)
{
   struct _xmsg sx;
   if(x) xmsg_in(&sx, x);
   return MsgWriteMsg(MSG(m), (word)append, x ? &sx : NULL, text, textlen, totlen, clen, ctxt);
}

uint32_t pbx_sq_hash(const char *name) { return SquishHash((byte *)name); }
