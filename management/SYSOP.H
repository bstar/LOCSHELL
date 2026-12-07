/* SYSOP conversation: a small non-blocking IRC client for the SYSOP relay
   (management/sysop.py). Included in the generated FTPSRV translation unit,
   serviced from ds_net_poll after shellService has driven the packets.
   Settings come from C:\LOCSHELL\SYSOP.CFG:
     SERVER 192.168.86.57   PORT 6667   NICK GREENTREE
     PASSWORD secret        CHANNEL #greentree   SYSOP SYSOP
   GPL-3.0-or-later. */
#define SYSOP_CFG "C:\\LOCSHELL\\SYSOP.CFG"
/* Scrollback: variable-length records (kind, who\0, text\0) packed in far
   memory, oldest dropped first. sysopFirst numbers the oldest line so the
   view can stay on a line while new ones arrive. */
#define SYSOP_LOG 12288U
#define SYSOP_MAX 256
#define SYSOP_TEXT 420
static char far sysopLog[SYSOP_LOG];
static unsigned far sysopOff[SYSOP_MAX];
static unsigned sysopUsed=0,sysopCount=0,sysopUnread=0,sysopChanged=0,sysopChat=0,sysopHistory=0;
static unsigned long sysopFirst=0;
/* Agent status from the relay's SYSOPSTATE heartbeat. */
static unsigned sysopAgent=DS_AGENT_UNKNOWN,sysopQueued=0;
static unsigned long sysopElapsed=0,sysopQuiet=0;
static clockTicks_t sysopBeat=0,sysopWatch=0,sysopTick=0;
static char far sysopDetail[72];
static unsigned sysopState=DS_SYSOP_OFF,sysopPort=6667,sysopBackoff=5,sysopJoined=0,sysopLoaded=0,sysopSignedOn=0,sysopMissing=0;
static IpAddr_t sysopServer;
static char sysopNick[17],sysopWant[17],sysopPass[40],sysopChannel[24],sysopBot[17],sysopReason[64];
static TcpSocket *sysopSock=NULL,*sysopClosing=NULL;
static clockTicks_t sysopNext=0,sysopStarted=0,sysopHeard=0,sysopPinged=0;
static char sysopIn[512];static unsigned sysopInLen=0;
static char sysopOut[600];static unsigned sysopOutLen=0;

