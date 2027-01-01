/*
 * ssh_caller - an SSH caller for run_window_test.py: ssh_caller PORT COLS ROWS
 *              (0 0: a shell without a terminal).  What the board sends goes to
 *              stdout; on stdin "size COLS ROWS" changes the window, "key TEXT"
 *              types (~ = Enter)
 */
#include <libssh/libssh.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <string>
#include <unistd.h>

int
main(int argc, char **argv)
{
   if(argc < 4) return 2;
   int port = atoi(argv[1]), cols = atoi(argv[2]), rows = atoi(argv[3]), no = 0;
   ssh_session s = ssh_new();
   ssh_options_set(s, SSH_OPTIONS_HOST, "127.0.0.1");
   ssh_options_set(s, SSH_OPTIONS_PORT, &port);
   ssh_options_set(s, SSH_OPTIONS_USER, "caller");
   ssh_options_set(s, SSH_OPTIONS_PROCESS_CONFIG, &no);
   if(ssh_connect(s) != SSH_OK || ssh_userauth_none(s, NULL) != SSH_AUTH_SUCCESS) { fprintf(stderr, "ssh: %s\n", ssh_get_error(s)); return 1; }
   ssh_channel c = ssh_channel_new(s);
   if(ssh_channel_open_session(c) != SSH_OK || (cols && ssh_channel_request_pty_size(c, "ansi", cols, rows) != SSH_OK) ||
      ssh_channel_request_shell(c) != SSH_OK) { fprintf(stderr, "ssh: %s\n", ssh_get_error(s)); return 1; }
   std::string in;
   char b[4096];
   while(!ssh_channel_is_eof(c) && !ssh_channel_is_closed(c))
   {
      int n = ssh_channel_read_timeout(c, b, sizeof b, 0, 50);
      if(n == SSH_ERROR) break;
      if(n > 0 && write(1, b, size_t(n)) != n) break;
      struct pollfd p = { 0, POLLIN, 0 };
      if(poll(&p, 1, 0) <= 0) continue;
      ssize_t k = read(0, b, sizeof b);
      if(k <= 0) break;
      in.append(b, size_t(k));
      for(size_t e; (e = in.find('\n')) != std::string::npos; in.erase(0, e + 1))
      {
         std::string l = in.substr(0, e);
         if(sscanf(l.c_str(), "size %d %d", &cols, &rows) == 2) ssh_channel_change_pty_size(c, cols, rows);
         else if(l.compare(0, 4, "key ") == 0)
         {
            for(char& x : l) if(x == '~') x = '\r';
            ssh_channel_write(c, l.data() + 4, uint32_t(l.size() - 4));
         }
      }
   }
   ssh_disconnect(s);
   return 0;
}
