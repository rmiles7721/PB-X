#include <vector>
#include <string>
#include "pbx_themes.hpp"
#include <string.h>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"

const int MAX_LANGUAGES = 20;

/* PB-X: a theme just picked goes into the user file at once (add-ons and
   other programs read it from there; it was only written at logoff) */
void
pbx_save_theme()
{
   if(user_recnr >= 0) user.write(FALSE);
}

void
select_language(char *data)
{
   // PB-X: "/NAME" picks language NAME.PBL directly (Mystic's "GE 14 /theme");
   //       "/NAME /ASK" asks first (the screen before it shows the theme)
   if(data && data[0] == '/' && data[1] && data[1] != ' ')
   {
      char name[9];
      int n = 0;
      for(char *p = data + 1; *p && *p != ' ' && n < 8; p++) name[n++] = *p;
      name[n] = '\0';
      if(strstr(data, "/ASK") || strstr(data, "/ask"))
      {
         io << S_ASK_SWITCH_THEME;
         if(io.ask(1) != TRUE) return;
      }
      if(!ReadLanguage(name))
      {
         LOG(1, "Language %s not found", name);
         if(!ReadLanguage(user.language[0] ? user.language : cfg.defaultLanguage))
            fatalerror("Error reading default language file");
         return;
      }
      strcpy(user.language, name);
      pbx_save_theme();
      readconfig();
      return;
   }

   if(data != NULL)
      io << "\n\f\n";

   io << S_SELECT_LANGUAGE_TITLE << "\n\n";

   FileName *languages = new FileName[20];

   PbxSettings st;
   st.load(syspath);
   std::vector<std::string> names = st.themes.empty() ? pbx_lang_names(syspath) : st.themes;   // PB-X: in the order of the list before the login

   int i = 0;   // PB-X: was declared in for()
   for(size_t k = 0; k < names.size() && i < 20; k++)
   {
      std::string nm = names[k];
      if(nm == "_DEFAULT" || nm.size() > 8)
         continue;

      File f(pbx_lang_pbl(syspath, nm.c_str()).c_str());

      if(f.opened())
      {
         LanguageFile lf;

         if(f.read(&lf , sizeof(LanguageFile)) != sizeof(LanguageFile))
            continue;

         if(!check_access(lf.level,lf.flags))
            continue;

         if(!lf.avail)
            continue;

         pbx_say((char *)S_LANGUAGE_ROW, { std::to_string(i+1), lf.name });

         languages[i++] = nm.c_str();
      }
   }

   io << '\n';
   if(data) pbx_say((char *)S_SELECT_THEME, { pb_curlang.name });     // PB-X: from a menu: Enter keeps the theme
   else     io << S_SELECT_LANGUAGE;                                  // sign-up: Enter = the default

   int num=0;

   io.read(num,2);

   if(num == 0)
      return;

   if(num >= 1 && num <= i)
   {
      if(data)
         io << "\n\n" << S_READING_LANGUAGE_FILE;

      if(!ReadLanguage( languages[num-1] ))
         if(!ReadLanguage( cfg.defaultLanguage ))
            fatalerror("Error reading default language file");

      strcpy(user.language,languages[num-1]);
      pbx_save_theme();

      readconfig();
   }
   else
   {
      if(num)
         io << "\n\n" << S_INVALID_ENTRY;
   }

   if(num && data)
      io << "\n\n" << S_PRESS_ENTER_TO_CONTINUE;

   delete [] languages;
}
