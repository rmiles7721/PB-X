/*
 * pexrt.c - start-up for ProBoard SDK PEX files built with Open Watcom
 * (what Turbo C's PB_SDK.LIB did): copies ProBoard's data table into the
 * SDK's variables and calls main().  The SDK declares the variables
 * const; here they are plain, which the linker doesn't mind.
 */
typedef unsigned char  byte;
typedef unsigned short word;

extern unsigned long far * far pex_datatable(void);
extern int pex_main(int argc, char **argv);   /* the PEX's main(), renamed by -Dmain=pex_main */

void  *CurUser;
char  *LoginDate;
char  *LoginTime;
int    UserRecNr;
void  *Limits;
int    NumLimits;
char   NetEntered;
char   EchoEntered;
int    NumUsers;
int    NodeNumber;
char  *CurMenu;
char  *UserFirstName;
char  *PrevUser;
char  *StartupPath;
char  *SysPath;
void  *Config;
word   PBVersion;
long   BaudRate;
word   Beta;
char  *PageReason;
word  *PageCount;
int    errno;

int pex_start(int argc, char **argv)
{
     unsigned long far *t = pex_datatable();

     CurUser       = (void *) t[ 0 ];
     LoginDate     = (char *) t[ 1 ];
     LoginTime     = (char *) t[ 2 ];
     UserRecNr     = (int)  t[ 3 ];
     Limits        = (void *) t[ 4 ];
     NumLimits     = (int)  t[ 5 ];
     NetEntered    = (char) t[ 6 ];
     EchoEntered   = (char) t[ 7 ];
     NumUsers      = (int)  t[ 8 ];
     NodeNumber    = (int)  t[ 9 ];
     CurMenu       = (char *) t[ 10 ];
     UserFirstName = (char *) t[ 11 ];
     PrevUser      = (char *) t[ 12 ];
     StartupPath   = (char *) t[ 13 ];
     SysPath       = (char *) t[ 14 ];
     Config        = (void *) t[ 15 ];
     PBVersion     = (word) t[ 16 ];
     BaudRate      = (long) t[ 17 ];
     Beta          = (word) t[ 18 ];
     PageReason    = (char *) t[ 19 ];
     PageCount     = (word *) t[ 20 ];

     return pex_main( argc, argv );
}
