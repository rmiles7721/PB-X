#include "pbx_newscfg.hpp"
#include "pbx_settings.hpp"
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <strings.h>

static std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

static bool
yes(const std::string& v, bool def)
{
   std::string t = trim(v);
   if(t.empty()) return def;
   return strchr("YyTt1", t[0]) != nullptr || strcasecmp(t.c_str(), "on") == 0;
}

static std::string yn(bool b) { return b ? "Yes" : "No"; }

bool
NewsLinkCfg::parse(const std::string& in)
{
   std::vector<std::string> w;
   std::string line = trim(in);
   size_t p = 0;
   while(p < line.size())
   {
      while(p < line.size() && isspace((unsigned char)line[p])) p++;
      size_t e = p;
      while(e < line.size() && !isspace((unsigned char)line[e])) e++;
      if(e > p) w.push_back(line.substr(p, e - p));
      p = e;
   }
   if(w.size() < 2) return false;
   area  = atoi(w[0].c_str());
   group = w[1];
   flags = w.size() > 2 && w[2] != "-" ? w[2] : "";
   attachDir = w.size() > 3 ? w[3] : "";
   return area > 0;
}

std::string
NewsLinkCfg::line() const
{
   std::string s = std::to_string(area) + " " + group;
   if(!flags.empty() || !attachDir.empty()) s += " " + (flags.empty() ? std::string("-") : flags);
   if(!attachDir.empty()) s += " " + attachDir;
   return s;
}

static const char *SRV = "News Server ";

static void
readServer(const PbxSettings& st, const char *sec, NewsServerCfg& s)
{
   s.name     = trim(st.get(sec, "Name"));
   s.server   = trim(st.get(sec, "Server"));
   s.port     = atoi(st.get(sec, "Port", "0").c_str());
   s.tls      = yes(st.get(sec, "TLS"), false);
   s.user     = trim(st.get(sec, "User"));
   s.pass     = trim(st.get(sec, "Password"));
   s.readerMode = yes(st.get(sec, "ReaderMode"), true);
   s.verify   = yes(st.get(sec, "VerifyCert"), false);
   s.caFile   = trim(st.get(sec, "CAFile"));
   s.disabled = yes(st.get(sec, "Disabled"), false);
   for(const std::string& l : st.getAll(sec, "Area"))
   {
      NewsLinkCfg k;
      if(k.parse(l)) s.links.push_back(k);
   }
}

void
NewsCfgAll::load(const PbxSettings& st)
{
   hostname    = trim(st.get("News", "Hostname"));
   org         = trim(st.get("News", "Organization"));
   tagline     = st.get("News", "Tagline");
   flags       = trim(st.get("News", "Flags"));
   firstImport = atoi(st.get("News", "FirstImport", "100").c_str());
   maxGroups   = atoi(st.get("News", "MaxNewsgroups", "5").c_str());
   timeout     = atoi(st.get("News", "Timeout", "60").c_str());
   disabled    = yes(st.get("News", "Disabled"), false);
   hideBinaryGroups = yes(st.get("News", "HideBinaryGroups"), false);
   ignoreBinaries   = yes(st.get("News", "IgnoreBinaries"), false);
   servers.clear();

   /* [News Server N], in number order */
   std::vector<std::pair<int, std::string>> secs;
   for(const std::string& s : st.sections())
      if(strncasecmp(s.c_str(), SRV, strlen(SRV)) == 0)
         secs.push_back({ atoi(s.c_str() + strlen(SRV)), s });
   for(size_t i = 1; i < secs.size(); i++)
      for(size_t k = i; k > 0 && secs[k].first < secs[k - 1].first; k--) std::swap(secs[k], secs[k - 1]);
   for(auto& p : secs)
   {
      NewsServerCfg s;
      readServer(st, p.second.c_str(), s);
      servers.push_back(s);
   }

   /* the old layout: one server straight in [News] */
   if(servers.empty() && (!trim(st.get("News", "Server")).empty() || !st.getAll("News", "Area").empty()))
   {
      NewsServerCfg s;
      readServer(st, "News", s);
      s.disabled = false;                     /* [News] Disabled is the general switch */
      servers.push_back(s);
   }
}

void
NewsCfgAll::save(PbxSettings& st) const
{
   st.set("News", "Hostname", hostname);
   st.set("News", "Organization", org);
   st.set("News", "Tagline", tagline);
   st.set("News", "Flags", flags);
   st.set("News", "FirstImport", std::to_string(firstImport < 0 ? 0 : firstImport));
   st.set("News", "MaxNewsgroups", std::to_string(maxGroups < 0 ? 0 : maxGroups));
   st.set("News", "Timeout", std::to_string(timeout < 5 ? 5 : timeout));
   st.set("News", "Disabled", yn(disabled));
   st.set("News", "HideBinaryGroups", yn(hideBinaryGroups));
   st.set("News", "IgnoreBinaries", yn(ignoreBinaries));
   /* the old single-server keys move to [News Server 1] */
   for(const char *k : { "Server", "Port", "TLS", "User", "Password", "ReaderMode", "VerifyCert", "CAFile", "Area" })
      st.remove("News", k);
   for(const std::string& s : st.sections())
      if(strncasecmp(s.c_str(), SRV, strlen(SRV)) == 0) st.removeSection(s.c_str());
   for(size_t i = 0; i < servers.size(); i++)
   {
      const NewsServerCfg& s = servers[i];
      std::string sec = SRV + std::to_string(i + 1);
      const char *c = sec.c_str();
      st.set(c, "Name", s.name);
      st.set(c, "Server", s.server);
      st.set(c, "Port", s.port > 0 ? std::to_string(s.port) : std::string("0"));
      st.set(c, "TLS", yn(s.tls));
      st.set(c, "User", s.user);
      st.set(c, "Password", s.pass);
      st.set(c, "ReaderMode", yn(s.readerMode));
      st.set(c, "VerifyCert", yn(s.verify));
      st.set(c, "CAFile", s.caFile);
      st.set(c, "Disabled", yn(s.disabled));
      std::vector<std::string> l;
      for(const NewsLinkCfg& k : s.links) l.push_back(k.line());
      st.setAll(c, "Area", l);
   }
}

/* alt.binaries.x, de.alt.binaries.y, alt.binary.z ... : a name part "binaries" or "binary" */
bool
NewsCfgAll::isBinaryGroup(const std::string& name)
{
   size_t p = 0;
   while(p <= name.size())
   {
      size_t e = name.find('.', p);
      if(e == std::string::npos) e = name.size();
      std::string part = name.substr(p, e - p);
      if(strcasecmp(part.c_str(), "binaries") == 0 || strcasecmp(part.c_str(), "binary") == 0) return true;
      p = e + 1;
   }
   return false;
}
