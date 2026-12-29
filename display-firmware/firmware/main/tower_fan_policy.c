#include "tower_fan_policy.h"
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
void tower_fan_defaults(tower_fan_config_t *cfg) {
    tc_config_default(&cfg->curve);
    cfg->boot_seconds=5;
}
bool tower_fan_validate(const tower_fan_config_t *cfg) {
    return cfg && tc_validate_config(&cfg->curve)==TC_OK &&
        cfg->curve.target_c10 >= 200 && cfg->curve.full_c10 <= 1000 &&
        cfg->curve.duty_min_pct >= 20 && cfg->boot_seconds >= 1 && cfg->boot_seconds <= 120;
}
uint8_t tower_fan_duty(const tower_fan_config_t *cfg, tc_state_t *state, bool boot_full,
                       bool fresh, int32_t temp_c) {
    if (!tower_fan_validate(cfg) || boot_full || !fresh || temp_c <= 0 || temp_c > 150 ||
        temp_c * 10 >= cfg->curve.full_c10) return 100;
    return tc_step(&cfg->curve, state, true, (int16_t)(temp_c*10));
}
uint32_t tower_fan_gate_duty(uint8_t pct) {
    if (pct > 100) return 0;
    return ((100u-pct)*1024u+50u)/100u;
}
// Strict all-or-nothing single NVS record: target,full,hysteresis,min,max,boot seconds.
bool tower_fan_parse(const char *text, tower_fan_config_t *out) {
    if (!text || !out) return false;
    long v[6];
    const char *p=text;
    for (unsigned i=0;i<6;i++) {
        if (*p<'0' || *p>'9') return false;
        char *end; errno=0; v[i]=strtol(p,&end,10);
        if (errno || end==p || v[i]>1000) return false;
        if (i<5 ? *end!=',' : *end!='\0') return false;
        p=end+(i<5);
    }
    if (v[0]>100 || v[1]>100 || v[2]>50 || v[3]>100 || v[4]>100 || v[5]>120) return false;
    tower_fan_config_t c={.curve={.target_c10=(int16_t)(v[0]*10),.full_c10=(int16_t)(v[1]*10),
        .hysteresis_c10=(int16_t)(v[2]*10),.duty_min_pct=(uint8_t)v[3],.duty_max_pct=(uint8_t)v[4]},
        .boot_seconds=(uint16_t)v[5]};
    if (!tower_fan_validate(&c)) return false;
    *out=c;return true;
}

#include <string.h>
bool tower_ipv4_valid(const char *ip){
    if(!ip)return false;
    unsigned a[4]={0};const char *s=ip;
    for(int i=0;i<4;i++){
        if(*s<'0'||*s>'9')return false;
        unsigned count=0;
        if(s[0]=='0'&&s[1]>='0'&&s[1]<='9')return false;
        do{a[i]=a[i]*10u+(unsigned)(*s++-'0');if(++count>3||a[i]>255)return false;}while(*s>='0'&&*s<='9');
        if(i<3){if(*s++!='.')return false;}else if(*s)return false;
    }
    return a[3]!=0&&a[3]!=255&&(a[0]==10||(a[0]==172&&a[1]>=16&&a[1]<=31)||(a[0]==192&&a[1]==168));
}
bool tower_url_valid(const char *url){
    if(!url||strncmp(url,"http://",7))return false;
    const char *end=strstr(url+7,":8787/stat");if(!end||strcmp(end,":8787/stat"))return false;
    size_t n=(size_t)(end-(url+7));if(!n||n>15)return false;
    char ip[16];memcpy(ip,url+7,n);ip[n]=0;return tower_ipv4_valid(ip);
}
