/*
 * qwkpack.hpp - QWK packets: messages to records and back, for pbxqwk
 * (networking) and the callers' mail packets (addons/qwkmenu/qwkcaller.cpp).  Included
 * once in each; the file before it has S (std::string), trim(), lower(),
 * yes(), say() and QWK_CP437().
 */
#pragma once

struct QMsg
{
   int  conf = 0;
   bool priv = false;
   S    to, from, subj, id, reply, via, tz;
   struct tm when;
   std::vector<S> text;
};
static S pad(S s, size_t n) { for(char& c : s) if((unsigned char)c < 32) c = ' '; s.resize(n, ' '); return s; }
static S field(const S& b, size_t at, size_t n)
{
   S s = b.substr(at, n);
   size_t z = s.find('\0'); if(z != S::npos) s.resize(z);
   return trim(s);
}

/* one message as records; rep: the "number" field is the conference (REP) */
static S packMsg(const QMsg& m, long number, long logical, bool rep)
{
   S t;
   auto line = [&](S l) { for(char& c : l) { if(c == char(0xE3)) c = 'p'; if(c == 0 || c == '\r' || c == '\n') c = ' '; } t += l; t += char(0xE3); };
   if(!m.via.empty()) line("@VIA: " + m.via);
   if(!m.id.empty())    line("@MSGID: " + m.id);
   if(!m.reply.empty()) line("@REPLY: " + m.reply);
   if(!m.tz.empty())    line("@TZ: " + m.tz);
   bool longF = false;
   if(m.to.size() > 25)   { line("To: " + m.to); longF = true; }
   if(m.from.size() > 25) { line("From: " + m.from); longF = true; }
   if(m.subj.size() > 25) { line("Subject: " + m.subj); longF = true; }
   if(longF) line("");
   for(const S& l : m.text) line(l);
   t.resize((t.size() + 127) / 128 * 128, ' ');
   char b[40];
   S h = S(1, m.priv ? '*' : ' ');
   snprintf(b, sizeof b, "%-7ld", rep ? long(m.conf) : number % 10000000); h += b;
   snprintf(b, sizeof b, "%02d-%02d-%02d%02d:%02d", m.when.tm_mon + 1, m.when.tm_mday, m.when.tm_year % 100, m.when.tm_hour, m.when.tm_min); h += b;
   h += pad(m.to, 25) + pad(m.from, 25) + pad(m.subj, 25) + S(12, ' ') + S(8, ' ');
   snprintf(b, sizeof b, "%-6lu", (unsigned long)(t.size() / 128 + 1)); h += b;
   h += char(0xE1); h += char(m.conf & 255); h += char(m.conf >> 8 & 255);
   h += char(logical & 255); h += char(logical >> 8 & 255); h += '*';          /* '*': has a network tagline */
   return h + t;
}

/* Synchronet's HEADERS.DAT: [hex offset] sections with the full header */
static std::map<size_t, std::map<S, S>> parseHeaders(const S& d)
{
   std::map<size_t, std::map<S, S>> r;
   size_t a = 0, sec = 0; bool in = false;
   while(a < d.size())
   {
      size_t e = d.find('\n', a);
      S l = d.substr(a, e == S::npos ? S::npos : e - a);
      a = e == S::npos ? d.size() : e + 1;
      if(!l.empty() && l.back() == '\r') l.pop_back();
      if(!l.empty() && l[0] == '[') { sec = strtoul(l.c_str() + 1, nullptr, 16); in = true; continue; }
      size_t c = l.find_first_of(":=");
      if(in && c != S::npos) r[sec].emplace(lower(trim(l.substr(0, c))), trim(l.substr(c + 1)));
   }
   return r;
}

