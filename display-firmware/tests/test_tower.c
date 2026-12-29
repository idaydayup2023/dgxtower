#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "panel_alarm.h"
#include "tower_fan_policy.h"
#include "remote_protocol.h"
#include <string.h>
int main(void){
 assert(panel_classify(true,true,false,70,0,false,false)==PANEL_NORMAL);
 assert(panel_classify(true,true,false,75,0,false,false)==PANEL_WARNING);
 assert(panel_classify(true,true,false,70,6,false,false)==PANEL_WARNING);
 assert(panel_classify(true,true,false,81,0,false,false)==PANEL_CRITICAL);
 assert(panel_classify(true,true,false,70,0,true,false)==PANEL_CRITICAL);
 assert(panel_classify(false,true,false,99,99,true,false)==PANEL_CRITICAL);
 assert(panel_classify(false,false,false,INT32_MIN,INT32_MIN,false,false)==PANEL_NORMAL);
 assert(panel_classify(false,false,true,INT32_MIN,INT32_MIN,false,false)==PANEL_WARNING);
 assert(panel_classify(true,true,false,INT32_MIN,0,false,false)==PANEL_CRITICAL);
 assert(panel_classify(true,true,false,70,0,false,true)==PANEL_CRITICAL);
 panel_alarm_t a={0};panel_alarm_set(&a,PANEL_CRITICAL,UINT32_MAX-100);
 assert(panel_alarm_flash(&a,UINT32_MAX-100));
 assert(!panel_alarm_flash(&a,400));assert(panel_alarm_flash(&a,900));
 assert(!panel_alarm_flash(&a,3000));assert(panel_alarm_bright(&a,3900));
 panel_alarm_set(&a,PANEL_CRITICAL,4000);assert(!panel_alarm_flash(&a,4000));
 panel_alarm_set(&a,PANEL_NORMAL,4100);assert(!panel_alarm_flash(&a,4100));
 tower_fan_config_t c;tc_state_t st={0};tower_fan_defaults(&c);
 assert(tower_fan_validate(&c));assert(tower_fan_duty(&c,&st,true,true,30)==100);
 assert(tower_fan_duty(&c,&st,false,false,40)==100);
 assert(tower_fan_duty(&c,&st,false,true,INT32_MIN)==100);
 assert(tower_fan_duty(&c,&st,false,true,0)==100);
 assert(tower_fan_duty(&c,&st,false,true,1500)==100);
 assert(tower_fan_duty(&c,&st,false,true,59)==30);
 assert(tower_fan_duty(&c,&st,false,true,70)==65);
 assert(tower_fan_duty(&c,&st,false,true,80)==100);
 assert(tower_fan_gate_duty(100)==0 && tower_fan_gate_duty(50)==512 && tower_fan_gate_duty(30)==717);
 assert(tower_fan_parse("60,80,3,30,60,5",&c));
 assert(tower_fan_duty(&c,&st,false,true,70)==45);
 assert(tower_fan_duty(&c,&st,false,true,80)==100);
 assert(!tower_fan_parse("60,80,3,30,60,5junk",&c));
 assert(!tower_fan_parse("60,80,3,256,60,5",&c));
 assert(!tower_fan_parse("60,80,3,0,60,5",&c));
 assert(!tower_fan_parse("80,60,3,30,60,5",&c));
 assert(c.curve.duty_max_pct==60);
 assert(tower_ipv4_valid("192.168.2.9")&&tower_ipv4_valid("10.0.0.7"));
 assert(!tower_ipv4_valid("192.168.2.09")&&!tower_ipv4_valid("8.8.8.8")&&!tower_ipv4_valid("spark.local"));
 assert(tower_url_valid("http://192.168.2.9:8787/stat"));
 assert(!tower_url_valid("http://192.168.2.9:8787/stat?x=1")&&!tower_url_valid("http://spark.local:8787/stat"));

 unsigned char bytes[2];assert(remote_hex_decode("00ff",bytes,2)&&bytes[0]==0&&bytes[1]==255);
 assert(!remote_hex_decode("zzff",bytes,2));assert(remote_equal(bytes,bytes,2));
 char body[]="batch\nfan=36302c38302c332c33302c3130302c35\nname=537061726b\n";
 const char *keys[REMOTE_BATCH_MAX_FIELDS],*vals[REMOTE_BATCH_MAX_FIELDS];size_t count;
 assert(remote_parse_batch(body,strlen(body),keys,vals,&count)&&count==2);
 assert(!strcmp(vals[0],"60,80,3,30,100,5")&&!strcmp(vals[1],"Spark"));
 char duplicate[]="batch\nname=41\nname=42\n";assert(!remote_parse_batch(duplicate,strlen(duplicate),keys,vals,&count));
 char nul[]="batch\nname=00\n";assert(!remote_parse_batch(nul,strlen(nul),keys,vals,&count));

 tower_verify_t verify={.start_ms=100};
 assert(tower_verify_step(&verify,101,true,1)==TOWER_VERIFY_WAIT);
 assert(tower_verify_step(&verify,102,true,1)==TOWER_VERIFY_WAIT);
 assert(tower_verify_step(&verify,103,true,2)==TOWER_VERIFY_WAIT);
 assert(tower_verify_step(&verify,104,false,2)==TOWER_VERIFY_WAIT);
 assert(tower_verify_step(&verify,105,true,3)==TOWER_VERIFY_WAIT);
 assert(tower_verify_step(&verify,106,true,4)==TOWER_VERIFY_WAIT);
 assert(tower_verify_step(&verify,107,true,5)==TOWER_VERIFY_ACCEPT);
 tower_verify_t wrap={.start_ms=UINT32_MAX-99};
 assert(tower_verify_step(&wrap,179900,false,0)==TOWER_VERIFY_ROLLBACK);
 assert(tower_ota_app_descriptor("dgxtower_c6_147",16,"1.5.1-tower",12));
 assert(!tower_ota_app_descriptor("sparkesp32",11,"1.5.1-tower",12));
 assert(!tower_ota_app_descriptor("dgxtower_c6_147",16,"1.5.1",6));
 assert(!tower_ota_app_descriptor("dgxtower_c6_147",15,"1.5.1-tower",12));
 puts("DGX Tower alarm/fan/remote protocol checks passed");
}
