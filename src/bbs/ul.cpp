#define Use_LinkedList

#include <dir.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include <io.h>
#include <ctype.h>
#include <string>
#include <vector>
#include "pbx_desc.hpp"
#include "proboard.hpp"
#include "pbx_hooks.hpp"
#include "pbx_msgc.hpp"
#include "pbx_prompt.hpp"
#include "pbx_upload.hpp"
#include "pbx_hold.hpp"
#include <map>
#include <chrono>
#include <thread>
#include "session.hpp"


       bool file_in_index(FileName fn);
       bool check_dszlog(protocol& p , LinkedList<String>& downloads , LinkedList<String>& uploads);

void process_uploads(protocol& p , char *dir , LinkedList<String>& uploads , bool pvt , bool ask_desc ,  bool no_log ,  bool quiet_dl ,  String extra_log );

static char oldpath[70]="";

static char env_buf[1100];            // PB-X: was 80, host paths are longer

// PB-X: a path as this system names it, for what external protocols see
static String
host(const char *dos)
{
   char b[1024];
   pbx_host_path(dos, b, sizeof b);
   return String(b);
}

static void
pushdir(char *p)
{
   char path[65];
   unsigned disk;

   strcpy(path,p);
   getcwd(oldpath,sizeof oldpath);    // PB-X: was 69 for a 65-byte buffer
   (void)disk;

   if(path[strlen(path)-1]=='\\')
      path[strlen(path)-1]=0;

   pbx_chdir(path);                   // PB-X: drive + directory, DOS path mapped
}

static void
popdir()
{
   pbx_chdir(oldpath);                // PB-X: oldpath is a real (host) path
}


/* PB-X: a Zmodem sender ends with the letters "OO" (over and out).  The program
   that received the file doesn't wait for them, so they came in as typing and
   were the start of the file's description.  Anything else is kept. */
void
pbx_zmodem_goodbye(const char *command)
{
   std::string c = std::string(command) + ' ';
   for(char& x : c) x = char(tolower((unsigned char)x));
   if(c.find(" rz ") == std::string::npos || !pbx_session_console) return;

   char got[3] = "";
   int  n = 0;
   auto start = std::chrono::steady_clock::now();
   while(n < 2 && pbx_session_console->carrier() && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(2000))
   {
      if(!pbx_session_console->keyReady()) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }
      int k = pbx_session_console->readKey();
      if(k <= 0) break;
      got[n++] = char(k);
      if(toupper(k) != 'O') { io.inputbuffer.parse(got); return; }
   }
}

