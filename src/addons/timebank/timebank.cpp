/*
 * timebank.cpp - PB-X add-on: the time bank.  Callers put minutes they don't need
 * away and take them out on another day.
 *
 *   TIMEBANK            the account, and D / W
 *   TIMEBANK DEPOSIT    put minutes in (Mystic's TD); TIMEBANK DEPOSIT 10: at once
 *   TIMEBANK WITHDRAW   take minutes out (Mystic's TW)
 *
 * The balance is in ProBoard's own user record (the time bank fields it always
 * had; display code |TB).  Limits: ADDONS\TIMEBANK\TIMEBANK.INI; words: its .LNG
 * files.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include <algorithm>
#include <ctime>

static long get(const char *w) { long v = 0; H->user_get(w, &v); return v; }

struct Bank
{
   AddonIni ini { "TIMEBANK" };
   AddonWords w { "TIMEBANK" };
   long maxBalance, maxIn, maxOut, keep, today;

   /* [TimeBank], or the [Level n] section nearest below the caller's level */
   long limit(const S& key, long def)
   {
      long v = ini.num("timebank/" + key, def), best = -1, level = H->user_level();
      for(auto& x : ini.m)
         if(x.first.compare(0, 6, "level ") == 0 && x.first.size() > key.size() && x.first.substr(x.first.find('/') + 1) == key)
         {
            long l = atol(x.first.c_str() + 6);
            if(l <= level && l > best && !x.second.empty()) { best = l; v = atol(x.second.c_str()); }
         }
      return v;
   }
   Bank()
   {
      maxBalance = std::min(32000L, limit("maxbalance", 240));
      maxIn = limit("maxdeposit", 60);
      maxOut = limit("maxwithdraw", 60);
      keep = std::max(1L, limit("keepleft", 5));
      time_t t = time(nullptr);
      struct tm *d = localtime(&t);
      today = (d->tm_year + 1900) * 10000L + (d->tm_mon + 1) * 100 + d->tm_mday;
   }
   long in()  { return get("bankdate") == today ? get("banktimein") : 0; }
   long out() { return get("bankdate") == today ? get("banktimeout") : 0; }
   long canIn()  { return std::max(0L, std::min({ get("timeleft") - keep, maxIn - in(), maxBalance - get("banktime") })); }
   long canOut() { return std::max(0L, std::min({ get("banktime"), maxOut - out(), 1440 - get("timeleft") })); }

   void account()
   {
      w.say("Account", { std::to_string(get("banktime")), std::to_string(maxBalance), std::to_string(get("timeleft")),
                         std::to_string(canIn()), std::to_string(canOut()) });
   }
   /* false: the caller has gone */
   bool move(bool deposit, S amount)
   {
      long most = deposit ? canIn() : canOut();
      if(most < 1)
      {
         const char *why = deposit ? (get("banktime") >= maxBalance ? "Full" : in() >= maxIn ? "NoMoreIn" : "NoTime")
                                   : (get("banktime") < 1 ? "Empty" : "NoMoreOut");
         w.say(why, { std::to_string(keep) });
         return true;
      }
      if(amount.empty())
      {
         char b[8];
         w.say(deposit ? "AskDeposit" : "AskWithdraw", { std::to_string(most) });
         if(H->get_line(b, 5) == -2) return false;
         amount = trim(b);
      }
      long n = atol(amount.c_str());
      if(n < 1) { w.say("Nothing"); return true; }
      if(n > most) { w.say("TooMuch", { std::to_string(most) }); return true; }
      /* what the day has already, before the date is set to today */
      long i = in(), o = out(), bal = get("banktime"), left = get("timeleft");
      H->user_set("banktime", deposit ? bal + n : bal - n);
      H->user_set("banktimein", deposit ? i + n : i);
      H->user_set("banktimeout", deposit ? o : o + n);
      H->user_set("bankdate", today);
      H->user_set("timeleft", deposit ? left - n : left + n);
      addon_log(S("time bank: ") + (deposit ? "deposit " : "withdrawal ") + std::to_string(n) + " minutes, balance " + std::to_string(get("banktime")));
      w.say(deposit ? "Deposited" : "Withdrawn", { std::to_string(n), std::to_string(get("banktime")), std::to_string(get("timeleft")) });
      return true;
   }
   int menu()
   {
      S keys = w.get("Keys");
      if(keys.size() < 3) keys = "DWQ";
      for(;;)
      {
         account();
         w.say("Menu");
         int k;
         size_t at;
         do
         {
            k = H->get_key(-1);
            if(k == -2) return 0;
            at = k == 13 || k == 27 ? 2 : keys.find(char(toupper(k)));
         }
         while(at == S::npos || at > 2);
         H->write((S(1, keys[at]) + "\r\n").c_str());
         if(at == 2) return 0;
         if(!move(at == 0, "")) return 0;
      }
   }
};

static int PBX_ADDON_CALL
a_run(const char *args)
{
   if(!H->write || H->user_record() < 0) return 1;
   try
   {
      Bank b;
      S a = lower(trim(args ? args : "")), n;
      size_t sp = a.find(' ');
      if(sp != S::npos) { n = trim(a.substr(sp)); a.resize(sp); }
      if(a.empty()) return b.menu();
      if(a == "deposit" || a == "withdraw")
      {
         if(n.empty()) b.account();
         if(b.move(a == "deposit", n)) addon_prompt(PROMPT_PRESS_ENTER);
         return 0;
      }
      addon_log("TIMEBANK: \"" + a.substr(0, 40) + "\" is not DEPOSIT or WITHDRAW");
   }
   catch(...) { addon_log("TIMEBANK: ended by an error"); }
   return 1;
}
static int PBX_ADDON_CALL a_load(const PbxHost *h) { ADDON_NEEDS_NEW("TIMEBANK") H = h; return 0; }
static const PbxAddon g_addon = { PBX_ADDON_API, sizeof(PbxAddon), "TIMEBANK", "1.0", "Time bank: save minutes for another day", a_load, NULL, NULL, NULL, NULL, a_run };
extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
