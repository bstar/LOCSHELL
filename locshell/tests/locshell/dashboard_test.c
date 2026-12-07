/* Real DOS renderer/input/model acceptance with controlled service snapshots. */
#define LOCSHELL_RENDER_TEST
#define LOCSHELL_INPUT_TEST
#define DS_NETWORK_EMBEDDED
#include "../../src/locshell/locshell.c"
#undef main
static DNSnapshot mock_net;
static DNWork mock_work;
static DNClient mock_client;
static DNFileEvent mock_change;
static unsigned show_client,show_change,checks;
static FILE*report;
static unsigned short __far saved_frame[2000];
int ds_test_event(void){return 27;}
int ds_net_poll(void){return 0;}
void ds_net_activity(void){}
void ds_net_snapshot(DNSnapshot*s){*s=mock_net;}
void ds_net_work(DNWork*w){*w=mock_work;}
int ds_net_client(unsigned i,DNClient*c){if(i||!show_client)return 0;*c=mock_client;return 1;}
int ds_net_log(unsigned i,char*b,unsigned n){(void)i;(void)b;(void)n;return 0;}
int ds_net_file_event(unsigned i,DNFileEvent*e){if(i||!show_change)return 0;*e=mock_change;return 1;}
DNResult ds_net_command(DNAction a,unsigned v,char*b,unsigned n){(void)a;(void)v;(void)n;b[0]=0;return DN_OK;}
void ds_net_restart_ready(void){}
int ds_net_drain(int cancel){(void)cancel;return 1;}
static DNSysop mock_sysop;static unsigned mock_sysop_lines,mock_seen,mock_many;static char mock_sent[200];
static const DNSysopLine mock_lines[]={{'I',"","Connected. Ask SYSOP anything; changes wait for your yes."},{'M',"GREENTREE","how full is D:?"},
 {'S',"SYSOP","D: has 36 MB free of 120 MB. The largest folders are GAMES\\RPG (31 MB) and GAMES\\ADVENTURE (22 MB), so there is room for two more floppy-era games."}};
void ds_sysop_status(DNSysop*s){*s=mock_sysop;}
int ds_sysop_line(unsigned i,DNSysopLine*l){
 if(mock_many){if(i>=mock_many)return 0;l->kind='S';strcpy(l->who,"SYSOP");sprintf(l->text,"Line %lu",mock_sysop.first+i);return 1;}
 if(i>=mock_sysop_lines)return 0;*l=mock_lines[i];return 1;}