void
upload(char *data)
{
   bool     private_download = FALSE;
   bool     no_input         = FALSE;
   bool     quiet_download   = FALSE;
   bool     no_log           = FALSE;
   bool     ask_description  = TRUE;
   char     protocol_key     = '\0';
   char     filename[13]     = "";
   FileName extra_log;
   protocol p;
   int      i,npara;
   String   param[20];
   char     uploadpath[80];

   adjust_limits();

   strcpy(uploadpath , cfg.uploadpath);

   npara = parse_data(data,param);           // Parse command line

   for(i=0 ; i<npara ; i++)
   {
      if(param[i][0]=='/')
         switch(toupper(param[i][1]))
         {
            case 'F': strncpy(filename,&param[i][3],12);
                      filename[12] = '\0';
                      no_input         = TRUE;
                      break;
            case 'P': private_download = TRUE;
                      no_input         = TRUE;
                      strcpy(uploadpath , cfg.pvtuploadpath);
                      break;
            case 'K': protocol_key = param[i][3];
                      break;
            case 'Q': quiet_download = TRUE;
                      ask_description = FALSE;
                      break;
            case 'N': no_log = TRUE;
                      break;
            case 'L': extra_log = &param[i][3];
                      break;
            case 'D': ask_description = FALSE;
                      break;
         }
      else
      {
         strcpy(uploadpath , param[i]);
      }
   }

   append_backspace(uploadpath);
   strupr(uploadpath);

   if(!no_log)
      LOG(2,"Upload menu");

   if(!quiet_download)
      io << "\n\f" << S_UPLOAD_TITLE << "\n\n";

   if(dos_getdiskfreespace(uploadpath[0]-'A'+1)<(1024L*cfg.uploadspace))
   {
      io << "\n\n" << S_NOT_ENOUGH_FREE_DISK_SPACE << "\n\n"
         << S_PRESS_ENTER_TO_CONTINUE;

      return;
   }

   if(timer.left()<10 && time_removed>0 && !quiet_download)
   {
      io << S_NO_UPLOAD_DUE_TO_EVENT << "\n\n"
         << S_PRESS_ENTER_TO_CONTINUE;

      return;
   }

   if(!select_protocol(p,protocol_key)) return;

   if(!(p.flags&PROT_BATCH) && !no_input)
   {
      io << "\n\n" << S_FILE_TO_UPLOAD;

      io.read(filename,12,READMODE_UPALL);

      if(!*filename || strchr(filename,':') || strchr(filename,'\\'))
         return;

      io << '\n';
   }

   String command;

   if(p.ulcom[0] != '@')
      command << "*N*Q";

   for(i=0;i<strlen(p.ulcom);i++)
      if(p.ulcom[i] != '#')
      {
         command << p.ulcom[i];
      }
      else
      {
         String up = (char *)uploadpath;                // PB-X: host path

         if(!(p.flags&PROT_BATCH)) up << filename;

         command << (char *)host(up);
      }

   if(!quiet_download)
   {
      io << '\n' << S_UPLOAD_START_PROMPT;

      char k = wait_language_hotkeys(K_UPLOAD_START_PROMPT);

      if(k==1) return;

      io << "\n\n" << S_READY_TO_UPLOAD_FILES << '\xFF';
   }

   sprintf(env_buf,"DSZLOG=%s",(char *)host(form("%s%s",mypath,p.logfile)));   // PB-X: host path

   putenv(env_buf);

   timer.suspend();

   pushdir(uploadpath);

   if(command[0]=='@')
   {
      run_sdkfile(replace_stringvars(&command[1]));
   }
   else
   {
      pbx_file_transfer = true;               // PB-X: every byte as it is, for a PETSCII caller too
      shell(shell_vars(command));
      pbx_file_transfer = false;
      pbx_zmodem_goodbye((char *)command);
   }

   popdir();

   timer.restart();

   LinkedList<String> downloads , uploads;

   check_dszlog(p , downloads , uploads);

   if(!uploads.count())
   {
      if(!quiet_download)
      {
         io << "\n\n" << S_NO_FILES_RECEIVED << "\n\n"
            << S_PRESS_ENTER_TO_CONTINUE;
      }

      return;
   }

   process_uploads(p,uploadpath,uploads,private_download,ask_description,no_log,quiet_download,extra_log);

   if(!quiet_download)
      io << '\n' << S_PRESS_ENTER_TO_CONTINUE;
}


