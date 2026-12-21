/*
 * cputest.c - exercise the 16-bit CPU core.
 *
 * Built twice: natively (gcc) and as a 16-bit DOS program (Open Watcom,
 * large model) that runs on PB-X's CPU (src/pex/cpu86).  Both must print
 * the same lines.  Only plain C: no C library calls in the 16-bit build.
 */
#ifdef __WATCOMC__
  typedef long           i32;
  typedef unsigned long  u32;
  typedef int            i16;
  typedef unsigned int   u16;
  extern void dos_putc(char c);
  #pragma aux dos_putc = "mov ah,2" "int 21h" parm [dl] modify [ax];
  #define FAR __far
#else
  #include <stdio.h>
  #include <stdint.h>
  typedef int32_t  i32;
  typedef uint32_t u32;
  typedef int16_t  i16;
  typedef uint16_t u16;
  static void dos_putc(char c) { putchar(c); }
  #define FAR
#endif

typedef unsigned char u8;
typedef signed char   i8;

static void puts_(const char *s) { while(*s) dos_putc(*s++); }

static void hex(u32 v, int digits)
{
   static const char h[] = "0123456789ABCDEF";
   int i;
   for(i = digits - 1; i >= 0; i--) dos_putc(h[(v >> (i * 4)) & 15]);
}

static void dec(i32 v)
{
   char buf[12];
   int  n = 0;
   u32  u;
   if(v < 0) { dos_putc('-'); u = (u32)(-(v + 1)) + 1; } else u = (u32)v;
   do { buf[n++] = (char)('0' + (int)(u % 10)); u /= 10; } while(u);
   while(n) dos_putc(buf[--n]);
}

static void line(const char *name, u32 v) { puts_(name); dos_putc('='); hex(v, 8); dos_putc('\r'); dos_putc('\n'); }
static void lined(const char *name, i32 v) { puts_(name); dos_putc('='); dec(v); dos_putc('\r'); dos_putc('\n'); }

static i16 fib(i16 n) { return n < 2 ? n : (i16)(fib((i16)(n - 1)) + fib((i16)(n - 2))); }

static u32 crc32(const u8 FAR *p, u16 n)
{
   u32 c = 0xFFFFFFFFUL;
   u16 i;
   int k;
   for(i = 0; i < n; i++)
   {
      c ^= p[i];
      for(k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320UL & (u32)(-(i32)(c & 1)));
   }
   return ~c;
}

struct rec { i16 a; u8 b; i32 c; char name[9]; };

static int cmp_rec(const struct rec *x, const struct rec *y)
{
   if(x->c != y->c) return x->c < y->c ? -1 : 1;
   return x->a - y->a;
}

static u8 big[3000];

int test_main(void)
{
   u16 i, j;
   i16 s;
   u32 acc = 0;
   struct rec r[8];
   char str[48];
   const char *msg = "The quick brown fox jumps over the lazy dog";

   /* 16-bit arithmetic: signed/unsigned div, mod, mul, shifts */
   acc = 0;
   for(i = 1; i < 300; i++)
   {
      u16 a = (u16)(i * 2654u + 17u);
      i16 b = (i16)(a ^ 0x5A5Au);
      acc = acc * 31u + (u16)(a / i) + (u16)(a % (i + 3u)) + (u16)(b / (i16)(i - 150 ? i - 150 : 7));
      acc += (u32)(u16)(b % 13) + (u16)(a >> (i & 15)) + (u16)(b >> (i & 7)) + (u16)(a << (i & 15));
   }
   line("arith16", acc);

   /* 32-bit arithmetic */
   {
      i32 x = 123456789L, y = -987654L;
      u32 ux = 0xDEADBEEFUL;
      for(i = 0; i < 100; i++)
      {
         x = x * 7 + y / (i32)(i + 1) - (x >> 3);
         y = y ^ (x << (i & 15));
         ux = (ux >> 5) | (ux << 27);
         ux += (u32)x % 1000003UL;
      }
      line("arith32x", (u32)x);
      line("arith32y", (u32)y);
      line("arith32u", ux);
      lined("dec_neg", -2147483647L - 1);
      lined("dec_div", (i32)-1234567L / 89);
      lined("dec_mod", (i32)-1234567L % 89);
   }

   /* 8-bit values and sign extension */
   {
      i8  c = -100; u8 d = 200;
      acc = 0;
      for(i = 0; i < 50; i++) { c = (i8)(c + 7); d = (u8)(d * 3 + 1); acc = acc * 3 + (u32)(i32)c + d; }
      line("bytes", acc);
   }

   /* recursion */
   lined("fib20", fib(20));

   /* memory: big array, CRC-32 */
   for(i = 0; i < sizeof big; i++) big[i] = (u8)(i * 7 + (i >> 3));
   line("crc_big", crc32(big, sizeof big));
   line("crc_msg", crc32((const u8 FAR *)msg, 43));

   /* string copy / compare */
   for(i = 0; msg[i]; i++) str[i] = msg[i];
   str[i] = 0;
   for(i = 0, j = 0; str[i]; i++) if(str[i] == 'o') j++;
   lined("count_o", j);

   /* structs + insertion sort */
   for(i = 0; i < 8; i++)
   {
      r[i].a = (i16)(i * 37 % 11);
      r[i].b = (u8)i;
      r[i].c = (i32)((i * 7919L) % 13) - 6;
      for(j = 0; j < 8; j++) r[i].name[j] = (char)('A' + (i + j) % 26);
      r[i].name[8] = 0;
   }
   for(i = 1; i < 8; i++)
   {
      struct rec t = r[i];
      s = (i16)(i - 1);
      while(s >= 0 && cmp_rec(&r[s], &t) > 0) { r[s + 1] = r[s]; s--; }
      r[s + 1] = t;
   }
   acc = 0;
   for(i = 0; i < 8; i++) acc = acc * 131 + (u32)(i32)r[i].c * 17 + (u32)r[i].a + r[i].b + (u8)r[i].name[i];
   line("sort", acc);

   /* switch (jump table) */
   acc = 0;
   for(i = 0; i < 40; i++)
      switch(i % 9)
      {
         case 0: acc += 1; break;     case 1: acc += 10; break;
         case 2: acc *= 3; break;     case 3: acc ^= 0x55; break;
         case 4: acc -= 7; break;     case 5: acc <<= 1; break;
         case 6: acc >>= 1; break;    case 7: acc |= 0x100; break;
         default: acc = ~acc; break;
      }
   line("switch", acc);

   /* comparisons signed/unsigned */
   acc = 0;
   for(s = -20; s < 20; s++)
   {
      u16 us = (u16)s;
      if(s < 3)  acc += 1;
      if(us < 3) acc += 2;
      if(s > -5 && s <= 7) acc += 4;
      acc <<= 1;
   }
   line("compare", acc);

   puts_("done\r\n");
   return 0;
}

#ifndef __WATCOMC__
int main(void) { return test_main(); }
#endif