DNResult ds_sysop_send(const char*t,char*b,unsigned n){(void)n;*b=0;if(mock_sysop.state!=DS_SYSOP_ONLINE){strcpy(b,"Not connected to SYSOP yet. F5 retries now.");return DN_ERROR;}strcpy(mock_sent,t);return DN_OK;}
void ds_sysop_reconnect(void){}
void ds_sysop_seen(void){mock_seen=1;mock_sysop.unread=0;}
time_t time(time_t*p){time_t value=1700000000L;if(p)*p=value;return value;}
static void require(int ok,const char*message){checks++;if(!ok){finish_screen();fprintf(report,"FAIL %u %s\n",checks,message);fclose(report);exit(1);}}
static int at(unsigned x,unsigned y,const char*s){while(*s){if((screen[y*80+x++]&255)!=(unsigned char)*s++)return 0;}return 1;}
int main(void){LPRecent recent[LP_RECENT_MAX];unsigned n,i;unsigned long id,words;FILE*f;char line[120],*extra;
 report=fopen("DASHTEST.TXT","w");if(!report)return 2;
 require(lb_load("LIBRARY.TXT")&&dm_load("MEMORY.TSV"),"current catalogue and memory profiles load");
 rebuild();dm_query();memory_loaded=1;id=memory_ids[0];
 remove("C:\\LOCSHELL\\RECENT.TXT");remove("C:\\LOCSHELL\\RECENT.NEW");
 for(i=1;i<=10;i++)require(lp_recent_add('A',i,1700000000UL+i),"history writes atomically");
 n=lp_recent_load(recent,LP_RECENT_MAX);require(n==8&&recent[0].id==10&&recent[7].id==3,"history is bounded and most recent first");
 require(lp_recent_add('A',6,1700000050UL),"repeat history entry updates");n=lp_recent_load(recent,8);require(n==8&&recent[0].id==6&&recent[1].id==10,"repeat moves to front without duplicates");
 require(!lp_recent_add('T',0,1),"invalid identity rejected");
 remove("C:\\LOCSHELL\\RECENT.TXT");require(lp_recent_add('A',id,1700000000UL),"record actual catalogue identity");
 mock_net.state=DN_RUNNING;mock_net.ip[0]=198;mock_net.ip[1]=51;mock_net.ip[2]=100;mock_net.ip[3]=17;mock_net.port=21;mock_net.uptime=3661;
 f=fopen("C:\\LOCSHELL\\VAULT.STA","w");fputs("LOC_VAULT 1\nMODE=BACKUP\nSTATE=AVAILABLE\nGAMES=5\nSNAPSHOTS=5\nLAST=2026-11-03 03:25Z\nREPORTED=2026-11-07 04:00Z\nDETAIL=Backup snapshots only.\n",f);fclose(f);
 shell_view=7;init_screen();main_draw(0);present();
 require(at(20,2,"Dashboard")&&at(20,9,"RECENT LAUNCHES"),"Dashboard layout and recent links visible");
 for(i=4;i<23;i++)require((screen[i*80+18]&255)==179,"dashboard keeps the nav sidebar");require(at(1,2,"\020Dashboard")&&at(1,3," Games"),"nav marks the Dashboard as current");
 for(i=0;i<2000;i++)require((screen[i]&0xf000)!=0,"dashboard uses all screen space without black margins");
 require(at(40,5,"Backups available")&&at(40,6,"5 games 5 snaps"),"vault reports actual backup mode and counts");
 require(at(1,23,"Connections:")&&at(1,24,"Active job:"),"both persistent status rows remain");
 words=video_words_written;dash_refresh(0);present();require(video_words_written==words,"unchanged dashboard writes no VGA cells");
 dashboard_input(K_DOWN);require(dash_focus==1,"arrows move dashboard focus down");dashboard_input(K_UP);require(dash_focus==0,"arrows move dashboard focus");
 show_client=1;mock_client.transferring=1;mock_client.direction=DN_XFER_RECEIVE;mock_client.bytes=12345;strcpy(mock_client.file,"C:\\UPLOAD\\INCOMING.BIN");strcpy(mock_client.user,"tester");strcpy(mock_client.address,"10.0.2.2");strcpy(mock_client.status,"Receiving file");mock_net.uploaded=12345;
 dash_refresh(0);require(at(20,18,"RECEIVING")&&at(20,21,"Size not supplied"),"unknown upload total never fabricates percentage");
 mock_client.direction=DN_XFER_SEND;mock_client.bytes=50;mock_client.total=100;dash_refresh(0);require(at(20,18,"SENDING"),"download direction correct");
 for(i=0;i<30;i++)require((screen[19*80+20+i]&255)==(i<15?219:176),"known-size progress bar is exact");
 mock_client.bytes=4000000000UL;mock_client.total=4000000000UL;dash_refresh(0);require((screen[19*80+49]&255)==219,"large progress total does not overflow");
 window(8,8,50,10,"Modal stays intact");memcpy(saved_frame,screen,sizeof screen);dash_tick=0;dashboard_poll();require(!memcmp(saved_frame,screen,sizeof screen),"live dashboard never overwrites modal dialogs");
 show_client=0;show_change=1;strcpy(mock_change.action,"Received");strcpy(mock_change.file,"C:\\UPLOAD\\INCOMING.BIN");mock_change.ok=1;mock_change.bytes=12345;mock_change.stamp=1700000000UL;
 main_draw(0);require(at(57,11,"C:\\UPLOAD\\INCOMING.BIN"),"completed file paths persist visibly");
 f=fopen("C:\\LOCSHELL\\VAULT.STA","w");fputs("LOC_VAULT 1\nMODE=SYNC\nSTATE=SYNCED\nGAMES=5\nSNAPSHOTS=5\n",f);fclose(f);dash_vault_tick=0;dash_refresh(0);require(at(40,5,"No report yet"),"unvalidated sync state cannot become a green synced claim");
 dashboard_input('g');require(shell_view==0,"Games quick link works");view_open(14);require(shell_view==7,"sidebar Home opens dashboard");
 main_draw(0);mx=46;my=16;dashboard_input(-1);require(shell_view==1,"mouse FTP shortcut works");
 /* Menu-bar key hints click like their keys: "~Tab~ Nav  ~\x18\x19~ Select..." from column 25. */
 shell_view=7;nav_focus=-1;main_draw(0);my=1;mx=25;require(hint_click(-1)==9,"clicking a hint key presses it");
 mx=30;require(hint_click(-1)==9,"clicking a hint label presses its key");
 mx=33;require(hint_click(-1)==-1,"clicking between hints is an ordinary click");
 require(dashboard_input(27)&&shell_view==7,"Esc on the Dashboard stays home");
 shell_view=4;require(network_input(27)&&shell_view==7,"Esc in any view returns to the Dashboard");
 /* SYSOP Conversation: nav entry, unread count, offline setup notes, chat, send. */
 mock_sysop.state=DS_SYSOP_OFF;strcpy(mock_sysop.reason,"Not set up: C:\\LOCSHELL\\SYSOP.CFG is missing.");
 shell_view=7;nav_focus=-1;main_draw(0);require(at(2,20,"SYSOP")&&at(2,21,"Conversation"),"SYSOP Conversation is advertised in the nav");
 nav_focus=13;view_input(K_DOWN);require(nav_focus==15,"nav moves from the last browse group to SYSOP");view_input(K_DOWN);require(nav_focus==14,"nav wraps from SYSOP to the Dashboard");view_input(K_UP);require(nav_focus==15,"nav wraps up to SYSOP");
 view_input(13);require(shell_view==8&&nav_focus==-1,"Enter on the nav entry opens SYSOP Conversation");
 main_draw(0);require(at(LIST_X,2,"SYSOP Conversation")&&at(LIST_X,5,"SYSOP is the agent on your workstation"),"empty conversation explains SYSOP");
 require(at(LIST_X,22,"Not set up: C:\\LOCSHELL\\SYSOP.CFG is missing."),"offline reason is shown");
 sysop_input('h');sysop_input('i');sysop_input(13);require(strstr(notice,"Not connected")!=NULL&&!strcmp(sysop_text,"hi"),"offline send keeps the text and explains");notice[0]=0;
 shell_view=7;mock_sysop.state=DS_SYSOP_ONLINE;mock_sysop.unread=2;mock_sysop_lines=3;main_draw(0);require(at(1,21," Conversation  2"),"unread replies show in the nav");
 mx=5;my=21;require(view_click()&&shell_view==8,"clicking the nav entry opens SYSOP");
 mock_seen=0;main_draw(0);require(mock_seen&&at(73,2,"Online"),"opening the view marks replies seen and shows Online");
 require(at(LIST_X,4,"* Connected.")&&at(LIST_X,5,"You: how full is D:?")&&at(LIST_X,6,"SYSOP: D: has 36 MB free"),"conversation lines render with speakers");
 require(at(LIST_X,7,"  ")&&!at(LIST_X+2,7," "),"long replies wrap with an indent");
 require(at(25,1,"Tab Nav  Enter Send"),"SYSOP key hints are in the hint bar");
 require(!view_input(K_LEFT),"Left edits the message in SYSOP instead of opening the nav");
 sysop_input(K_HOME);sysop_input('S');sysop_input(K_END);sysop_input('!');require(!strcmp(sysop_text,"Shi!"),"message line edits");
 sysop_input(13);require(!strcmp(mock_sent,"Shi!")&&!*sysop_text,"Enter sends the message and clears the line");
 /* Agent status line (row 20) and the short state in the nav. */
 require(!at(LIST_X,20,"Ready")&&at(LIST_X,20,"     "),"no status line without word from the relay");
 mock_sysop.agent=DS_AGENT_WORKING;mock_sysop.elapsed=75;mock_sysop.quiet=5;mock_sysop.queued=1;strcpy(mock_sysop.detail,"Bash: Check D: free space");main_draw(0);
 require(at(LIST_X+1,20," Working 1:15  Bash: Check D: free space  (+1 queued)")&&at(8,20,"working"),"working shows time, step and queue");
 mock_sysop.elapsed=76;main_draw(0);{char a=(char)screen[20*80+LIST_X];mock_sysop.elapsed=77;main_draw(0);require(a!=(char)screen[20*80+LIST_X],"the spinner turns each second");}
 mock_sysop.quiet=90;main_draw(0);require(at(LIST_X+1,20," Working 1:17, quiet 1:30  Bash"),"a quiet agent says how long since its last step");
 mock_sysop.stale=25;main_draw(0);require(at(LIST_X,20,"! Working 1:17, but no word from the relay for 0:25")&&at(8,20,"stuck?"),"a silent relay is called out");
 mock_sysop.stale=0;mock_sysop.agent=DS_AGENT_APPROVAL;main_draw(0);require(at(LIST_X,20,"? Waiting for your answer")&&at(8,20,"yes/no?"),"a plan waits for yes or no");
 mock_sysop.agent=DS_AGENT_DONE;mock_sysop.elapsed=83;main_draw(0);require(at(LIST_X,20,"Done in 1:23.")&&at(8,20,"done"),"finished requests say so");
 mock_sysop.agent=DS_AGENT_FAILED;strcpy(mock_sysop.detail,"The agent exited with code 1");main_draw(0);require(at(LIST_X,20,"x Stopped after 1:23: The agent exited")&&at(8,20,"error"),"failures say why");
 mock_sysop.agent=DS_AGENT_DONE;mock_sysop.state=DS_SYSOP_WAITING;main_draw(0);require(!at(8,20,"done")&&!at(LIST_X,20,"Done"),"no agent state while disconnected");mock_sysop.state=DS_SYSOP_ONLINE;
 /* Scrollback stays on the same lines while new ones arrive or old ones drop off. */
 mock_sysop.first=100;mock_many=40;main_draw(0);
 require(at(LIST_X,19,"SYSOP: Line 139 ")&&at(LIST_X,4,"SYSOP: Line 124 "),"the view follows the newest line");
 require(screen[4*80+79]%256==176&&screen[19*80+79]%256==219,"a scrollbar marks the position");
 sysop_input(K_PGUP);main_draw(0);require(at(LIST_X,19,"SYSOP: Line 125 ")&&at(50,3," 14 more below - End: latest "),"PgUp scrolls back and says how far");
 mock_many=45;main_draw(0);require(at(LIST_X,19,"SYSOP: Line 125 ")&&at(50,3," 19 more below - End: latest "),"new lines do not move a scrolled view");
 mock_sysop.first=105;mock_many=40;main_draw(0);require(at(LIST_X,19,"SYSOP: Line 125 "),"dropping the oldest lines does not move it either");
 sysop_input(K_DOWN);main_draw(0);require(at(LIST_X,19,"SYSOP: Line 126 "),"Down scrolls one row");
 sysop_input(K_HOME);main_draw(0);require(at(LIST_X,4,"SYSOP: Line 105 ")&&screen[4*80+79]%256==219,"Home goes to the oldest line");
 sysop_input(K_END);main_draw(0);require(at(LIST_X,19,"SYSOP: Line 144 ")&&!at(50,3," "),"End returns to the latest");
 sysop_input(K_PGUP);sysop_input('x');sysop_input(13);main_draw(0);require(at(LIST_X,19,"SYSOP: Line 144 "),"sending jumps to the latest");
 require(at(25,1,"Tab Nav  Enter Send  PgUp/PgDn/End Scroll  F5 Connect"),"scroll keys are in the hint bar");
 mock_many=0;mock_sysop.first=0;mock_sysop.agent=DS_AGENT_UNKNOWN;mock_sysop.queued=0;
 shell_view=8;require(network_input(27)&&shell_view==7,"Esc in SYSOP returns to the Dashboard");
 mock_sysop_lines=0;mock_sysop.unread=0;my=1;
 mx=10;require(hint_click(-1)==-1,"menu titles keep their own clicks");
 shell_view=0;main_draw(0);mx=46;require(hint_click(-1)==318,"function key hints click as their key");
 mx=26;require(hint_click(-1)==9,"Tab hint clicks as Tab");
 main_draw(1);require(hint_click(-1)==-1,"hints under a dialog are not clickable");
 dialog_keys("~Enter~ Save  ~Esc~ Cancel");mx=38;require(hint_click(-1)==27,"dialog keys are clickable in the hint bar");
 shell_view=1;main_draw(0);mx=43;require(hint_click(-1)=='t',"mid-word mnemonic hint clicks");
 shell_view=7;main_draw(0);
 shell_view=7;main_draw(0);extra=strdup(lb_str(lb_entries[0]->extra));lb_replace(&lb_entries[0]->extra,"---BOOT---XM\n");putenv("CONFIG=N");
 dash_launch(0);require(!quit_app&&!launch_app,"dashboard respects boot-mode launch gate");lb_replace(&lb_entries[0]->extra,extra);free(extra);
 dash_launch(0);require(quit_app&&launch_app,"dashboard prepares the normal launch and return path");n=lp_recent_load(recent,8);require(n==1&&recent[0].id==id,"preparing a launch does not record a play");
 f=fopen("C:\\LOCSHELL\\LAUNCH.NEW","r");require(f!=NULL,"validated launch request produced");fgets(line,sizeof line,f);fclose(f);require(strstr(line,"LOC3 RUN")!=NULL,"game recent keeps game request type");
 quit_app=launch_app=0;remove("C:\\LOCSHELL\\RUN.BAT");
 require(run_context("C:\nCD \\LOCSHELL\nHELP.EXE\n","TOOL",9,"Ping"),"tool request prepared");
 f=fopen("C:\\LOCSHELL\\LAUNCH.NEW","r");fgets(line,sizeof line,f);fclose(f);require(strstr(line,"LOC3 TOOL 00000009")!=NULL,"utility is identified independently of selected game");
 quit_app=launch_app=0;network_utility_run(8,1);
 require(quit_app&&launch_app,"actual Tools help follows validated launch path");
 f=fopen("C:\\LOCSHELL\\RUN.BAT","r");require(f!=NULL,"tool script exists");
 {char commands[256];unsigned got=fread(commands,1,sizeof commands-1,f);commands[got]=0;fclose(f);
  require(strstr(commands,"CD \\LOCSHELL\\NET\n")!=NULL,"Tools working directory is inside LOCSHELL");
  require(strstr(commands,"C:\\LOCSHELL\\NET\\BIN\\PING.EXE -help")!=NULL,"Tools executable is inside LOCSHELL");}
 finish_screen();fprintf(report,"DASHBOARD_OK checks=%u history,full-width,live-progress,modal,mouse,keys,boot-gate,typed-launch\n",checks);fclose(report);lb_clear();return 0;
}
