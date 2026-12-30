; The full weather screen for 40 columns, two pages.  See REPORT80.TPL.
@width 38
; the ^E after {rule}: no "More" prompt, only @pause
@clear
{c:line}{rule}
{c:banner} {name}{fill}{date} {time} {c:end}
{c:line}{rule}
 {c:hi}{s_now}{tempc} {c:rvalue}{cond}
 {c:rlabel}{s_feels}{c:rvalue}{feelst}{c:rlabel}{s_hum}{c:rvalue}{hum}
 {c:rlabel}{rtoday}{hi}{hic}{c:rlabel}{lo}{loc}
 {c:rlabel}{rain}{c:rain}{rainpp} {chance}
 {c:rlabel}{s_wind}{c:rvalue}{windgs}
 {c:rlabel}{sun}{c:rvalue}{sunrise}{c:rlabel} - {c:rvalue}{sunset}

 {c:head}{next12}
@everyhour  {c:rlabel}{h.time:6}{h.tempc:6}{c:rvalue}{h.cond:18}{c:rain}{h.rainpp}
@pause 10
@clear
{c:line}{rule}
{c:banner} {name}{fill}{date} {time} {c:end}
{c:line}{rule}

 {c:head}{s_days7:11}{c:rlabel}{colhi:6}{collo:6}{s_colrain}
@days  {c:hi}{d.sname:11}{d.hic:6}{d.loc:6}{c:rain}{d.rainpp}
@days+   {c:rvalue}{d.cond:17}{c:rlabel}{s_windl}{c:rvalue}{d.windn}
@pause 10
