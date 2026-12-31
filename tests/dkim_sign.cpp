/* dkim_sign <domain> <selector> <keyfile>: signs the message on stdin (checked by dkimpy: tests/run_dkim_test.sh) */
#include "mailcore.hpp"
#include <stdio.h>
std::atomic<const MailCfg *> g_mailCfg(new MailCfg);
void mail_log(const char *, ...) {}
int main(int, char **v)
{
   std::string m, e; int c;
   while((c = getchar()) != EOF) m += char(c);
   std::string o = dkim_sign(m, v[1], v[2], v[3], e);
   if(!e.empty()) { fprintf(stderr, "%s\n", e.c_str()); return 1; }
   fwrite(o.data(), 1, o.size(), stdout);
   return 0;
}
