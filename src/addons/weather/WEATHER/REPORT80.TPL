; The full weather screen, 80 columns.
; {x:13} = 13 wide; {h.x} on a line with @hours = the next 12 hours side by side;
; a line that starts with @days is repeated for each day; {fill} = blanks up to
; @width; @pause = the theme's pause prompt; @clear = clear screen
@width 79
; the ^E after {rule}: no "More" prompt, only @pause
@clear
{c:line}{rule}
{c:banner} {title} {dot} {name}{fill}{updated} {date} {time} {c:end}
{c:line}{rule}
{left:44}  {c:hi}{now} {tempc} {c:rvalue}{cond}{right}{c:rlabel}{rtoday}{hi}{hic}{c:rlabel}{lo}{loc}
{left:44}  {c:rlabel}{feels}{c:rvalue}{feelst}{right}{c:rlabel}{rain}{c:rain}{rainpp} {chance}{c:rvalue}{rainamt}
{left:44}  {c:rlabel}{humidity}{c:rvalue}{hum}{c:rlabel}{dew}{c:rvalue}{dewt}{right}{c:rlabel}{clouds}{c:rvalue}{cloud}{c:rlabel}{vis}{c:rvalue}{vist}
{left:44}  {c:rlabel}{wind}{c:rvalue}{windg}{right}{c:rlabel}{uvl}{c:rvalue}{uvn} {uvw}{c:rlabel}{max}{c:rvalue}{uvmax}
{left:44}  {c:rlabel}{pressure}{c:rvalue}{prest}{right}{c:rlabel}{sun}{c:rvalue}{sunrise}{c:rlabel} - {c:rvalue}{sunset}{c:rlabel}  {daylen}

  {c:head}{next12}
@hours   {c:rlabel}{h.time:13}
@hours   {h.tempc:13}
@hours   {c:rvalue}{h.short:13}
@hours   {c:rain}{h.rainw:13}

  {c:head}{days7:16}{c:rlabel}{colhi:7}{collo:7}{colcond:17}{colrain:7}{colwind}
@days   {c:hi}{d.name:16}{d.hic:7}{d.loc:7}{c:rvalue}{d.cond:17}{c:rain}{d.rainpp:7}{c:rvalue}{d.wind}
@pause 31
