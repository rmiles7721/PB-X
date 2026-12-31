/* smoke_wiki.cpp - the wiki without a board (run_wiki_test.py):
   html: Markdown on stdin -> HTML;  diff <a> <b>;  slug <title> */
#include <cstdio>
#include <cstring>
#include "wiki.hpp"

static std::string all(FILE *f) { std::string d; char b[4096]; size_t n; while((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n); return d; }

int main(int argc, char **argv)
{
   Wiki w;
   if(argc > 1 && !strcmp(argv[1], "html"))
   {
      w.pages["there"].slug = "there";
      std::string h = w.html(wiki_clean(all(stdin), 60000, true));
      fwrite(h.data(), 1, h.size(), stdout);
      return 0;
   }
   if(argc > 3 && !strcmp(argv[1], "diff"))
   {
      FILE *a = fopen(argv[2], "rb"), *b = fopen(argv[3], "rb");
      if(!a || !b) return 2;
      std::string ta = all(a), tb = all(b);
      fclose(a); fclose(b);
      for(const WikiDiff& d : wiki_diff(ta, tb)) printf("%s%s\n", d.kind == '@' ? "" : std::string(1, d.kind).c_str(), d.text.c_str());
      return 0;
   }
   if(argc > 2 && !strcmp(argv[1], "slug")) { puts(wiki_slug(argv[2]).c_str()); return 0; }
   return 2;
}
