#define _DEFAULT_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include "retry.h"
typedef struct {int unused;} LSError;
typedef bool (*Callback)(void*,void*,void*);
static RetryState retries;
static uint64_t clock_ms=10000;
static unsigned stopped,canceled,foreground_calls,piccap_calls,stop_calls;
static bool fail_calls;
static char last_uri[128],piccap_uri[128];
static Callback foreground_cb,media_cb;
static unsigned media_calls;
static const char *media_answer="[]"; /* what the live media probe reports in cycle() */
static void *foreground_ctx;
static uint64_t milliseconds(void){return clock_ms;}
static void release_capture(bool clear){(void)clear;stopped++;}
static const char *payload(void *m){return m;}
static void error_init(LSError *e){(void)e;}
static void error_free(LSError *e){(void)e;}
#define PICCAP_BINARY "/bin/sh"
#define HANDOVER_PREF "/tmp/hyperdrm-test-hdmi-input-handover.json"
#include "target.h"
#include "handover.h"
static bool mock_call(void *h,const char *uri,const char *data,Callback cb,void *ctx,unsigned long *token,LSError *e){
 (void)h;(void)data;(void)e;
 if(fail_calls)return false;
 static unsigned long next_token;*token=++next_token;
 snprintf(last_uri,sizeof(last_uri),"%s",uri);
 if(!strcmp(uri,HDMI_FOREGROUND_URI)){foreground_calls++;foreground_cb=cb;foreground_ctx=ctx;}
 else if(strstr(uri,"getActivePipelines")){media_calls++;media_cb=cb;}
 else {piccap_calls++;if(strstr(uri,"/stop"))stop_calls++;snprintf(piccap_uri,sizeof(piccap_uri),"%s",uri);}
 return true;
}
static bool mock_cancel(void *h,unsigned long token,LSError *e){(void)h;(void)token;(void)e;canceled++;return true;}
/* Deliver the pending foreground reply for an app id (NULL: malformed reply). */
static void foreground(const char *app){
 char json[160];
 if(app)snprintf(json,sizeof(json),"{\"returnValue\":true,\"appId\":\"%s\"}",app);
 else snprintf(json,sizeof(json),"{\"returnValue\":false}");
 assert(foreground_cb);foreground_cb(NULL,json,foreground_ctx);
}
static void answer(int command,bool running,bool connected);
static void answer_status(void){
 /* A running, connected PicCap answers its periodic status probe. */
 if(piccap_busy && strstr(piccap_uri,"/status") && capture_source==SOURCE_PICCAP)answer(0,true,true);
}
static void answer(int command,bool running,bool connected){
 char json[128];snprintf(json,sizeof(json),"{\"returnValue\":true,\"isRunning\":%s,\"connected\":%s}",running?"true":"false",connected?"true":"false");
 piccap_reply(NULL,json,(void*)(intptr_t)command);
}
/* One poll cycle: let the controller ask, answer, advance one poll period. */
static bool cycle(const char *app){
 bool owned=handover_tick(true);
 answer_status();
 if(media_busy && media_cb)media_cb(NULL,(void*)media_answer,NULL);
 if(hdmi_input.busy)foreground(app);
 clock_ms+=HDMI_POLL_MS;
 return owned;
}
static void confirm_stop(void){answer(2,true,false);answer(0,false,false);assert(!piccap_owned && capture_source==SOURCE_HISTOGRAM);}
int main(void){
 (void)target_save;(void)target_load;(void)target_open;(void)handover_save;(void)handover_load;
 (void)retry_failure;(void)retry_take;(void)retry_update;(void)source_save;(void)select_manual_source;(void)retry_pause;
 assert(playback_json_init(&playback_json));call_once=mock_call;cancel_call=mock_cancel;
 assert(hdmi_input.delay_ms==HDMI_DELAY_DEFAULT_MS && HDMI_DELAY_DEFAULT_MS==2000);
 hdmi_input.delay_ms=0; /* the sections below test detection; the delay has its own section */

 /* App id parsing is exact. */
 assert(hdmi_input_from_app("com.webos.app.hdmi1")==1);
 assert(hdmi_input_from_app("com.webos.app.hdmi4")==4);
 assert(hdmi_input_from_app("com.webos.app.hdmi5")==0);
 assert(hdmi_input_from_app("com.webos.app.hdmi0")==0);
 assert(hdmi_input_from_app("com.webos.app.hdmi")==0);
 assert(hdmi_input_from_app("com.webos.app.hdmi12")==0);
 assert(hdmi_input_from_app("com.webos.app.hdmi1x")==0);
 assert(hdmi_input_from_app("com.webos.app.livetv")==0);
 assert(hdmi_input_from_app("com.disney.disneyplus-prod")==0);
 assert(hdmi_input_from_app("")==0 && hdmi_input_from_app(NULL)==0);

 /* Mask serialization and strict parsing. */
 char text[16];unsigned mask=99;
 hdmi_input_mask_json(0,text,sizeof(text));assert(!strcmp(text,"[]"));
 hdmi_input_mask_json(5,text,sizeof(text));assert(!strcmp(text,"[1,3]"));
 hdmi_input_mask_json(HDMI_MASK_ALL,text,sizeof(text));assert(!strcmp(text,"[1,2,3,4]"));
 void *root=playback_json.parse("{\"a\":[1,3],\"b\":[0],\"c\":[5],\"d\":[\"1\"],\"e\":7,\"f\":[1,2,3,4,1],\"g\":[]}");
 assert(hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"a"),&mask) && mask==5);
 assert(!hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"b"),&mask) && mask==5);
 assert(!hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"c"),&mask));
 assert(!hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"d"),&mask));
 assert(!hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"e"),&mask));
 assert(!hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"f"),&mask));
 assert(!hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"missing"),&mask));
 assert(hdmi_input_mask_parse(&playback_json,playback_field(&playback_json,root,"g"),&mask) && mask==0);
 playback_json.put(root);

 /* Without any enabled input nothing is polled and nothing changes. */
 requested_source=MODE_AUTO;handover_enabled=false;next_media_probe=UINT64_MAX;
 for(int i=0;i<2000;i++){assert(!handover_tick(true));clock_ms+=5;}
 assert(foreground_calls==0 && piccap_calls==0);

 /* Polling is bounded: a 5 ms service tick asks at most once per poll period,
  * and an unanswered request is cancelled by its timeout, not repeated. */
 hdmi_input.mask=1;
 uint64_t start=clock_ms;
 for(int i=0;i<12000;i++){handover_tick(true);clock_ms+=5;} /* 60 s, no replies */
 assert(foreground_calls<=(clock_ms-start)/HDMI_POLL_MS+1);
 assert(foreground_calls>=(clock_ms-start)/(HDMI_REPLY_TIMEOUT_MS+HDMI_POLL_MS));
 assert(hdmi_input.active==0 && piccap_calls==0);
 /* A failing Luna call is retried on the poll period only. */
 hdmi_input_reset();foreground_calls=0;fail_calls=true;
 for(int i=0;i<2000;i++){handover_tick(true);clock_ms+=5;}
 assert(!hdmi_input.busy && hdmi_input.active==0 && piccap_calls==0);
 fail_calls=false;hdmi_input_reset();

 /* One reading is not enough; two identical readings confirm the input. */
 assert(!cycle("com.webos.app.hdmi1"));
 assert(hdmi_input.active==0 && piccap_calls==0);
 assert(!cycle("com.webos.app.hdmi1"));
 assert(hdmi_input.active==1 && hdmi_input_piccap());
 /* The next tick hands over without any media-pipeline evidence. */
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING && strstr(last_uri,"/getSettings"));
 assert(stopped==1);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 assert(strstr(last_uri,"/status")); /* forced path adopts or starts PicCap */
 answer(5,true,true);assert(capture_source==SOURCE_PICCAP);
 for(int i=0;i<10;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP);

 /* Switching to an app releases PicCap after confirmation. */
 assert(cycle("com.disney.disneyplus-prod") && capture_source==SOURCE_PICCAP);
 cycle("com.disney.disneyplus-prod");
 assert(!hdmi_input_piccap());
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STOPPING);
 confirm_stop();

 /* An input that is not enabled keeps the histogram. */
 handover_cooldown=0;
 for(int i=0;i<5;i++)assert(!cycle("com.webos.app.hdmi2"));
 assert(hdmi_input.active==2 && !hdmi_input_piccap() && capture_source==SOURCE_HISTOGRAM);

 /* Alternating readings never confirm, so the source cannot flap. */
 unsigned before=piccap_calls;
 for(int i=0;i<40;i++)assert(!cycle(i%2?"com.webos.app.hdmi1":"com.webos.app.home"));
 assert(piccap_calls==before && capture_source==SOURCE_HISTOGRAM);

 /* Malformed or failed replies leave the last state until it goes stale. */
 cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");
 assert(hdmi_input.active==1);
 handover_tick(true);assert(capture_source==SOURCE_PICCAP_STARTING);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 answer(5,true,true);assert(capture_source==SOURCE_PICCAP);
 /* Failed replies keep PicCap until the stale window ends, then fall back. */
 uint64_t confirmed=hdmi_input.confirmed_at;unsigned guard=0;
 while(capture_source==SOURCE_PICCAP){cycle(NULL);assert(++guard<20);}
 assert(hdmi_input.active==0 && capture_source==SOURCE_PICCAP_STOPPING);
 assert(clock_ms>=confirmed+HDMI_STALE_MS && clock_ms<=confirmed+HDMI_STALE_MS+2*HDMI_POLL_MS);
 confirm_stop();

 /* Regression: one hung request (no reply, cancelled by timeout) must not
  * stop PicCap when the retry is answered late. */
 hdmi_input_reset();handover_cooldown=0;
 cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");
 handover_tick(true);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 answer(5,true,true);assert(capture_source==SOURCE_PICCAP);
 for(int round=0;round<3;round++){
  uint64_t stop_at;
  /* answered poll, then a hung one, then the retry answered after 2.4 s */
  handover_tick(true);answer_status();if(hdmi_input.busy)foreground("com.webos.app.hdmi1");
  clock_ms+=HDMI_POLL_MS;handover_tick(true);answer_status();assert(hdmi_input.busy);
  stop_at=clock_ms+HDMI_REPLY_TIMEOUT_MS+HDMI_POLL_MS;
  while(clock_ms<stop_at){clock_ms+=5;handover_tick(true);answer_status();}
  assert(hdmi_input.busy);clock_ms+=HDMI_REPLY_TIMEOUT_MS-100;handover_tick(true);answer_status();
  foreground("com.webos.app.hdmi1");
  assert(capture_source==SOURCE_PICCAP && hdmi_input.active==1);
 }
 /* After a hung request the next one waits a poll period (no instant resend). */
 {uint64_t before_calls=foreground_calls;clock_ms+=HDMI_POLL_MS;handover_tick(true);assert(hdmi_input.busy);
  uint64_t sent=clock_ms;while(hdmi_input.busy){clock_ms+=5;handover_tick(true);answer_status();}
  assert(clock_ms>=sent+HDMI_REPLY_TIMEOUT_MS);
  for(int i=0;i<(int)(HDMI_POLL_MS/5)-1;i++){clock_ms+=5;handover_tick(true);answer_status();}
  assert(foreground_calls==before_calls+1);
  foreground_cb=NULL;clock_ms+=10;handover_tick(true);answer_status();assert(hdmi_input.busy);foreground("com.webos.app.hdmi1");}
 assert(capture_source==SOURCE_PICCAP);

 /* Regression: manual PicCap -> Auto while a PicCap input is on screen keeps
  * PicCap running without a stop/start. */
 requested_source=MODE_PICCAP;
 for(int i=0;i<3;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP);
 requested_source=MODE_AUTO;
 for(int i=0;i<5;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP);
 cycle("com.webos.app.home");cycle("com.webos.app.home");
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STOPPING);
 confirm_stop();

 /* A reply from a superseded request is ignored. */
 hdmi_input_reset();handover_cooldown=0;
 handover_tick(true);assert(hdmi_input.busy);
 Callback old_cb=foreground_cb;void *old_ctx=foreground_ctx;
 hdmi_input_cancel();
 old_cb(NULL,"{\"returnValue\":true,\"appId\":\"com.webos.app.hdmi1\"}",old_ctx);
 old_cb(NULL,"{\"returnValue\":true,\"appId\":\"com.webos.app.hdmi1\"}",old_ctx);
 assert(hdmi_input.active==0 && hdmi_input.candidate==0);

 /* Manual HyperDRM mode ignores HDMI preferences and stops polling. */
 hdmi_input_reset();
 cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");assert(hdmi_input.active==1);
 requested_source=MODE_HYPERDRM;
 assert(!handover_tick(true));
 assert(hdmi_input.active==0 && !hdmi_input.busy && capture_source==SOURCE_HISTOGRAM);
 before=foreground_calls;
 for(int i=0;i<1000;i++){handover_tick(true);clock_ms+=5;}
 assert(foreground_calls==before);

 /* Display off (allow_capture false) clears the rule and stops PicCap. */
 requested_source=MODE_AUTO;handover_cooldown=0;hdmi_input_reset();
 cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 answer(5,true,true);
 assert(handover_tick(false) && capture_source==SOURCE_PICCAP_STOPPING && hdmi_input.active==0);
 confirm_stop();

 /* Settle delay: PicCap is used only after a reading taken at least delay_ms
  * after the input's first reading; the histogram runs meanwhile. */
 hdmi_input.delay_ms=2000;hdmi_input.mask=1|4;requested_source=MODE_AUTO;handover_cooldown=0;hdmi_input_reset();
 for(int i=0;i<3;i++)cycle("com.webos.app.home");
 uint64_t first=clock_ms;                     /* first HDMI 1 reading happens in this cycle */
 assert(!cycle("com.webos.app.hdmi1"));
 assert(!cycle("com.webos.app.hdmi1"));        /* confirmed at first+1000, delay not passed */
 assert(hdmi_input.active==1 && hdmi_input.active_since==first && hdmi_input_pending() && !hdmi_input_piccap());
 /* Time alone never passes the delay: without a newer reading PicCap waits. */
 for(int i=0;i<300;i++){assert(!handover_tick(true) && capture_source==SOURCE_HISTOGRAM);clock_ms+=5;if(hdmi_input.busy)break;}
 /* The reading taken at first+2000 passes it. */
 while(clock_ms<first+2000){handover_tick(true);answer_status();clock_ms+=5;}
 if(!hdmi_input.busy){handover_tick(true);}
 assert(hdmi_input.busy);foreground("com.webos.app.hdmi1");
 assert(hdmi_input_piccap() && !hdmi_input_pending());
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 answer(5,true,true);assert(capture_source==SOURCE_PICCAP);
 for(int i=0;i<5;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP);
 /* Regression: raising the delay while PicCap runs does not stop it. */
 hdmi_input.delay_ms=10000;
 for(int i=0;i<12;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP);
 hdmi_input.delay_ms=2000;
 /* A single odd reading does not restart the delay. */
 cycle("com.webos.app.home");
 for(int i=0;i<3;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP && hdmi_input_piccap());
 /* Switching to another PicCap input waits for that input's delay too. */
 cycle("com.webos.app.hdmi3");cycle("com.webos.app.hdmi3");
 assert(hdmi_input.active==3 && hdmi_input_pending());
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STOPPING);
 confirm_stop();
 handover_cooldown=0;guard=0;
 while(!hdmi_input_piccap()){assert(!cycle("com.webos.app.hdmi3") && ++guard<10);}
 assert(hdmi_input.confirmed_at>=hdmi_input.active_since+2000);
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 answer(5,true,true);
 cycle("com.webos.app.home");cycle("com.webos.app.home");
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STOPPING);
 confirm_stop();
 /* Regression: with the default 2 s, leaving after about 1.5 s never starts
  * PicCap, even though the delay runs out before the leave is confirmed. */
 handover_cooldown=0;before=piccap_calls;hdmi_input_reset();
 for(int round=0;round<20;round++){
  cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");   /* on HDMI 1 for two readings */
  cycle("com.webos.app.home");cycle("com.webos.app.home");     /* user already left */
  for(int i=0;i<400;i++){assert(!handover_tick(true));answer_status();clock_ms+=5;if(hdmi_input.busy){foreground("com.webos.app.home");}}
 }
 assert(piccap_calls==before && capture_source==SOURCE_HISTOGRAM);
 /* A stale timeout restarts the delay. */
 hdmi_input_reset();cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");
 while(!hdmi_input_piccap())cycle("com.webos.app.hdmi1");
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);
 answer(5,true,true);
 guard=0;while(capture_source==SOURCE_PICCAP){cycle(NULL);assert(++guard<20);}
 assert(!hdmi_input.settled && hdmi_input.active==0);
 confirm_stop();
 /* The maximum delay is honored and delay 0 is immediate. */
 hdmi_input.delay_ms=HDMI_DELAY_MAX_MS;hdmi_input_reset();handover_cooldown=0;
 first=clock_ms;cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");
 assert(hdmi_input.active_since==first);
 while(!hdmi_input_piccap()){assert(cycle("com.webos.app.hdmi1")==false);}
 assert(hdmi_input.confirmed_at>=first+HDMI_DELAY_MAX_MS && hdmi_input.confirmed_at<first+HDMI_DELAY_MAX_MS+HDMI_POLL_MS+1);
 hdmi_input.delay_ms=0;hdmi_input_reset();
 cycle("com.webos.app.hdmi1");cycle("com.webos.app.hdmi1");assert(hdmi_input_piccap());
 hdmi_input.mask=1;hdmi_input_reset();
 const char *none="[]";
 #define START_PICCAP() do{piccap_reply(NULL,"{\"returnValue\":true,\"address\":\"127.0.0.1\",\"port\":19400,\"unix-socket\":false}",(void*)(intptr_t)3);answer(5,true,true);assert(capture_source==SOURCE_PICCAP);}while(0)
 /* The media probe runs for the HDMI rule even without Auto PicCap, at most once a second. */
 hdmi_input.mask=1;hdmi_input.delay_ms=2000;handover_enabled=false;requested_source=MODE_AUTO;
 hdmi_input_reset();handover_cooldown=0;next_media_probe=0;media_busy=false;
 unsigned media_before=media_calls;uint64_t probe_start=clock_ms;
 for(int i=0;i<2000;i++){handover_tick(true);answer_status();if(media_busy){media_reply(NULL,(void*)none,NULL);}clock_ms+=5;}
 assert(media_calls>media_before && media_calls-media_before<=(clock_ms-probe_start)/1000+1);
 hdmi_input_reset();

 /* Wait after the histogram start: no PicCap start until piccap_histogram_wait_ms
  * after the last histogram initialization; the histogram runs meanwhile. */
 assert(piccap_histogram_wait_ms==PICCAP_HISTOGRAM_WAIT_DEFAULT_MS && PICCAP_HISTOGRAM_WAIT_DEFAULT_MS==20000);
 histogram_started_at=clock_ms;before=piccap_calls;uint64_t init_at=clock_ms;
 guard=0;while(!hdmi_input_piccap()){assert(!cycle("com.webos.app.hdmi1") && ++guard<10);}
 assert(piccap_wait_until()==0); /* not due before the tick */
 while(clock_ms<init_at+PICCAP_HISTOGRAM_WAIT_DEFAULT_MS){
  assert(!cycle("com.webos.app.hdmi1") && capture_source==SOURCE_HISTOGRAM);
  assert(clock_ms>=init_at+PICCAP_HISTOGRAM_WAIT_DEFAULT_MS || piccap_wait_until()==init_at+PICCAP_HISTOGRAM_WAIT_DEFAULT_MS);
 }
 assert(piccap_calls==before);
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 START_PICCAP();
 /* Once running, a new wait value or a later histogram start changes nothing. */
 histogram_started_at=clock_ms;
 for(int i=0;i<5;i++)assert(cycle("com.webos.app.hdmi1") && capture_source==SOURCE_PICCAP);
 cycle("com.webos.app.home");cycle("com.webos.app.home");assert(handover_tick(true));confirm_stop();
 /* A histogram that ran long before (test X on the C5) does not delay PicCap. */
 handover_cooldown=0;hdmi_input_reset();histogram_started_at=clock_ms-40000;
 uint64_t enter=clock_ms;guard=0;while(!hdmi_input_piccap()){assert(!cycle("com.webos.app.hdmi1") && ++guard<10);}
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING && clock_ms-enter<=2000+2*HDMI_POLL_MS);
 START_PICCAP();cycle("com.webos.app.home");cycle("com.webos.app.home");handover_tick(true);confirm_stop();
 /* Bounded: a histogram reinitialized every 4 s cannot postpone PicCap beyond
  * the wait counted from when it became due. */
 handover_cooldown=0;hdmi_input_reset();
 guard=0;while(!hdmi_input_piccap()){histogram_started_at=clock_ms;assert(!cycle("com.webos.app.hdmi1") && ++guard<10);}
 uint64_t due_at=clock_ms;guard=0;
 while(capture_source==SOURCE_HISTOGRAM){
  if((clock_ms/1000)%4==0)histogram_started_at=clock_ms;
  cycle("com.webos.app.hdmi1");assert(++guard<40);
 }
 assert(clock_ms<=due_at+PICCAP_HISTOGRAM_WAIT_DEFAULT_MS+2*HDMI_POLL_MS);
 START_PICCAP();cycle("com.webos.app.home");cycle("com.webos.app.home");handover_tick(true);confirm_stop();
 /* Wait 0 disables it; manual PicCap mode keeps its immediate timing. */
 handover_cooldown=0;hdmi_input_reset();piccap_histogram_wait_ms=0;histogram_started_at=clock_ms;
 guard=0;while(!hdmi_input_piccap()){assert(!cycle("com.webos.app.hdmi1") && ++guard<10);}
 assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 START_PICCAP();cycle("com.webos.app.home");cycle("com.webos.app.home");handover_tick(true);confirm_stop();
 piccap_histogram_wait_ms=PICCAP_HISTOGRAM_WAIT_DEFAULT_MS;
 handover_cooldown=0;hdmi_input_reset();hdmi_input.mask=0;requested_source=MODE_PICCAP;histogram_started_at=clock_ms;init_at=clock_ms;
 drm_seen_at=clock_ms;assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
 (void)init_at; /* started in the first tick, no wait */
 START_PICCAP();requested_source=MODE_HYPERDRM;assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STOPPING);confirm_stop();
 requested_source=MODE_AUTO;hdmi_input.mask=1;histogram_started_at=0;drm_seen_at=0;

 /* Protected playback starts the same wait, even with a long-running histogram:
  * Disney+ for minutes, then HDMI 1 five seconds after the last SVP reading. */
 handover_cooldown=0;hdmi_input_reset();histogram_started_at=clock_ms-120000;next_media_probe=0;media_busy=false;
 media_answer="[{\"resource\":[{\"resource\":\"SVP_CPB\"}]}]";
 for(int i=0;i<5;i++)cycle("com.disney.disneyplus-prod");
 uint64_t last_drm=drm_seen_at;assert(last_drm && clock_ms-last_drm<=HDMI_POLL_MS);
 media_answer="[]";
 for(int i=0;i<4;i++)cycle("com.webos.app.home");
 guard=0;while(!hdmi_input_piccap()){assert(!cycle("com.webos.app.hdmi1") && ++guard<10);}
 assert(drm_seen_at==last_drm && piccap_wait_until()==0);
 while(capture_source==SOURCE_HISTOGRAM){assert(clock_ms<last_drm+PICCAP_HISTOGRAM_WAIT_DEFAULT_MS+2*HDMI_POLL_MS);cycle("com.webos.app.hdmi1");}
 assert(clock_ms>=last_drm+PICCAP_HISTOGRAM_WAIT_DEFAULT_MS);
 START_PICCAP();cycle("com.webos.app.home");cycle("com.webos.app.home");handover_tick(true);confirm_stop();
 /* Long after protected playback only the HDMI delay applies. */
 handover_cooldown=0;hdmi_input_reset();clock_ms+=60000;
 uint64_t entered=clock_ms;guard=0;while(capture_source==SOURCE_HISTOGRAM){cycle("com.webos.app.hdmi1");assert(++guard<6);}
 assert(clock_ms-entered<=2000+3*HDMI_POLL_MS);
 START_PICCAP();cycle("com.webos.app.home");cycle("com.webos.app.home");handover_tick(true);confirm_stop();
 histogram_started_at=0;drm_seen_at=0;handover_cooldown=0;hdmi_input_reset();

 hdmi_input.delay_ms=0;hdmi_input_reset();handover_cooldown=0;
 /* Manual HyperDRM mode with selected inputs runs no media probe either. */
 requested_source=MODE_HYPERDRM;media_busy=false;media_before=media_calls;
 for(int i=0;i<1000;i++){handover_tick(true);clock_ms+=5;}
 assert(media_calls==media_before);
 requested_source=MODE_AUTO;
 /* A hung media probe is cancelled by its deadline and retried, not stormed. */
 media_busy=false;next_media_probe=0;media_before=media_calls;canceled=0;
 for(int i=0;i<6000;i++){handover_tick(true);clock_ms+=5;}            /* 30 s, never answered */
 assert(media_calls-media_before<=11 && media_calls-media_before>=8);
 media_busy=false;

 /* Regression: an existing install (preference file without the HDMI fields)
  * keeps the previous timing. Auto PicCap for apps starts after its usual
  * ~2 s of clear samples and manual PicCap starts at once, even right after a
  * histogram start or protected playback; only selected HDMI inputs wait. */
 {
  FILE *old=fopen(HANDOVER_PREF,"w");assert(old);
  fputs("{\"piccapHandover\":true,\"sourceMode\":\"Auto\"}\n",old);fclose(old);
  /* Missing fields leave the current values untouched... */
  hdmi_input.mask=7;hdmi_input.delay_ms=1234;handover_enabled=false;requested_source=MODE_HYPERDRM;
  handover_load();
  assert(handover_enabled && requested_source==MODE_AUTO && hdmi_input.mask==7 && hdmi_input.delay_ms==1234);
  /* ...so a fresh process (defaults) loading the old file ends up with no
   * input selected and the default values; the timing below runs on that. */
  hdmi_input.mask=0;hdmi_input.delay_ms=HDMI_DELAY_DEFAULT_MS;piccap_histogram_wait_ms=PICCAP_HISTOGRAM_WAIT_DEFAULT_MS;
  handover_enabled=false;requested_source=MODE_HYPERDRM;hdmi_input_reset();
  handover_load();
  assert(handover_enabled && requested_source==MODE_AUTO && hdmi_input.mask==0 &&
         hdmi_input.delay_ms==2000 && piccap_histogram_wait_ms==20000);
  const char *clear_app="[{\"type\":\"media\",\"is_foreground\":true,\"resource\":[{\"resource\":\"VDEC\"}]}]";
  handover_cooldown=0;media_busy=false;next_media_probe=0;media_answer=clear_app;
  for(int pass=0;pass<3;pass++){
   histogram_started_at=pass>=1?clock_ms:0;drm_seen_at=pass==2?clock_ms:0;uint64_t begin=clock_ms;
   guard=0;while(capture_source==SOURCE_HISTOGRAM){cycle(NULL);assert(++guard<40);}
   assert(capture_source==SOURCE_PICCAP_STARTING);
   assert(clock_ms<=begin+5000); /* never the 20 s wait */
   START_PICCAP();media_answer="[]";
   guard=0;while(capture_source!=SOURCE_PICCAP_STOPPING){cycle(NULL);assert(++guard<10);}
   media_busy=false;confirm_stop();handover_cooldown=0;media_answer=clear_app;
  }
  /* Manual PicCap with the old configuration: immediate. */
  handover_enabled=false;media_answer="[]";media_busy=false;
  requested_source=MODE_PICCAP;histogram_started_at=drm_seen_at=clock_ms;
  assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STARTING);
  START_PICCAP();requested_source=MODE_HYPERDRM;assert(handover_tick(true) && capture_source==SOURCE_PICCAP_STOPPING);confirm_stop();
  requested_source=MODE_AUTO;handover_cooldown=0;histogram_started_at=drm_seen_at=0;hdmi_input.mask=1;
  unlink(HANDOVER_PREF);
 }

 /* Without the HDMI rule and without Auto PicCap no media probe runs. */
 hdmi_input.mask=0;media_busy=false;media_before=media_calls;
 for(int i=0;i<1000;i++){handover_tick(true);clock_ms+=5;}
 assert(media_calls==media_before);
 hdmi_input.mask=1;

 /* Clearing the mask stops polling and releases the rule. */
 hdmi_input.mask=0;before=foreground_calls;
 for(int i=0;i<1000;i++){assert(!handover_tick(true));clock_ms+=5;}
 assert(foreground_calls==before && hdmi_input.active==0);
 puts("PASS: exact HDMI app ids, strict mask parsing, bounded polling, debounce, no flapping, stale and superseded replies, manual modes, display off, settle delay, histogram wait scoped to selected inputs, unchanged Auto and manual timing with an old configuration");
 return 0;
}
