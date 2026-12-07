static const char *view_names[]={"Games","FTP server","Clients","Transfers","Activity","Screensavers","Tools","Dashboard","SYSOP Conversation"};
static int view_sel[9],view_top[9];
/* Nav entries top to bottom: Dashboard (14), views 0-6, browse groups 7-13, SYSOP (15). */
static const signed char nav_order[16]={14,0,1,2,3,4,5,6,7,8,9,10,11,12,13,15};
static int nav_current(void){return shell_view==7?14:shell_view==8?15:shell_view;}
static int saver_selection_loaded;
/* Must match daSaverNames in DASHBOARD.H; LOC_MI2_SAVER is set when the build links it. */
#ifdef LOC_MI2_SAVER
static const char*saver_names[]={"Starfield","387 Sculpture","387 Mandelbrot","Island","Monkey Island 2","Off"};
#else
static const char*saver_names[]={"Starfield","387 Sculpture","387 Mandelbrot","Island","Off"};
#endif
#define SAVER_COUNT ((int)(sizeof saver_names/sizeof *saver_names))
static void footer_draw(const char *text,int keys) {
 if(nav_focus>=0)text="~\x18\x19~ Choose  ~Enter~ Open  ~Tab~/~Esc~ Content",keys=1;
 if(keys)put_keys(25,1,55,A_PANEL,text);else put(25,1,55,A_PANEL,text);
 if(hint_live){hint_text=keys?text:0;hint_x=25;}
}
static void view_footer(const char *keys){footer_draw(keys,1);}
static void view_notice(const char *text){footer_draw(text,0);}
static void view_nav(void) {
 int i;char label[24];DNSysop sy;
 fill(0,2,18,21,A_NORMAL);
 for(i=2;i<23;i++)cell(18,i,A_BORDER,179);
 sprintf(label,"%cDashboard    F2",shell_view==7?16:' ');put(1,2,16,nav_focus==14?A_SELECT:A_NORMAL,label);
 put(2,11,15,A_NORMAL,"BROWSE GAMES");
 for(i=0;i<14;i++) {
  int active=i<7?shell_view==i:(!shell_view&&grouping==i-8);
  unsigned a=nav_focus==i?A_SELECT:A_NORMAL;
  sprintf(label,"%c%s",active?16:' ',i<7?view_names[i]:browse_names[i-7]);
  put(1,i<7?3+i:12+i-7,16,a,label);
 }
 ds_sysop_status(&sy);
 put(2,20,15,A_NORMAL,"SYSOP");
 /* What the agent is doing, so a finished or stuck request shows from any view. */
 if(sy.state==DS_SYSOP_ONLINE){const char*w=0;unsigned ink=0x0e;
  if(sy.agent==DS_AGENT_WORKING){w=sy.stale>=20?"stuck?":"working";ink=sy.stale>=20?0x0c:0x0e;}
  else if(sy.agent==DS_AGENT_APPROVAL){w="yes/no?";ink=0x0b;}
  else if(sy.agent==DS_AGENT_DONE){w="done";ink=0x0a;}
  else if(sy.agent==DS_AGENT_FAILED){w="error";ink=0x0c;}
  if(w)put(8,20,9,(A_NORMAL&0xf0)|ink,w);
 }
 if(sy.unread&&shell_view!=8)sprintf(label,"%cConversation%3u",' ',sy.unread>99?99:sy.unread);
 else sprintf(label,"%cConversation",shell_view==8?16:' ');
 put(1,21,16,nav_focus==15?A_SELECT:A_NORMAL,label);
 if(sy.unread&&shell_view!=8&&nav_focus!=15)put(14,21,3,(A_NORMAL&0xf0)|0x0e,label+13);
}
static void shell_frame(int inactive) {
 int i;
 hint_live=!inactive;hint_text=0;
 fill(0,0,80,25,inactive?A_IDLE:A_NORMAL);
 fill(0,0,80,2,A_PANEL);
 put(1,0,LOC_TITLE_WIDTH,A_PANEL,loc_shell_title());
 put(76,0,3,A_PANEL,"[X]");
 /* Menu mnemonics only while the menus can be opened. */
 if(inactive)put(1,1,78,A_PANEL,"File  View  Edit  Help");else put_keys(1,1,78,A_PANEL,"~F~ile  ~V~iew  ~E~dit  ~H~elp");
 for(i=19;i<80;i++)cell(i,3,A_BORDER,196);view_nav();
 status_draw();
}
static void view_open(int index) {
 nav_focus=-1;mouse_row=-1;
 if(index==15)shell_view=8;
 else if(index==14)shell_view=7;
 else if(index<7)shell_view=index;
 else {shell_view=0;choose_group(index-8);}
 main_valid=0;
}
static int view_click(void) {
 if(mx<0||mx>=18||my<2||my>=23)return 0;
 if(my==2){view_open(14);return 1;}
 if(my>=3&&my<=9){view_open(my-3);return 1;}
 if(my>=12&&my<=18){view_open(my-12+7);return 1;}
 if(my==20||my==21){view_open(15);return 1;}
 return 1; /* Sidebar padding never falls through to content actions. */
}
static int view_input(int k) {
 if(k==9||k==K_SHIFT_TAB){nav_focus=nav_focus<0?nav_current():-1;main_valid=0;return 1;}
 if(nav_focus<0) {
  /* Left moves to the nav, except in the SYSOP view where it edits the message. */
  if(k==K_LEFT&&shell_view!=8){nav_focus=nav_current();main_valid=0;return 1;}
  return 0;
 }
 if(k==K_UP||k==K_DOWN){int i=0;while(i<15&&nav_order[i]!=nav_focus)i++;nav_focus=nav_order[(i+(k==K_DOWN?1:15))%16];main_valid=0;return 1;}
 if(k==K_HOME){nav_focus=14;main_valid=0;return 1;}
 if(k==K_END){nav_focus=15;main_valid=0;return 1;}
 if(k==13||k==K_RIGHT){view_open(nav_focus);return 1;}
 if(k==27){nav_focus=-1;main_valid=0;return 1;}
 return 0;
}
static void network_action(DNAction action,unsigned value){char msg[100];DNResult r=ds_net_command(action,value,msg,sizeof msg);main_valid=0;if(r==DN_ERROR)info(msg);else if(*msg)strncpy(notice,msg,sizeof notice-1);}
static void network_idle_edit(void){DNSnapshot s;char text[6];unsigned pos=0;int k;ds_net_snapshot(&s);sprintf(text,"%u",s.idle);for(;;){main_draw(1);window(8,7,64,10,"Screensaver timeout");put(11,9,58,A_PANEL,"Seconds before starting (0 disables, maximum 3600)");input_draw(11,11,8,1,text,pos,1);dialog_keys("~Enter~ Save  ~Esc~ Cancel");k=event();if(k==27)return;if(k==13){char*end;unsigned long n=strtoul(text,&end,10);if(!*text||*end||n>3600){info("Enter 0 to 3600 seconds.");continue;}network_action(DN_IDLE,(unsigned)n);return;}if(k>=0)input_key(text,sizeof text,&pos,k,0);}}
/* SYSOP Conversation: chat with the agent on the workstation through the relay. */
#define SYSOP_ROWS 16
#define SYSOP_WRAP 10
/* The view follows the newest line until scrolled; then it stays on line
   sysop_top (numbered as DNSysop.first counts) and row sysop_sub of it. */