void
process_uploads(protocol& p , char *dir , LinkedList<String>& uploads , bool pvt ,
                                                                        bool ask_desc ,
                                                                        bool no_log ,
                                                                        bool quiet_dl ,
                                                                        String extra_log
                                                                       )
{
   long total_bytes = 0;
   int  total_files = 0;
   String uploadpath(dir);

   /* PB-X: new files wait for approval ([Uploads] Approval), but not mail
      attachments and packets (/D /N) and not from who may approve them */
   PbxHoldCfg hold = pbx_hold_cfg();
   hold.on = hold.on && !pvt && !(no_log && !ask_desc);
   bool holdThis = hold.on && user.level < hold.level;
   std::map<std::string, PbxHeld> held;
   auto keep = [&](const char *name, const std::string& why)     /* why: it failed a scan */
   {
      PbxHeld h;
      h.name = name;
      h.dir = (char *)uploadpath;
      if(h.dir.empty() || h.dir[h.dir.size() - 1] != '\\') h.dir += '\\';
      h.list = h.dir + "FILES.BBS";
      h.user = user.name;
      h.failed = why;
      char hp[1024];
      pbx_host_path((h.dir + name).c_str(), hp, sizeof hp);
#ifndef _WIN32
      pbx_resolve_case(hp, sizeof hp);
#endif
      if(!why.empty()) return pbx_scan_failed(h, hp, hold.on);
      if(!pbx_hold_add(h, hp)) return false;
      held[name] = h;
      return true;
   };

   bool dupes_found = FALSE;

   if(!quiet_dl)
      io << "\n\n" << S_CHECKING_UPLOADS << "\n\xFF";

   for( uploads.rewind() ; !uploads.eol() ; uploads++ )      // PB-X: no name that means something to a command line
      uploads.get() = pbx_safe_upload( uploadpath , (char *)uploads.get() ).c_str();

   for( uploads.rewind() ; !uploads.eol() ; )
   {
      FileName fn( uploadpath , uploads.get() );

      fn.upperCase();

      FileName fullfn(fn);

      DirScan scan(fullfn);

      if(!int(scan))
      {
         uploads.remove();

         continue;
      }

      fn.stripPath();

      if(!quiet_dl)
         io << '\n' << S_FILE_RECEIVED((char *)fn) << '\xFF';

      Date date(TODAY);
      Time time(NOW);

      File ul_log;

      if(!no_log)
      {
         ul_log.open(FileName(syspath,"UPLOAD.LOG"),fmode_text | fmode_append | fmode_write | fmode_copen);

         ul_log.printf("%02d-%s-%02d %02d:%02d:%02d Upload of %-13s by %s\n",date[0],
                                                   pbx_log_month(date[1]),
                                                   date[2] % 100,
                                                   time[0],time[1],time[2],
                                                   (char *)fn,user.name);
         ul_log.close();
      }

      if(extra_log.len())
      {
         ul_log.open(extra_log,fmode_text | fmode_append | fmode_write | fmode_copen);
         ul_log.printf("U 0 %s %ld NO\n",(char *)fullfn,scan.size());
         ul_log.close();
      }

      if(!pvt && cfg.checkdupes && file_in_index(fn) && !quiet_dl)
      {
         dupes_found = TRUE;

         if(cfg.killdupes)
         {
            unlink(fullfn);

            io << S_DUPLICATE_UPLOAD_REMOVED;
         }
         else
         {
            io << S_DUPLICATE_UPLOAD;
         }

         LOG(1,"Upload-%c %s (DUPE)",p.key,(char *)fn);

         uploads.remove();
      }
      else
      {
         if(!no_log)
         {
            if(pvt)
               LOG(1,"Upload-%c %s (Personal)",p.key,(char *)fn);
            else
               LOG(1,"Upload-%c %s",p.key,(char *)fn);
         }

         total_files++;
         total_bytes += scan.size();

         uploads++;
      }
   }

   bool scanned = !pbx_no_scan((char *)uploadpath);           // PB-X: "Virus Scan" of the file area

   for(uploads.rewind() ; scanned && !uploads.eol(); )        // PB-X: ClamAV (PBX.INI [Uploads])
   {
      FileName curfile(uploadpath,uploads.get());
      std::string virus;
      int v = pbx_virus_scan(curfile,virus);

      if(!v) { uploads++; continue; }

      DirScan scan(curfile);
      total_files--;
      total_bytes -= scan.size();

      if(v > 0)
         pbx_say((char *)S_UL_VIRUS, { (char *)uploads.get(), virus });
      else
         pbx_say((char *)S_UL_NOSCAN, { (char *)uploads.get() });

      keep((char *)uploads.get(), v > 0 ? virus : std::string("not scanned"));

      uploads.remove();
   }

   if(scanned && cfg.virScanCommand[0])
   {
      LinkedList<FileName> failed_files;

      io << "\n\n" << S_SCANNING_UPLOADS;

      for(uploads.rewind() ; !uploads.eol(); )
      {
         FileName curfile(uploadpath,uploads.get());

         DirScan scan(curfile);

         String cmd     = String("*Q*N") + cfg.virScanCommand;

         cmd.replace("@<FILE>@",curfile);

         shell(shell_vars(cmd));

         if(   (cfg.virScanType && !access(cfg.virScanSemaphore,0))
            || (!cfg.virScanType && returnvalue)
           )
         {
            LOG(1,"File '%s' rejected by upload scanner",(char *)curfile);

            keep((char *)uploads.get(), "upload scanner");

            uploads.remove();

            failed_files.add(curfile);

            total_files--;
            total_bytes -= scan.size();
         }
         else
         {
            uploads++;
         }
      }

      if(failed_files.count())
      {
         io << "\n\n" << S_FOLLOWING_FILES_REJECTED << "\n\n";

         for(failed_files.rewind() ; !failed_files.eol() ; failed_files++)
         {
            FileName fn = failed_files.get();

            fn.stripPath();

            io << "     " << (char *)fn << '\n';
         }

         io << '\n' << S_PRESS_ENTER_TO_CONTINUE;
      }
   }


   if(holdThis)                                              // PB-X: out of the folder before a question is asked
      for(uploads.rewind() ; !uploads.eol(); )
      {
         std::string n = (char *)uploads.get();
         if(keep(n.c_str(), "")) { uploads++; continue; }
         total_files--;                                       /* never in sight without approval */
         unlink(FileName(uploadpath, uploads.get()));
         uploads.remove();
      }

   if(total_files)
   {
      if(!pvt)
      {
         user.numUploads += total_files;
         user.kbUploaded += int(total_bytes/1024L);

         if(!quiet_dl)
            io << "\n\n" << S_X_FILES_UPLOADED(form("%d",total_files),form("%ld",total_bytes/1024L)) << '\n';
      }
   }
   else
   {
      if(!quiet_dl)
         io << "\n\n" << S_NO_FILES_UPLOADED << '\n';

      return;
   }

   if(!ask_desc)
   {
      if(!quiet_dl) for(auto& h : held) pbx_say((char *)S_UL_HELD, { h.first });
      return;
   }

   if(dupes_found && !quiet_dl) showansascrip("DUPESFND");

   if(!pvt && uploads.count())
      io << '\n'
         << S_PLEASE_ENTER_UPLOAD_DESCRIPTIONS
         << "\n\n";

   for(uploads.rewind() ; !uploads.eol(); uploads++)
   {
      io.clearinput();

      if(pvt)
      {
         User tmpuser;
         char username[36];

         for(;;)
         {
            io << '\n' << S_ENTER_USERNAME_FOR_PERSONAL_FILE((char *)uploads.get());
            io.read(username,35,READMODE_UPFIRST);

            if(!strcmpl(username,"Sysop")) strcpy(username,cfg.sysopname);
            if(tmpuser.search(username)) break;
            io << "\n\n" << S_USER_NOT_LOCATED << '\n';
         }

         File f(FN_PVTFILES_PB,fmode_rw | fmode_copen);
         if(!f.opened())
         {
            LOG("Unable to create PVTFILES.PB");
            continue;
         }

         _PrivateFile pvt;

         int rec;   // PB-X: was declared in for()
         for(rec=0;;rec++)
         {
            if(f.read(&pvt,sizeof(pvt))!=sizeof(pvt)) break;

            if(!pvt.fname[0]) break;
         }
         strcpy(pvt.fname,uploads.get());
         strcpy(pvt.to,username);
         strcpy(pvt.from,user.name);
         pvt.date.today();
         f.seek(long(rec)*sizeof(pvt));
         f.write(&pvt,sizeof(pvt));
      }
      else
      {
         char descr[41];
         auto hf = held.find((char *)uploads.get());            // PB-X: waits for approval
         std::vector<std::string> lines;
         auto done = [&](const char *list)
         {
            if(cfg.addUploaderName) lines.push_back(std::string("[Uploader: ") + (user.alias[0] ? user.alias : user.name) + "]");
            std::string t = pbx_tags(pbx_mc_ask((char *)S_UL_ASK_TAGS, 60, ""));
            if(!t.empty()) lines.push_back(t);
            if(hf == held.end())
            {
               pbx_list_append((char *)FileName(uploadpath, list), (char *)uploads.get(), lines);
               if(strcmp(list, "FILES.PVT")) pbx_hook_file((char *)uploads.get(), (char *)uploadpath, user.name, lines.empty() ? "" : lines[0]);
               return;
            }
            hf->second.desc = lines;
            hf->second.list = (char *)FileName(uploadpath, list);
            pbx_hold_save(hf->second);
            pbx_say((char *)S_UL_HELD, { hf->first });
         };

         // PB-X: the description that came with the file
         {
            std::vector<std::string> diz = pbx_file_description(hf == held.end() ? (char *)FileName(uploadpath,uploads.get()) : hf->second.dos().c_str());
            if(!diz.empty())
            {
               pbx_say((char *)S_UL_DIZ_HEAD, { (char *)uploads.get() });
               for(const std::string& l : diz) pbx_say((char *)S_UL_DIZ_LINE, { ansi_mode ? pbx_desc_show(l, 79)[0] + "\x1b[0m" : pbx_desc_plain(l) });
               pbx_say((char *)S_UL_DIZ_ASK, {});
               if(io.ask(1))
               {
                  lines = diz;
                  done("FILES.BBS");
                  continue;
               }
            }
         }

         io << '\n' << S_ENTER_DESCRIPTION_LINE_1((char *)uploads.get());

         io.clearinput();
         io.read(descr,40);

         const char *list = descr[0]=='/' ? "FILES.PVT" : "FILES.BBS";
         lines.push_back((descr[0]=='/') ? (&descr[1]) : descr);
         while(descr[0])
         {
            io << '\n' << S_ENTER_DESCRIPTION_LINE_X;
            io.read(descr,40);
            if(descr[0]) lines.push_back((descr[0]=='/') ? (&descr[1]) : descr);
         }

         done(list);
      }
   }

   io << '\n';
}


