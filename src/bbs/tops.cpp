#include <ctype.h>
#include <stdlib.h>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_fit.hpp"

void
tops(char *data)
{
     char *headers[14];

     headers[ 0] = S_TOPS_TOP_CALLERS               ;
     headers[ 1] = S_TOPS_TOP_CALLERS_UNIT          ;
     headers[ 2] = S_TOPS_TOP_DOWNLOADERS_KB        ;
     headers[ 3] = S_TOPS_TOP_DOWNLOADERS_KB_UNIT   ;
     headers[ 4] = S_TOPS_TOP_DOWNLOADERS_TIMES     ;
     headers[ 5] = S_TOPS_TOP_DOWNLOADERS_TIMES_UNIT;
     headers[ 6] = S_TOPS_TOP_UPLOADERS_KB          ;
     headers[ 7] = S_TOPS_TOP_UPLOADERS_KB_UNIT     ;
     headers[ 8] = S_TOPS_TOP_UPLOADERS_TIMES       ;
     headers[ 9] = S_TOPS_TOP_UPLOADERS_TIMES_UNIT  ;
     headers[10] = S_TOPS_TOP_MSGWRITERS            ;
     headers[11] = S_TOPS_TOP_MSGWRITERS_UNIT       ;
     headers[12] = S_TOPS_TOP_ONLINE                ;
     headers[13] = S_TOPS_TOP_ONLINE_UNIT           ;

     topentry *tp=new topentry[20];

     int type=0;
     switch(toupper(data[0]))
     {
     case 'C': type=0; break;
     case 'K': type=1; break;
     case 'T': type=2; break;
     case 'U': type=3; break;
     case 'F': type=4; break;
     case 'M': type=5; break;
     case 'O': type=6; break;
     default : return;
     }
     int num=atoi(&data[1]);
     if(num < 1) num=10;
     if(num > 20) num=20;


     File f(FileName(syspath,"TOPS.PB"));
     if(!f.opened()) return;

     f.seek(long(type)*sizeof(topentry)*20);
     f.read(tp,sizeof(topentry)*20);

     linecounter(3);
     io.enablestop();
     stopped=0;

     LOG(2,"Tops requested : %s",headers[type*2]);

     const PbxFitTable fit(S_TOPS_ROW, { 1, 2, 3 });
     { PbxFitTable::Row r(fit); pbx_say((char *)S_TOPS_HEAD, { (char *)headers[type*2], (char *)headers[type*2+1] }); }
     for(int i=0;i<num;i++)
     {
     if(stopped || !tp[i].n) break;
     std::string val = (char *)form(" %6lu ",(unsigned long)tp[i].n);
     if(type==6) val = pbx_fill((char *)S_TOPS_TIME, { (char *)form("%3ld",tp[i].n/60L), (char *)form("%02ld",tp[i].n%60L) });
     { PbxFitTable::Row r(fit); pbx_say((char *)S_TOPS_ROW, { std::to_string(i+1), tp[i].name, val }); }
     if(linecounter()) break;
     }

     if(!stopped) { PbxFitTable::Row r(fit); io << S_TOPS_FOOT; }
     if(!stopped) io << '\n' << S_PRESS_ENTER_TO_CONTINUE;

     delete [] tp;

     io.disablestop();
}