static void sysopAdd(char kind,const char*who,const char*text){
 unsigned w=0,t=0,i,size;char far*d;
 while(w<16&&who[w])w++;
 while(t<SYSOP_TEXT&&text[t])t++;
 size=w+t+3;
 while(sysopCount&&(sysopUsed+size>SYSOP_LOG||sysopCount>=SYSOP_MAX)){
  unsigned gone=sysopCount>1?sysopOff[1]:sysopUsed;
  memmove(sysopLog,sysopLog+gone,sysopUsed-gone);sysopUsed-=gone;
  for(i=1;i<sysopCount;i++)sysopOff[i-1]=sysopOff[i]-gone;
  sysopCount--;sysopFirst++;
 }
 d=sysopLog+sysopUsed;sysopOff[sysopCount++]=sysopUsed;sysopUsed+=size;
 *d++=kind;
 for(i=0;i<w;i++)*d++=who[i];*d++=0;
 for(i=0;i<t;i++)*d++=(unsigned char)text[i]<32?' ':text[i];*d=0;
 if(kind!='I')sysopChat=1;
 if((kind=='S'||kind=='O')&&!sysopHistory)sysopUnread++;
 sysopChanged=1;
}
static unsigned sysopTicksToSeconds(clockTicks_t ticks){return (unsigned)(ticks*11UL/200UL);}
/* \001SYSOPSTATE phase elapsed quiet queued detail\001 from the SYSOP bot. */
static void sysopStatus(char*text){
 static const char*phases[]={"idle","working","approval","done","failed","cancelled"};
 char phase[12],*end;unsigned long elapsed=0,quiet=0;unsigned queued=0,agent=DS_AGENT_UNKNOWN,i;int n=0;
 if(sscanf(text,"%11s %lu %lu %u %n",phase,&elapsed,&quiet,&queued,&n)<4)return;
 for(i=0;i<6;i++)if(!strcmp(phase,phases[i]))agent=DS_AGENT_IDLE+i;
 if(!n)n=(int)strlen(text);
 text+=n;end=strchr(text,1);if(end)*end=0;
 /* (No _fstrncmp: the C library segment is full.) */
 if(agent!=sysopAgent||queued!=sysopQueued)sysopChanged=1;
 sysopAgent=agent;sysopElapsed=elapsed;sysopQuiet=quiet;sysopQueued=queued;sysopBeat=TIMER_GET_CURRENT();
 for(i=0;i<sizeof sysopDetail-1&&text[i];i++){char c=(unsigned char)text[i]<32?' ':text[i];if(sysopDetail[i]!=c){sysopDetail[i]=c;sysopChanged=1;}}
 if(sysopDetail[i]){sysopDetail[i]=0;sysopChanged=1;}
}
static void sysopSay(const char*reason){strncpy(sysopReason,reason,sizeof sysopReason-1);sysopReason[sizeof sysopReason-1]=0;sysopChanged=1;}
static int sysopConfig(void){
 FILE*f=fopen(SYSOP_CFG,"r");char line[100],key[16],value[80];unsigned a,b,c,d;int server=0;
 sysopLoaded=1;sysopMissing=!f;
 if(!f){sysopState=DS_SYSOP_OFF;sysopSay("Not set up: C:\\LOCSHELL\\SYSOP.CFG is missing.");return 0;}
 strcpy(sysopWant,"GREENTREE");strcpy(sysopChannel,"#greentree");strcpy(sysopBot,"SYSOP");*sysopPass=0;sysopPort=6667;
 while(fgets(line,sizeof line,f)){
  *value=0;if(sscanf(line,"%15s %79s",key,value)<1||*key=='#'||*key==';')continue;
  if(!stricmp(key,"SERVER")&&sscanf(value,"%u.%u.%u.%u",&a,&b,&c,&d)==4&&a<256&&b<256&&c<256&&d<256){sysopServer[0]=a;sysopServer[1]=b;sysopServer[2]=c;sysopServer[3]=d;server=1;}
  else if(!stricmp(key,"PORT")&&atoi(value)>0)sysopPort=(unsigned)atoi(value);
  else if(!stricmp(key,"NICK")&&*value)strncpy(sysopWant,value,sizeof sysopWant-1);
  else if(!stricmp(key,"PASSWORD"))strncpy(sysopPass,value,sizeof sysopPass-1);
  else if(!stricmp(key,"CHANNEL")&&*value=='#')strncpy(sysopChannel,value,sizeof sysopChannel-1);
  else if(!stricmp(key,"SYSOP")&&*value)strncpy(sysopBot,value,sizeof sysopBot-1);
 }
 fclose(f);
 if(!server){sysopState=DS_SYSOP_OFF;sysopSay("SYSOP.CFG needs SERVER as a numeric address.");return 0;}
 strcpy(sysopNick,sysopWant);
 if(sysopState==DS_SYSOP_OFF){sysopState=DS_SYSOP_WAITING;sysopBackoff=1;sysopNext=TIMER_GET_CURRENT()-TIMER_MS_TO_TICKS(2000UL);}
 return 1;
}
static void sysopWrite(const char*text){unsigned n=strlen(text);if(sysopOutLen+n+2>sizeof sysopOut)return;memcpy(sysopOut+sysopOutLen,text,n);sysopOutLen+=n;sysopOut[sysopOutLen++]='\r';sysopOut[sysopOutLen++]='\n';}
static void sysopFlush(void){
 while(sysopSock&&sysopOutLen){int16_t n=sysopSock->send((uint8_t*)sysopOut,sysopOutLen);if(n<=0)return;memmove(sysopOut,sysopOut+n,sysopOutLen-n);sysopOutLen-=n;}
}
static void sysopDrop(const char*reason,unsigned retry){
 if(sysopSock){sysopFlush();sysopSock->closeNonblocking();sysopClosing=sysopSock;sysopSock=NULL;}
 if(sysopJoined)sysopAdd('I',"","Disconnected from SYSOP.");
 sysopJoined=sysopHistory=0;sysopInLen=sysopOutLen=0;sysopAgent=DS_AGENT_UNKNOWN;
 sysopState=retry?DS_SYSOP_WAITING:DS_SYSOP_OFF;sysopBackoff=retry;sysopNext=TIMER_GET_CURRENT();sysopSay(reason);
}
static void sysopConnect(void){
 if(!sysopConfig())return;
 sysopSock=TcpSocketMgr::getSocket();
 if(!sysopSock){sysopDrop("No free network socket; FTP is using them all.",30);return;}
 if(sysopSock->setRecvBuffer(1024)||sysopSock->connectNonBlocking(4096+rand()%1024,sysopServer,sysopPort)){
  TcpSocketMgr::freeSocket(sysopSock);sysopSock=NULL;sysopDrop("Could not open a connection to the relay.",sysopBackoff);return;}
 sysopState=DS_SYSOP_CONNECTING;sysopStarted=TIMER_GET_CURRENT();sysopJoined=sysopSignedOn=0;
 {char r[64];sprintf(r,"Connecting to %u.%u.%u.%u:%u...",sysopServer[0],sysopServer[1],sysopServer[2],sysopServer[3],sysopPort);sysopSay(r);}
}
static void sysopLine(char*line){
 static char none[1];char*from=none,*cmd,*arg,*text=none,*bang,*p;
 if(*line==':'){from=line+1;line=strchr(line,' ');if(!line)return;*line++=0;if((bang=strchr(from,'!'))!=NULL)*bang=0;}
 while(*line==' ')line++;
 cmd=line;p=strstr(line," :");if(p){*p=0;text=p+2;}
 arg=strchr(cmd,' ');if(arg){*arg++=0;while(*arg==' ')arg++;}else arg=none;
 if(!stricmp(cmd,"PING")){char pong[80];sprintf(pong,"PONG :%.60s",*text?text:arg);sysopWrite(pong);return;}
 if(!strcmp(cmd,"001")){char join[40];
  /* After a restart or a game the scrollback is empty: ask for the recent conversation. */
  if(!sysopChat){sysopWrite("HISTORY 80");sysopHistory=1;}
  sprintf(join,"JOIN %s",sysopChannel);sysopWrite(join);sysopSay("Signed in; joining the conversation...");return;}
 if(!strcmp(cmd,"433")||!strcmp(cmd,"432")){unsigned n=strlen(sysopNick);char nick[30];if(n<15){sysopNick[n]='_';sysopNick[n+1]=0;}sprintf(nick,"NICK %s",sysopNick);sysopWrite(nick);return;}
 if(!strcmp(cmd,"464")){sysopDrop("The relay refused the password in SYSOP.CFG.",60);return;}
 if(!stricmp(cmd,"ERROR")){char r[64];sprintf(r,"Relay closed the link: %.40s",text);sysopDrop(r,sysopBackoff);return;}
 if(!stricmp(cmd,"JOIN")&&!stricmp(from,sysopNick)){
  sysopState=DS_SYSOP_ONLINE;sysopBackoff=5;sysopJoined=1;sysopHistory=0;sysopSay("");
  {char r[80];sprintf(r,"Connected. Ask %s anything; changes wait for your yes.",sysopBot);sysopAdd('I',"",r);}return;}
 if((!stricmp(cmd,"PRIVMSG")||!stricmp(cmd,"NOTICE"))&&*from){
  char target[30];sscanf(arg,"%29s",target);
  if(stricmp(target,sysopChannel)&&stricmp(target,sysopNick))return;
  if(!strncmp(text,"\001SYSOPSTATE ",12)){if(!stricmp(from,sysopBot))sysopStatus(text+12);return;}
  if(!strncmp(text,"\001ACTION ",8)){text+=8;p=strchr(text,1);if(p)*p=0;}
  else if(*text==1)return;
  sysopAdd(!stricmp(from,sysopBot)?'S':!stricmp(from,sysopNick)?'M':'O',from,text);
 }
}
static void sysopService(void){
 if(sysopClosing&&sysopClosing->isCloseDone()){TcpSocketMgr::freeSocket(sysopClosing);sysopClosing=NULL;}
 clockTicks_t now=TIMER_GET_CURRENT();
 if(!sysopLoaded&&!sysopConfig())return;
 if(sysopState==DS_SYSOP_OFF){
  /* Pick up a SYSOP.CFG copied over FTP without a restart. */
  if(sysopMissing&&Timer_diff(sysopNext,now)>TIMER_MS_TO_TICKS(10000UL)){sysopNext=now;if(access(SYSOP_CFG,0)==0)sysopConfig();}
  return;
 }
 if(sysopState==DS_SYSOP_WAITING){
  /* One link at a time: the old socket finishes closing first (at most 15 s). */
  if(sysopClosing)return;
  if(Timer_diff(sysopNext,now)<TIMER_MS_TO_TICKS(1000UL*sysopBackoff))return;
  sysopBackoff=sysopBackoff>=30?60:sysopBackoff*2;
  sysopConnect();return;
 }
 if(!sysopSock)return;
 if(sysopState==DS_SYSOP_CONNECTING&&!sysopSignedOn){
  if(sysopSock->isConnectComplete()){
   char line[80];sysopHeard=sysopPinged=now;sysopSignedOn=1;
   if(*sysopPass){sprintf(line,"PASS %s",sysopPass);sysopWrite(line);}
   sprintf(line,"NICK %s",sysopNick);sysopWrite(line);
   sprintf(line,"USER %s 0 * :LOC SHELL",sysopNick);sysopWrite(line);
   sysopSay("Signing in...");
  } else {
   if(sysopSock->isClosed()||Timer_diff(sysopStarted,now)>TIMER_MS_TO_TICKS(15000UL)){sysopDrop("The relay did not answer. Is sysop.py serve running?",sysopBackoff);}
   return;
  }
 }
 for(;;){
  int16_t n=sysopSock->recv((uint8_t*)sysopIn+sysopInLen,sizeof sysopIn-1-sysopInLen);
  if(n<=0)break;
  sysopInLen+=n;sysopHeard=now;
  for(;;){
   char*end=(char*)memchr(sysopIn,'\n',sysopInLen);
   if(!end){if(sysopInLen>=sizeof sysopIn-1)sysopInLen=0;break;}
   unsigned used=(unsigned)(end-sysopIn)+1;*end=0;if(end>sysopIn&&end[-1]=='\r')end[-1]=0;
   sysopLine(sysopIn);
   if(!sysopSock)return;
   memmove(sysopIn,sysopIn+used,sysopInLen-used);sysopInLen-=used;
  }
 }
 /* The relay drops clients silent for five minutes. */
 if(Timer_diff(sysopPinged,now)>TIMER_MS_TO_TICKS(120000UL)){sysopPinged=now;sysopWrite("PING :LOCSHELL");}
 if(Timer_diff(sysopHeard,now)>TIMER_MS_TO_TICKS(400000UL)){sysopDrop("The relay stopped answering.",5);return;}
 /* The working timer and spinner tick once a second, but only while the SYSOP view is on screen. */
 if(sysopAgent==DS_AGENT_WORKING&&Timer_diff(sysopWatch,now)<TIMER_MS_TO_TICKS(3000UL)&&Timer_diff(sysopTick,now)>=TIMER_MS_TO_TICKS(1000UL)){sysopTick=now;sysopChanged=1;}
 sysopFlush();
 if(sysopSock->isRemoteClosed())sysopDrop("The relay closed the connection.",sysopBackoff);
}
static void sysopShutdown(void){
 if(!sysopSock)return;
 sysopWrite("QUIT :Running a program");sysopFlush();
 sysopSock->closeNonblocking();
 clockTicks_t start=TIMER_GET_CURRENT();
 while(!sysopSock->isCloseDone()&&Timer_diff(start,TIMER_GET_CURRENT())<TIMER_MS_TO_TICKS(1000UL))Utils::processPackets();
 sysopSock=NULL;
}
extern "C" void ds_sysop_status(DNSysop*s){
 unsigned i;
 memset(s,0,sizeof *s);
 if(!sysopLoaded&&shellOnline)sysopConfig();
 s->state=shellOnline?sysopState:DS_SYSOP_OFF;s->unread=sysopUnread;s->lines=sysopCount;s->first=sysopFirst;
 s->agent=sysopJoined?sysopAgent:DS_AGENT_UNKNOWN;s->queued=sysopQueued;s->elapsed=sysopElapsed;
 if(s->agent==DS_AGENT_WORKING){
  unsigned since=sysopTicksToSeconds(Timer_diff(sysopBeat,TIMER_GET_CURRENT()));
  s->elapsed+=since;s->quiet=sysopQuiet+since;s->stale=since;
 }
 for(i=0;i<sizeof s->detail-1&&sysopDetail[i];i++)s->detail[i]=sysopDetail[i];
 if(sysopLoaded&&sysopState!=DS_SYSOP_OFF)sprintf(s->server,"%u.%u.%u.%u:%u",sysopServer[0],sysopServer[1],sysopServer[2],sysopServer[3],sysopPort);
 strncpy(s->nick,sysopNick,sizeof s->nick-1);strncpy(s->sysop,*sysopBot?sysopBot:"SYSOP",sizeof s->sysop-1);strncpy(s->channel,sysopChannel,sizeof s->channel-1);
 strncpy(s->reason,shellOnline?sysopReason:"The network is offline, so SYSOP is unavailable.",sizeof s->reason-1);
}
extern "C" int ds_sysop_line(unsigned i,DNSysopLine*out){
 unsigned k;const char far*l;
 if(i>=sysopCount)return 0;
 l=sysopLog+sysopOff[i];
 out->kind=*l++;
 for(k=0;k<sizeof out->who-1&&*l;k++)out->who[k]=*l++;out->who[k]=0;l++;
 for(k=0;k<sizeof out->text-1&&*l;k++)out->text[k]=*l++;out->text[k]=0;
 return 1;
}
extern "C" DNResult ds_sysop_send(const char*text,char*msg,unsigned cap){
 char line[230];
 *msg=0;
 while(*text==' ')text++;
 if(!*text)return DN_OK;
 if(sysopState!=DS_SYSOP_ONLINE||!sysopSock){strncpy(msg,sysopState==DS_SYSOP_OFF?sysopReason:"Not connected to SYSOP yet. F5 retries now.",cap-1);msg[cap-1]=0;return DN_ERROR;}
 if(sysopOutLen+strlen(text)+40>sizeof sysopOut){strncpy(msg,"Still sending the last message; try again.",cap-1);msg[cap-1]=0;return DN_ERROR;}
 sprintf(line,"PRIVMSG %s :%.200s",sysopChannel,text);sysopWrite(line);sysopFlush();
 sysopAdd('M',sysopNick,text);
 return DN_OK;
}
extern "C" void ds_sysop_reconnect(void){
 if(sysopSock)sysopDrop("Reconnecting...",1);
 sysopState=DS_SYSOP_OFF;
 if(sysopConfig())sysopSay("Reconnecting...");
}
/* Called while the SYSOP view is drawn: clears the unread count and keeps its clock ticking. */
extern "C" void ds_sysop_seen(void){sysopUnread=0;sysopWatch=TIMER_GET_CURRENT();}