static std::vector<QMsg> unpack(const S& dat, const S& headers, bool rep)
{
   std::vector<QMsg> v;
   auto hd = parseHeaders(headers);
   for(size_t p = 128; p + 128 <= dat.size(); )
   {
      S h = dat.substr(p, 128);
      long blocks = atol(field(h, 116, 6).c_str());
      if(blocks < 1 || blocks > 8192 || p + size_t(blocks) * 128 > dat.size())
      {
         if(field(h, 0, 128).empty() || h.find_first_not_of('\0') == S::npos) { p += 128; continue; }
         say("!the packet is damaged at byte %lu - the rest is skipped", (unsigned long)p);
         break;
      }
      QMsg m;
      m.conf = (unsigned char)h[123] | (unsigned char)h[124] << 8;
      if(rep) { S n = field(h, 1, 7); if(!n.empty() && n.find_first_not_of("0123456789") == S::npos) m.conf = atoi(n.c_str()); }
      m.priv = strchr("*+~`", h[0]) != nullptr && h[0];
      m.to = field(h, 21, 25); m.from = field(h, 46, 25); m.subj = field(h, 71, 25);
      memset(&m.when, 0, sizeof m.when);
      int mo = 1, da = 1, yr = 0, ho = 0, mi = 0;
      sscanf(field(h, 8, 8).c_str(), "%d%*c%d%*c%d", &mo, &da, &yr);
      sscanf(field(h, 16, 5).c_str(), "%d:%d", &ho, &mi);
      m.when.tm_mon = std::max(1, std::min(12, mo)) - 1; m.when.tm_mday = std::max(1, std::min(31, da));
      m.when.tm_year = yr < 70 ? yr + 100 : yr; m.when.tm_hour = std::max(0, std::min(23, ho)); m.when.tm_min = std::max(0, std::min(59, mi));
      bool active = (unsigned char)h[122] != 0xE2;
      S body = dat.substr(p + 128, size_t(blocks - 1) * 128);
      while(!body.empty() && (body.back() == ' ' || body.back() == '\0')) body.pop_back();
      bool head = true, qwke = false;
      size_t a = 0;
      while(a < body.size())
      {
         size_t e = body.find(char(0xE3), a);
         S l = body.substr(a, e == S::npos ? S::npos : e - a);
         a = e == S::npos ? body.size() : e + 1;
         l.erase(std::remove_if(l.begin(), l.end(), [](char c) { return c == '\r' || c == '\n' || c == 0; }), l.end());
         if(head)
         {
            auto is = [&](const char *k, S& to) { size_t n = strlen(k); if(strncasecmp(l.c_str(), k, n)) return false; to = trim(l.substr(n)); return true; };
            S skip;
            if(is("@VIA:", m.via) || is("@MSGID:", m.id) || is("@REPLY:", m.reply) || is("@TZ:", m.tz)) continue;
            if(l.size() > 2 && l[0] == '@' && isalpha((unsigned char)l[1]) && l.find(':') != S::npos && l.find(':') < 14 && l.find(' ') > l.find(':')) continue;
            if(is("To:", m.to) || is("From:", m.from) || is("Subject:", m.subj)) { qwke = true; continue; }
            head = false;
            if(qwke && trim(l).empty()) continue;
         }
         m.text.push_back(l);
      }
      auto it = hd.find(p);
      if(it != hd.end())
      {
         auto& f = it->second;
         bool u8 = f.count("utf8") && yes(f["utf8"], false);
         auto take = [&](const char *k, S& to) { auto x = f.find(k); if(x != f.end() && !x->second.empty()) to = u8 ? QWK_CP437(x->second) : x->second; };
         take("subject", m.subj); take("to", m.to); take("sender", m.from); take("message-id", m.id); take("in-reply-to", m.reply);
         if(u8) for(S& l : m.text) l = QWK_CP437(l);
      }
      while(!m.text.empty() && trim(m.text.back()).empty()) m.text.pop_back();
      if(active) v.push_back(m);
      p += size_t(blocks) * 128;
   }
   return v;
}

#ifndef QWK_NO_BOARD
/* a stored message */
static bool readStored(Message& m, QMsg& q)
{
   S all; char buf[4096];
   for(long off = 0; ; ) { word n = m.readText(buf, off, sizeof buf); if(!n) break; all.append(buf, n); off += n; if(all.size() > 900000) break; }
   S cur;
   auto end = [&]() {
      if((cur.empty() || cur[0] != 1) && cur.compare(0, 8, "SEEN-BY:")) q.text.push_back(cur);
      cur.clear();
   };
   for(char c : all) { if(c == '\r') end(); else if(c == '\n' || (unsigned char)c == 0x8D) continue; else cur += c; }
   if(!cur.empty()) end();
   while(!q.text.empty() && trim(q.text.back()).empty()) q.text.pop_back();
   q.to = trim(m.to); q.from = trim(m.from); q.subj = trim(m.subj);
   memset(&q.when, 0, sizeof q.when);
   q.when.tm_year = m.postDate.year() - 1900; q.when.tm_mon = m.postDate.month() - 1; q.when.tm_mday = m.postDate.day();
   q.when.tm_hour = m.postTime.hour(); q.when.tm_min = m.postTime[1];
   return true;
}
#endif
