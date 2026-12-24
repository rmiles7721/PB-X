#include <stdlib.h>
#include "proboard.hpp"
#include "pbx_codes.hpp"

void
lastcallers(char *data)
{
 run_sdkfile(String("_LC ") + data);

 /* PB-X: invisible calls aren't in BINLOG.PB; the sysop gets today's after
    the list */
 if(!pbx_sees_invisible()) return;
 File f(FileName(syspath, "INVISLOG.PB"));
 if(!f.opened()) return;
 BinLog b;
 Date today(TODAY);
 bool any = false;
 while(f.read(&b, sizeof b) == sizeof b)
 {
    if(!(b.date == today)) continue;
    if(!any) io << S_INVISIBLE_CALLS;
    any = true;
    pbx_prompt_info[1] = b.name;
    pbx_prompt_info[2] = form("%02d:%02d", b.timeIn[0], b.timeIn[1]);
    pbx_prompt_info[3] = form("%02d:%02d", b.timeOut[0], b.timeOut[1]);
    pbx_prompt_info[4] = form("%d", int(b.node));
    io << S_INVISIBLE_LINE;
 }
 if(any) io << S_PRESS_ENTER_TO_CONTINUE;
}