bool
file_in_index(FileName fn)
{
   if(cfg.ignore_ext) fn.stripExt();

   File idx;

   if(idx.open(FileName(syspath,"FILESIDX.PB") , fmode_read , cfg.fastmode ? 8192:2048))
   {
      FilesIdx fidx;

      for(;;)
      {
         if(idx.read(&fidx,sizeof(fidx)) != sizeof(fidx)) break;

         if(cfg.ignore_ext)
            if(strchr(fidx.name,'.'))
               *strchr(fidx.name,'.') = '\0';

         if(!stricmp(fidx.name,fn)) return TRUE;
      }
   }

   return FALSE;
}

bool
check_dszlog(protocol& p , LinkedList<String>& downloads , LinkedList<String>& uploads)
{
   File dszlog;
   int i;
   char s[1200];                                        // PB-X: was 200, long folder and file names

   if(dszlog.open(p.logfile,fmode_read | fmode_text))
   {

      while(dszlog.readLine(s,1199))
      {
         bool found_upload   = FALSE;
         bool found_download = FALSE;

         strip_linefeed(s);

         const std::string line = s;                    // PB-X: strtok() cuts it up

         char *ptr=strtok(s," ");

         while(ptr)
         {
            if(!strcmp(ptr,p.dlkeyword))
            {
               found_download = TRUE;
               break;
            }
            if(!strcmp(ptr,p.ulkeyword))
            {
               found_upload = TRUE;
               break;
            }

            ptr = strtok(NULL," ");
         }

         if(ptr == NULL) continue;

         for(i=0;i<p.wordnr && ptr!=NULL;i++) ptr = strtok(NULL," ");

         if(ptr==NULL) continue;

         // PB-X: a name or folder with spaces: all up to the serial number that ends the line
         if(found_download)
         {
            std::string rest = line.substr(size_t(ptr - s));
            size_t last = rest.find_last_of(' ');

            if(last != std::string::npos && last + 1 < rest.size() && rest.find_first_not_of("-0123456789",last + 1) == std::string::npos)
            {
               rest.resize(rest.find_last_not_of(' ',last) + 1);
               snprintf(ptr,sizeof s - size_t(ptr - s),"%s",rest.c_str());
            }
         }

         strip_path(ptr);
         strupr(ptr);

         if(found_download)
            downloads.add( String(ptr) );

         if(found_upload)
            uploads.add( String(ptr) );
      }

      dszlog.close();

      unlink(p.ctlfile);
      unlink(p.logfile);

      return TRUE;
   }

   unlink(p.ctlfile);
   unlink(p.logfile);

   return FALSE;
}