static char sysop_text[200];static unsigned sysop_pos;
static int sysop_follow=1,sysop_sub;static unsigned long sysop_top;
static int sysop_wrap(const char*s,int w,int*start,int*len,int max){
 int n=0,at=0,size=(int)strlen(s);
 while(n<max){int width=n?w-2:w,cut;
  while(s[at]==' ')at++;
  if(n&&at>=size)break;
  cut=size-at<=width?size-at:width;
  if(at+cut<size){int k=cut;while(k>width/2&&s[at+k]!=' ')k--;if(s[at+k]==' ')cut=k;}
  start[n]=at;len[n]=cut;n++;at+=cut;
  if(at>=size)break;
 }
 return n;
}
static void sysop_label(const DNSysopLine*l,char*out){
 if(l->kind=='I')sprintf(out,"* %.420s",l->text);
 else sprintf(out,"%.16s: %.420s",l->kind=='M'?"You":l->who,l->text);
}
static unsigned sysop_ink(char kind){return kind=='S'?0x0e:kind=='M'?0x0b:kind=='I'?0x07:0x0a;}
static int sysop_rows(unsigned i,DNSysopLine*l,char*text,int*start,int*len){
 if(!ds_sysop_line(i,l))return 0;
 sysop_label(l,text);return sysop_wrap(text,CONTENT_W,start,len,SYSOP_WRAP);
}
/* Total wrapped rows, and the first row on screen. */
static long sysop_layout(const DNSysop*sy,long*total){
 DNSysopLine l;char text[450];int start[SYSOP_WRAP],len[SYSOP_WRAP],n;unsigned i;long top=-1,rows=0;
 if(!sysop_follow&&sysop_top<sy->first){sysop_top=sy->first;sysop_sub=0;}
 for(i=0;(n=sysop_rows(i,&l,text,start,len))!=0;i++){
  if(!sysop_follow&&sy->first+i==sysop_top)top=rows+(sysop_sub<n?sysop_sub:n-1);
  rows+=n;
 }
 *total=rows;
 if(sysop_follow||top<0||top>=rows-SYSOP_ROWS){sysop_follow=1;top=rows-SYSOP_ROWS;}
 return top<0?0:top;
}
static void sysop_scroll_to(const DNSysop*sy,long top,long total){
 DNSysopLine l;char text[450];int start[SYSOP_WRAP],len[SYSOP_WRAP],n;unsigned i;long rows=0;
 if(top<0)top=0;
 if(top>=total-SYSOP_ROWS){sysop_follow=1;return;}
 for(i=0;(n=sysop_rows(i,&l,text,start,len))!=0;i++){
  if(top<rows+n){sysop_follow=0;sysop_top=sy->first+i;sysop_sub=(int)(top-rows);return;}
  rows+=n;
 }
 sysop_follow=1;
}
static void sysop_clock(unsigned long s,char*out){
 if(s>=3600)sprintf(out,"%lu:%02lu:%02lu",s/3600,s/60%60,s%60);else sprintf(out,"%lu:%02lu",s/60,s%60);
}
/* Row 20: what the agent is doing, so a slow request can be told from a stuck one. */
static void sysop_status_line(unsigned a,const DNSysop*sy){
 char line[120],run[12],quiet[12],stale[12];unsigned ink=0x07;
 sysop_clock(sy->elapsed,run);sysop_clock(sy->quiet,quiet);sysop_clock(sy->stale,stale);*line=0;
 if(sy->state!=DS_SYSOP_ONLINE)return;
 switch(sy->agent){
 case DS_AGENT_WORKING:
  if(sy->stale>=20){ink=0x0c;sprintf(line,"! Working %s, but no word from the relay for %s. F5 reconnects.",run,stale);break;}
  ink=0x0e;sprintf(line,"%c Working %s",("|/-\\")[(unsigned)(sy->elapsed%4)],run);
  if(sy->quiet>=60)sprintf(line+strlen(line),", quiet %s",quiet);
  if(*sy->detail)sprintf(line+strlen(line),"  %s",sy->detail);
  if(sy->queued)sprintf(line+strlen(line),"  (+%u queued)",sy->queued);
  break;
 case DS_AGENT_APPROVAL:ink=0x0b;strcpy(line,"? Waiting for your answer: yes to go ahead, no to drop it.");break;
 case DS_AGENT_DONE:ink=0x0a;sprintf(line,"Done in %s. Ready for the next request.",run);break;
 case DS_AGENT_FAILED:ink=0x0c;sprintf(line,"x Stopped after %s: %.40s",run,*sy->detail?sy->detail:"error");break;
 case DS_AGENT_CANCELLED:sprintf(line,"Cancelled after %s.",run);break;
 case DS_AGENT_IDLE:strcpy(line,"Ready for a request.");break;
 }
 put(LIST_X,20,CONTENT_W,(a&0xf0)|ink,line);
}
static void sysop_draw(unsigned a,int inactive){
 DNSysop sy;DNSysopLine l;char text[450],row[64];int start[SYSOP_WRAP],len[SYSOP_WRAP],n,j;unsigned i;long total,top,y=0;
 static const char*states[]={"Offline","Waiting to retry","Connecting","Online"};
 ds_sysop_status(&sy);if(!inactive)ds_sysop_seen();
 sprintf(row,"%s",states[sy.state<4?sy.state:0]);put(79-(int)strlen(row),2,(int)strlen(row),sy.state==DS_SYSOP_ONLINE?((a&0xf0)|0x0a):a,row);
 top=sysop_layout(&sy,&total);
 if(!total){
  static const char*about[]={"SYSOP is the agent on your workstation. Ask it in plain words",
   "to install a game, check a disk, fix a setup or explain an error.",
   "It works over FTP and jobs, and asks before changing anything.","",
   "Set up once, on the workstation:",
   "  python3 management/sysop.py init",
   "  python3 management/sysop.py serve",
   "Then save the output of  sysop.py cfg  as C:\\LOCSHELL\\SYSOP.CFG."};
  for(j=0;j<8;j++)put(LIST_X,5+j,CONTENT_W,a,about[j]);
 }
 for(i=0;(n=sysop_rows(i,&l,text,start,len))!=0&&y<top+SYSOP_ROWS;i++){
  if(y+n<=top){y+=n;continue;}
  for(j=0;j<n;j++,y++){
   int r=(int)(y-top),x=LIST_X+(j?2:0);
   if(r<0||r>=SYSOP_ROWS)continue;
   memcpy(row,text+start[j],len[j]);row[len[j]]=0;
   put(LIST_X,4+r,CONTENT_W,a,"");put(x,4+r,CONTENT_W-(j?2:0),a,row);
   if(!j&&!inactive){int w=(int)(strchr(text,':')&&l.kind!='I'?strchr(text,':')-text+1:1);put(LIST_X,4+r,w,(a&0xf0)|sysop_ink(l.kind),row);}
  }
 }
 /* Scrollbar in column 79 and, when scrolled back, how far from the latest. */
 if(total>SYSOP_ROWS){
  int thumb=(int)(SYSOP_ROWS*(long)SYSOP_ROWS/total),at;
  if(thumb<1)thumb=1;
  at=(int)(top*(SYSOP_ROWS-thumb)/(total-SYSOP_ROWS));
  for(j=0;j<SYSOP_ROWS;j++)cell(79,4+j,a,j>=at&&j<at+thumb?219:176);
 }
 if(!sysop_follow){sprintf(row," %ld more below - End: latest ",total-top-SYSOP_ROWS);put(79-(int)strlen(row),3,(int)strlen(row),a,row);}
 sysop_status_line(a,&sy);
 put(LIST_X,21,2,a,">");
 input_draw(LIST_X+2,21,CONTENT_W-2,1,sysop_text,sysop_pos,!inactive&&nav_focus<0);
 if(!*notice)put(LIST_X,22,CONTENT_W,a,sy.state==DS_SYSOP_ONLINE?"Ask in plain words; changes wait for your yes. Type !help.":sy.reason);
 view_footer("~Tab~ Nav  ~Enter~ Send  ~PgUp~/~PgDn~/~End~ Scroll  ~F5~ Connect");
}
#define K_CTRL_END 373
#define K_CTRL_HOME 375
static int sysop_input(int k){
 char msg[100];DNSysop sy;long total,top;
 if(k==13){if(!*sysop_text)return 1;
  if(ds_sysop_send(sysop_text,msg,sizeof msg)==DN_ERROR){strncpy(notice,msg,sizeof notice-1);return 1;}
  *sysop_text=0;sysop_pos=0;sysop_follow=1;return 1;}
 if(k==319){ds_sysop_reconnect();strcpy(notice,"Reconnecting to SYSOP...");return 1;}
 /* Home and End edit the message while there is one; Ctrl+Home/End always scroll. */
 if(!*sysop_text&&k==K_HOME)k=K_CTRL_HOME;
 if(!*sysop_text&&k==K_END)k=K_CTRL_END;
 if(k==K_PGUP||k==K_PGDN||k==K_UP||k==K_DOWN||k==K_CTRL_HOME||k==K_CTRL_END){
  ds_sysop_status(&sy);top=sysop_layout(&sy,&total);
  if(k==K_PGUP)top-=SYSOP_ROWS-2;else if(k==K_PGDN)top+=SYSOP_ROWS-2;
  else if(k==K_UP)top--;else if(k==K_DOWN)top++;
  else top=k==K_CTRL_HOME?0:total;
  sysop_scroll_to(&sy,top,total);return 1;
 }
 if(k==-1)return 1;
 if(k>=32&&k<127||k==8||k==1||k==K_DELETE||k==K_LEFT||k==K_RIGHT||k==K_HOME||k==K_END)input_key(sysop_text,sizeof sysop_text,&sysop_pos,k,0);
 return 1;
}
static void network_view_draw(int inactive) {
 DNSnapshot s;DNClient c;int i,row=0,n=0;char line[160];
 unsigned a=inactive?A_IDLE:A_NORMAL;
 static const char *states[]={"Unavailable","Starting","Running","Stopping","Stopped"};
 ds_net_snapshot(&s);shell_frame(inactive);
 if(shell_view==5&&!saver_selection_loaded){view_sel[5]=s.saver<SAVER_COUNT?s.saver:0;saver_selection_loaded=1;}
 put(LIST_X,2,CONTENT_W,a,view_names[shell_view]);

 if(shell_view==1) {
  sprintf(line,"FTP server: %s",states[s.state<=DN_STOPPED?s.state:DN_UNAVAILABLE]);put(LIST_X,4,CONTENT_W,a,line);
  if(s.state==DN_UNAVAILABLE)sprintf(line,"Address unavailable       Port %u",s.port);
  else sprintf(line,"%u.%u.%u.%u      Port %u",s.ip[0],s.ip[1],s.ip[2],s.ip[3],s.port);
  put(LIST_X,6,CONTENT_W,a,line);
  sprintf(line,"Clients %u   Transfers %u   Closing %u",s.clients,s.transfers,s.closing);put(LIST_X,8,CONTENT_W,a,line);
  sprintf(line,"Sessions %lu   Timeouts %lu",s.sessions,s.timeouts);put(LIST_X,9,CONTENT_W,a,line);
  sprintf(line,"[%c] Start FTP with LOC SHELL",s.autostart?'X':' ');put(LIST_X,10,CONTENT_W,a,line);
  sprintf(line,"[%c] Connection beeper",s.beeper?'X':' ');put(LIST_X,11,CONTENT_W,a,line);
  put(LIST_X,12,CONTENT_W,a,s.reload?"Update queued; waiting for clients / open edits.":s.reason);
  button(23,15,15,"~S~tart",0);button(43,15,15,"S~t~op",0);button(63,15,15,"~R~estart",0);
  sprintf(line,"RX %lu  TX %lu  Retry %lu",s.received,s.sent,s.retransmits);put(LIST_X,18,CONTENT_W,a,line);
  view_footer("~Tab~ Nav  ~S~tart  S~t~op  ~R~estart  St~a~rtup  ~B~eep");
 } else if(shell_view==2||shell_view==3) {
  put(LIST_X,4,CONTENT_W,a,shell_view==2?"User / address                      State":"File                Bytes / total          State");
  for(i=0;ds_net_client(i,&c);i++) {
   if(shell_view==3&&!c.transferring)continue;
   if(n++<view_top[shell_view])continue;
   if(row>=17)continue;
   if(shell_view==2)sprintf(line,"%-10.10s %-21.21s %-26.26s",*c.user?c.user:"(login)",c.address,c.status);
   else if(c.total)sprintf(line,"%-24.24s %10lu/%-10lu %.11s",c.file,c.bytes,c.total,c.status);
   else sprintf(line,"%-24.24s %10lu bytes  %.16s",c.file,c.bytes,c.status);
   put(LIST_X,6+row,CONTENT_W,n-1==view_sel[shell_view]?A_SELECT:a,line);row++;
  }
  if(!n)put(LIST_X,8,CONTENT_W,a,shell_view==2?"No connected clients.":"No file transfers in progress.");
  view_footer("~Tab~ Nav  ~\x18\x19~ Select  ~Enter~ Details  ~D~isconnect");
 } else if(shell_view==4) {
  for(i=0;i<19;i++)if(ds_net_log(view_top[4]+i,line,sizeof line)){put(LIST_X,4+i,CONTENT_W,a,line);n++;}
  if(!n)put(LIST_X,7,CONTENT_W,a,"No server activity recorded in this session.");
  view_footer("~Tab~ Nav  ~\x18\x19~ Scroll  ~PgUp~/~PgDn~ Page");
 } else if(shell_view==5) {
  for(i=0;i<SAVER_COUNT;i++){sprintf(line,"%c %s",i==(int)s.saver?'*':' ',saver_names[i]);put(LIST_X,5+i,CONTENT_W,i==view_sel[5]?A_SELECT:a,line);}
  sprintf(line,"Idle timeout: %u seconds%s",s.idle,s.idle?"":" (disabled)");put(LIST_X,12,CONTENT_W,a,line);
  button(23,15,22,"~P~review",0);button(51,15,26,"Set t~i~meout",0);
  view_footer("~Tab~ Nav  ~Enter~ Apply  ~P~review  T~i~meout");
 } else if(shell_view==6) {
  for(i=view_top[6];i<14&&row<19;i++,row++)put(LIST_X,4+row,CONTENT_W,i==view_sel[6]?A_SELECT:a,tool_names[i]);
  view_footer("~Tab~ Nav  ~\x18\x19~ Select  ~Enter~ Run  ~H~elp");
 } else if(shell_view==8) {
  sysop_draw(a,inactive);
 }
 if(*notice)put(LIST_X,22,CONTENT_W,a,notice);
 main_valid=0;
}
static int network_input(int k){DNSnapshot s;DNClient c;int *sel=&view_sel[shell_view],*top=&view_top[shell_view],count=0,i,found=-1;char msg[140];ds_net_snapshot(&s);
 if(k==27){shell_view=7;main_valid=0;return 1;} /* Esc: back to the Dashboard */
 if(shell_view==8)return sysop_input(k);
 if(shell_view==1){if(k=='s'||k=='S')network_action(DN_START,0);else if(k=='t'||k=='T'||k=='x'||k=='X')network_action(DN_STOP,0);else if(k=='r'||k=='R')network_action(DN_RESTART,0);else if(k=='a'||k=='A')network_action(DN_AUTOSTART,!s.autostart);else if(k=='b'||k=='B')network_action(DN_BEEP,!s.beeper);else if(k==-1){if(over(LIST_X,10,CONTENT_W,1))network_action(DN_AUTOSTART,!s.autostart);if(over(LIST_X,11,CONTENT_W,1))network_action(DN_BEEP,!s.beeper);if(over(23,15,15,1))network_action(DN_START,0);if(over(43,15,15,1))network_action(DN_STOP,0);if(over(63,15,15,1))network_action(DN_RESTART,0);}return 1;}
 if(shell_view==2||shell_view==3){for(i=0;ds_net_client(i,&c);i++)if(shell_view==2||c.transferring){if(count==*sel)found=i;count++;}}
 else count=shell_view==5?SAVER_COUNT:shell_view==6?14:32;
 if(shell_view==4){if(k==K_UP&&*top)(*top)--;if(k==K_DOWN&&*top<31)(*top)++;if(k==K_PGUP)*top=*top>18?*top-18:0;if(k==K_PGDN)*top=*top<13?*top+18:31;while(*top&&!ds_net_log(*top,msg,sizeof msg))(*top)--;return 1;}
 if(k==K_UP&&*sel>0)(*sel)--;if(k==K_DOWN&&*sel+1<count)(*sel)++;if(k==K_PGUP)*sel=*sel>10?*sel-10:0;if(k==K_PGDN)*sel=*sel+10<count?*sel+10:count?count-1:0;
 if(*sel>=count)*sel=count?count-1:0;if(*top>*sel)*top=*sel;if(*sel>=*top+(shell_view==2||shell_view==3?17:19))*top=*sel-(shell_view==2||shell_view==3?16:18);
 if(k==-1){if(shell_view==5){if(mx>=LIST_X&&mx<80&&my>=5&&my<5+SAVER_COUNT){*sel=my-5;network_action(DN_SAVER,*sel);}if(over(23,15,22,1))network_action(DN_PREVIEW,(unsigned)view_sel[5]);if(over(51,15,26,1))network_idle_edit();}else {int first=(shell_view==2||shell_view==3)?6:4,rows=(shell_view==2||shell_view==3)?17:19;if(mx>=LIST_X&&mx<80&&my>=first&&my<first+rows&&*top+my-first<count)*sel=*top+my-first;}return 1;}
 if(shell_view==5){if(k==13)network_action(DN_SAVER,*sel);if(k=='p'||k=='P')network_action(DN_PREVIEW,(unsigned)view_sel[5]);if(k=='i'||k=='I')network_idle_edit();}
 if(shell_view==6&&(k==13||k=='h'||k=='H'))network_utility_run(*sel,k!=13);
 if((shell_view==2||shell_view==3)&&found>=0){if(k=='d'||k=='D')network_action(DN_DISCONNECT,found);if(k==13&&ds_net_client(found,&c)){sprintf(msg,"%s at %s: %s. %lu bytes, %lu seconds. %s",c.user,c.address,c.status,c.bytes,c.seconds,c.file);info(msg);}}
 return 1;
}
static void network_page(int page){shell_view=page==1?2:page==2?1:1;main_valid=0;}
static int network_wait(void){int k,s;for(;;){s=ds_net_drain(0);if(s==1)return 1;main_draw(1);window(3,8,74,7,"Finishing FTP transfers");put(5,10,70,A_PANEL,"Waiting for transfers and connections before launching.");put(5,12,70,A_PANEL,"Cancel to stay in LOC SHELL with FTP still running.");dialog_keys("~Esc~ Cancel launch");k=event();if(k==-3){ds_net_drain(1);quit_app=1;return 0;}if(k==27){ds_net_drain(1);main_valid=0;return 0;}}}
