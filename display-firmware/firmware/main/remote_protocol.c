#include "remote_protocol.h"
#include <string.h>
static int digit(char c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    return -1;
}
bool remote_hex_decode(const char *hex, uint8_t *out, size_t bytes) {
    if (!hex || !out || bytes > SIZE_MAX/2 || strlen(hex) != bytes*2) return false;
    for (size_t i=0; i<bytes; i++) {
        int hi=digit(hex[2*i]), lo=digit(hex[2*i+1]);
        if (hi<0 || lo<0) return false;
        out[i]=(uint8_t)(hi*16+lo);
    }
    return true;
}
bool remote_equal(const uint8_t *a, const uint8_t *b, size_t bytes) {
    volatile uint8_t dif=0;
    for (size_t i=0; i<bytes; ++i) dif |= a[i]^b[i];
    return dif==0;
}
bool remote_split_setting(char *body, size_t len, char **key, char **value) {
    if (!body || !key || !value || !len || len>127 || memchr(body,0,len)) return false;
    for(size_t i=0;i<len;i++)
        if ((unsigned char)body[i]<32 || (unsigned char)body[i]>126) return false;
    char *eq=memchr(body,'=',len);
    if (!eq || eq==body || eq==body+len-1 || memchr(eq+1,'=',body+len-eq-1)) return false;
    body[len]=0; *eq=0; *key=body; *value=eq+1;
    return true;
}

bool remote_setting_allowed(const char *key) {
    const char *allowed[] = {"poll_int_ms", "temp_target_c", "temp_full_c",
      "temp_hysteresis_c", "duty_min", "duty_max", "data_timeout_s",
      "boot_full_s", "led_pct", "pwm_hz"};
    if (!key) return false;
    for (size_t i=0; i<sizeof(allowed)/sizeof(allowed[0]); ++i)
        if (!strcmp(key, allowed[i])) return true;
    return false;
}

/* Batch wire format: batch\nkey=hex(UTF-8 value)\n ... . Hex avoids ambiguity
 * for spaces, equals signs and Unicode SSIDs; empty hex explicitly clears. */
bool remote_parse_batch(char *body,size_t len,const char **keys,const char **values,size_t *count) {
    if(!body || !keys || !values || !count || len<=6 || len>=REMOTE_BATCH_MAX_BYTES ||
       memchr(body,0,len) || memcmp(body,"batch\n",6) || body[len-1]!='\n')return false;
    *count=0; body[len]=0;
    char *p=body+6;
    while(*p) {
        char *end=strchr(p,'\n');
        if(!end || *count>=REMOTE_BATCH_MAX_FIELDS)return false;
        *end=0;
        char *eq=strchr(p,'=');
        if(!eq || eq==p)return false;
        *eq=0;
        for(char *q=p;*q;q++)if((*q<'a'||*q>'z')&&(*q<'0'||*q>'9')&&*q!='_')return false;
        for(size_t j=0;j<*count;j++)if(!strcmp(keys[j],p))return false;
        char *v=eq+1;size_t n=strlen(v);
        if(n%2 || !remote_hex_decode(v,(uint8_t *)v,n/2) || memchr(v,0,n/2))return false;
        v[n/2]=0;
        keys[*count]=p;values[*count]=v;(*count)++;
        p=end+1;
    }
    return *count>0;
}

tower_verify_result_t tower_verify_step(tower_verify_t *s,uint32_t now,bool ready,uint32_t fed_ms){
    if(!s||now-s->start_ms>=180000u)return TOWER_VERIFY_ROLLBACK;
    if(!ready){s->streak=0;return TOWER_VERIFY_WAIT;}
    if(!s->saw_sample||fed_ms!=s->last_fed){s->saw_sample=true;s->last_fed=fed_ms;s->streak++;}
    return s->streak>=3?TOWER_VERIFY_ACCEPT:TOWER_VERIFY_WAIT;
}
bool tower_ota_app_descriptor(const char *project,size_t pcap,const char *version,size_t vcap){
    const char *p=project?memchr(project,0,pcap):NULL,*v=version?memchr(version,0,vcap):NULL;
    if(!p||!v||strcmp(project,"dgxtower_c6_147")!=0)return false;
    size_t len=(size_t)(v-version);
    return len>6&&!memcmp(v-6,"-tower",6);
}