bool
create_dszctl(protocol& p , LinkedList<DownloadFile>& files)
{
   File tf;

   if(!tf.open(p.ctlfile,fmode_create | fmode_text))
      return FALSE;

   for(files.rewind() ; !files.eol() ; files++)
   {
      for(int j=0;j<strlen(p.dlstring);j++)
         if(p.dlstring[j]=='#')
            tf << (char *)host(files.get().name);       // PB-X: host path
         else
            tf << p.dlstring[j];

      tf << '\n';
   }

   files.rewind();

   return TRUE;
}

bool
send_files( protocol& p , LinkedList<DownloadFile>& files , LinkedList<String>& downloads , LinkedList<String>& uploads )
{
   if(!strchr(p.dlcom,'#'))
      if(!create_dszctl(p , files)) return FALSE;

   String command;

   if(p.dlcom[0] != '@')
      command << "*N*Q";

   files.rewind();

   for(int i=0;i<strlen(p.dlcom);i++)
      if(p.dlcom[i] != '#')
         command << p.dlcom[i];
      else
         command << (char *)host(files.get().name);       // PB-X: host path

   sprintf(env_buf,"DSZLOG=%s",(char *)host(form("%s%s",mypath,p.logfile)));   // PB-X: host path

   putenv(env_buf);

   if(command[0]=='@')
      run_sdkfile(replace_stringvars(&command[1]));
   else
   {
      pbx_file_transfer = true;               // PB-X
      shell(shell_vars(command));
      pbx_file_transfer = false;
   }

   return check_dszlog(p , downloads , uploads);
}

void
create_dirlist(int area,char *firstdir,LinkedList<String>& dirlist)
{
   File f(FileName(syspath,form("FA_%d.CTL",area)),fmode_read | fmode_text);

   dirlist.rewind();

   dirlist.add(String(firstdir));

   for(;;)
   {
      char str[128];

      if(!f.readLine(str,127)) break;

      append_backspace(str);

      dirlist.add(String(str));
   }
}

bool
is_freefile(char *fname)
{
   File fp(FileName(syspath,"FREEFILE.CTL"),fmode_read | fmode_text);

   if(!fp.opened()) return FALSE;

   for(;;)
   {
      char s[100];

      if(!fp.readLine(s,99)) return FALSE;

      strip_linefeed(s);
      strip_leading(s);
      strip_trailing(s);

      if(matchfile(s,fname)) return TRUE;
   }
}
