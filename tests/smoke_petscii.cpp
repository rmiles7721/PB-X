// PETSCII translation (src/node/petscii.cpp): random ANSI output is drawn on
// a model of an ANSI terminal and, translated, on a model of a Commodore's
// screen.  Both must show the same, cursor included.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "petscii.hpp"

struct Ansi {
   int W, H, x = 1, y = 1, sx = 1, sy = 1; bool pend = false; std::string s;
   Ansi(int w, int h) : W(w), H(h), s(size_t(w * h), ' ') {}
   char& at(int cx, int cy) { return s[size_t((cy - 1) * W + cx - 1)]; }
   void lf() { if(y < H) y++; else { s.erase(0, size_t(W)); s.append(size_t(W), ' '); } }
   void put(char c) { if(pend) { x = 1; lf(); pend = false; } at(x, y) = c; if(x < W) x++; else pend = true; }
   void go(int nx, int ny) { x = nx < 1 ? 1 : nx > W ? W : nx; y = ny < 1 ? 1 : ny > H ? H : ny; pend = false; }
   void feed(const std::string& t)
   {
      for(size_t i = 0; i < t.size(); i++)
      {
         char c = t[i];
         if(c == 27) {
            int p[2] = { 0, 0 }, n = 0; i += 2;
            while(t[i] < '@') { if(t[i] == ';') n++; else if(n < 2) p[n] = p[n] * 10 + t[i] - '0'; i++; }
            int one = p[0] ? p[0] : 1;
            switch(t[i]) {
               case 'H': go(p[1] ? p[1] : 1, one); break;
               case 'A': go(x, y - one); break; case 'B': go(x, y + one); break;
               case 'C': go(x + one, y); break; case 'D': go(x - one, y); break;
               case 's': sx = x; sy = y; break; case 'u': go(sx, sy); break;
               case 'K': for(int k = x; k <= W; k++) at(k, y) = ' '; pend = false; break;
               case 'J': if(p[0] == 2) { s.assign(s.size(), ' '); go(1, 1); }
                         else { for(int k = x; k <= W; k++) at(k, y) = ' '; for(int r = y + 1; r <= H; r++) for(int k = 1; k <= W; k++) at(k, r) = ' '; pend = false; } break;
            }
         }
         else if(c == '\r') { x = 1; pend = false; }
         else if(c == '\n') { pend = false; lf(); }
         else if(c == '\b') { go(x - 1, y); }
         else put(c);
      }
   }
};
struct Commodore {
   int W, H, x = 1, y = 1; std::string s;
   Commodore(int w, int h) : W(w), H(h), s(size_t(w * h), ' ') {}
   char& at(int cx, int cy) { return s[size_t((cy - 1) * W + cx - 1)]; }
   void down() { if(y < H) y++; else { s.erase(0, size_t(W)); s.append(size_t(W), ' '); } }
   void right() { if(++x > W) { x = 1; down(); } }
   void feed(const std::string& t)
   {
      for(char ch : t)
      {
         unsigned char u = (unsigned char)ch;
         switch(u) {
            case 0x93: s.assign(s.size(), ' '); x = y = 1; continue;
            case 0x13: x = y = 1; continue;
            case 0x11: down(); continue;
            case 0x91: if(y > 1) y--; continue;
            case 0x1D: right(); continue;
            case 0x9D: if(x > 1) x--; else if(y > 1) { y--; x = W; } continue;
            case 0x0D: x = 1; down(); continue;
         }
         if((u & 0x7F) < 0x20) continue;
         char c = u >= 0x41 && u <= 0x5A ? char(u - 0x41 + 'a') : u >= 0xC1 && u <= 0xDA ? char(u - 0xC1 + 'A') : char(u);
         at(x, y) = c; right();
      }
   }
};

static int bad = 0;
#define CHECK(c) do { if(!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while(0)

static std::string one(const char *s, int cols = 40) { PetsciiOut p; p.init(cols, 25); return p.text(s); }

int main()
{
   CHECK(one("Hi\r\n") == "\x9B\xC8\x49\x0D");
   CHECK(one("\x1b[1;33mA") == "\x9E\xC1");
   CHECK(one("\x1b[0;37;44mA") == "\x9A\x12\xC1");                      /* a background = reverse */
   CHECK(one("\xDB\xDC\xDF") == "\x9B\x12\x20\x92\xA2\x12\xA2");
   CHECK(one("a\x1b]800;play\x1b\\b") == "\x9B\x41\x42");               /* TAP+ is dropped */
   CHECK(one("\x1b[0;40 Da\x1b[?33hb") == "\x9B\x41\x42");              /* fonts and private codes */
   { PetsciiOut p; p.init(80, 25); p.text("\x1b[7;12H\x1b[6n"); CHECK(p.answers == "\x1b[7;12R"); }
   { PetsciiOut p; p.init(40, 25); p.raw("\x93\x05\x11\x11\x11hello"); p.text("\x1b[6n"); CHECK(p.answers == "\x1b[4;6R"); }
   { std::string full(40, 'x'); CHECK(one((full + "\r\ny").c_str()).find('\x0D') == std::string::npos); }   /* 40 wide: no empty line */

   srand(7);
   for(int run = 0; run < 4000 && bad < 5; run++)
   {
      const int W = run % 2 ? 80 : 40, H = 25;
      Ansi a(W, H); Commodore c(W, H); PetsciiOut p; p.init(W, H);
      std::string all;
      for(int k = 0; k < 60; k++)
      {
         std::string t; char b[40];
         int n = rand() % (rand() % 6 ? 20 : 100);
         switch(rand() % 14)
         {
            case 0: case 1: case 2: case 3: for(int i = 0; i < n; i++) t += char('a' + rand() % 26); break;
            case 4: case 5: t = "\r\n"; break;
            case 6: snprintf(b, sizeof b, "\x1b[%d;%dH", rand() % H + 1, rand() % W + 1); t = b; break;
            case 7: snprintf(b, sizeof b, "\x1b[%d%c", rand() % 12 + 1, "ABCD"[rand() % 4]); t = b; break;
            case 8: t = "\x1b[K"; break;
            case 9: t = rand() % 4 ? "\x1b[J" : "\x1b[2J"; break;
            case 10: t = rand() % 2 ? "\x1b[s" : "\x1b[u"; break;
            case 11: t = "\r"; break;
            case 12: t = "\b \b"; break;
            case 13: snprintf(b, sizeof b, "\x1b[%d;3%dm", rand() % 2, rand() % 8); t = b; break;
         }
         all += t;
         a.feed(t); c.feed(p.text(t));
      }
      std::string end = "\x1b[1;1H";                                    /* sends what still waits */
      a.feed(end); c.feed(p.text(end));
      for(int r = 1; r <= H; r++) for(int k = 1; k < W; k++) if(a.at(k, r) != c.at(k, r))      /* (the last column may be left out) */
      { printf("FAIL run %d row %d col %d: '%c' '%c'\n", run, r, k, a.at(k, r), c.at(k, r)); bad++; r = H; break; }
      if(c.x != 1 || c.y != 1) { printf("FAIL run %d cursor\n", run); bad++; }
   }
   printf("petscii: %s\n", bad ? "FAILED" : "PASSED");
   return bad != 0;
}
