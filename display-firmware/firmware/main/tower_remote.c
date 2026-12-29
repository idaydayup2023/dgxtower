#include "board.h"
#ifdef BOARD_TOWER_FAN
/*
 * Local TLS management. Disabled until one-time, physical USB provisioning.
 * Wi-Fi and SparkDash credentials are write-only through the batch editor.
 * Management identity, arbitrary commands, override and reset remain excluded.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_https_server.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_random.h"
#include "nvs.h"
#include "cJSON.h"
#include "mbedtls/sha256.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform_util.h"
#include "tower_fan.h"
#include "tower_fan_policy.h"
#include "net.h"
#include "display.h"
#include "ui.h"
#include "settings.h"
#include "spark_data.h"
#include "remote_protocol.h"

#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "Remote OTA requires rollback-enabled bootloader"
#endif

#define REMOTE_MAGIC 0x544F5731u
#define REMOTE_NVS "tower_tls"
#define REMOTE_ID "identity"
#define OTA_MAX_SECONDS 240
#define VERIFY_MAX_SECONDS 180
static const char *TAG = "remote";
typedef struct {
    uint32_t magic;
    uint16_t cert_len, key_len;
    uint8_t token_sha[32];
    char expected_ip[16];
    char cert[2048];
    char key[1024];
} identity_t;
static identity_t s_identity, s_staging;
static bool s_staging_active;
static _Atomic bool s_ready;
static bool s_boot_selection_fault;
static httpd_handle_t s_server;
extern const unsigned char tower_remote_html_start[] asm("_binary_tower_remote_html_start");
extern const unsigned char tower_remote_html_end[] asm("_binary_tower_remote_html_end");

static int rng(void *ctx, unsigned char *out, size_t len) {
    (void)ctx; esp_fill_random(out, len); return 0;
}
static bool identity_shape(const identity_t *id) {
    return id->magic == REMOTE_MAGIC && memchr(id->expected_ip,0,sizeof(id->expected_ip)) && tower_ipv4_valid(id->expected_ip) && id->cert_len>0 && id->cert_len<sizeof(id->cert)
        && id->key_len>0 && id->key_len<sizeof(id->key)
        && id->cert[id->cert_len]==0 && id->key[id->key_len]==0
        && !memchr(id->cert,0,id->cert_len) && !memchr(id->key,0,id->key_len);
}
static esp_err_t load_identity(identity_t *id) {
    nvs_handle_t n;
    esp_err_t e=nvs_open(REMOTE_NVS,NVS_READONLY,&n);
    if (e!=ESP_OK) return e;
    size_t len=sizeof(*id);
    memset(id,0,sizeof(*id));
    e=nvs_get_blob(n,REMOTE_ID,id,&len);
    nvs_close(n);
    if (e!=ESP_OK) return e;
    return len==sizeof(*id) && identity_shape(id) ? ESP_OK : ESP_ERR_INVALID_STATE;
}
static bool validate_identity(const identity_t *id) {
    if (!identity_shape(id)) return false;
    mbedtls_x509_crt cert; mbedtls_pk_context key;
    mbedtls_x509_crt_init(&cert); mbedtls_pk_init(&key);
    int a=mbedtls_x509_crt_parse(&cert,(const unsigned char *)id->cert,id->cert_len+1);
    int b=mbedtls_pk_parse_key(&key,(const unsigned char *)id->key,id->key_len+1,NULL,0,rng,NULL);
    bool ok=a==0 && b==0 && mbedtls_pk_check_pair(&cert.pk,&key,rng,NULL)==0;
    mbedtls_x509_crt_free(&cert); mbedtls_pk_free(&key);
    return ok;
}
static esp_err_t save_identity(const identity_t *id) {
    nvs_handle_t n; esp_err_t e=nvs_open(REMOTE_NVS,NVS_READWRITE,&n);
    if (e!=ESP_OK) return e;
    e=nvs_set_blob(n,REMOTE_ID,id,sizeof(*id));
    if(e==ESP_OK) e=nvs_commit(n);
    nvs_close(n); return e;
}
esp_err_t remote_mgmt_clear(void) {
    nvs_handle_t n; esp_err_t e=nvs_open(REMOTE_NVS,NVS_READWRITE,&n);
    if(e!=ESP_OK) return e;
    e=nvs_erase_key(n,REMOTE_ID);
    if(e==ESP_ERR_NVS_NOT_FOUND) e=ESP_OK;
    if(e==ESP_OK) e=nvs_commit(n);
    nvs_close(n);
    return e;
}
static bool chunk(char *dst, uint16_t *len, size_t cap, const char *hex) {
    size_t n=strlen(hex);
    if(!n || n>128 || n%2 || *len+n/2>=cap) return false;
    uint8_t tmp[64];
    if(!remote_hex_decode(hex,tmp,n/2) || memchr(tmp,0,n/2)) return false;
    memcpy(dst+*len,tmp,n/2); *len+=n/2; dst[*len]=0;
    mbedtls_platform_zeroize(tmp,sizeof(tmp)); return true;
}
/* Physical serial only. TLS identity and digest persist as one NVS blob.
 * Host generates unique cert/token, never prints private key in logs. */
void tower_remote_console(const char *command) {
    if (!command || !strcmp(command,"status")) {
        identity_t *tmp=calloc(1,sizeof(identity_t));
        bool provisioned=tmp && load_identity(tmp)==ESP_OK;
        if(tmp) {mbedtls_platform_zeroize(tmp,sizeof(*tmp)); free(tmp);}
        printf("OK remote provisioned=%d ready=%d\n",provisioned,__atomic_load_n(&s_ready,__ATOMIC_ACQUIRE));
    } else if (!strncmp(command,"begin ",6)) {
        uint8_t raw[32]; const char *token=command+6;
        mbedtls_platform_zeroize(&s_staging,sizeof(s_staging)); s_staging_active=false;
        if(!remote_hex_decode(token,raw,sizeof(raw))) {printf("ERR token_format\n"); return;}
        mbedtls_platform_zeroize(raw,sizeof(raw));
        if(mbedtls_sha256((const unsigned char*)token,64,s_staging.token_sha,0)!=0) {printf("ERR hash\n");return;}
        net_tower_device_ip(s_staging.expected_ip,sizeof(s_staging.expected_ip));
        if(!tower_ipv4_valid(s_staging.expected_ip)){printf("ERR wifi_ip_required\n");return;}
        s_staging.magic=REMOTE_MAGIC; s_staging_active=true; printf("OK remote_begin\n");
    } else if (s_staging_active && !strncmp(command,"cert ",5)) {
        printf(chunk(s_staging.cert,&s_staging.cert_len,sizeof(s_staging.cert),command+5)?"OK chunk\n":"ERR cert_chunk\n");
    } else if (s_staging_active && !strncmp(command,"key ",4)) {
        printf(chunk(s_staging.key,&s_staging.key_len,sizeof(s_staging.key),command+4)?"OK chunk\n":"ERR key_chunk\n");
    } else if (s_staging_active && !strcmp(command,"commit")) {
        bool valid=validate_identity(&s_staging);
        esp_err_t e=valid?save_identity(&s_staging):ESP_ERR_INVALID_ARG;
        mbedtls_platform_zeroize(&s_staging,sizeof(s_staging)); s_staging_active=false;
        printf(e==ESP_OK?"OK remote_saved reboot_required\n":"ERR remote_identity\n");
    } else if (!strcmp(command,"clear")) {
        if(remote_mgmt_clear()==ESP_OK) {
            printf("OK remote_disabled rebooting\n"); fflush(stdout);
            vTaskDelay(pdMS_TO_TICKS(250)); esp_restart();
        } else printf("ERR nvs\n");
    } else if(!strcmp(command,"reboot")) {printf("OK rebooting\n");fflush(stdout);vTaskDelay(pdMS_TO_TICKS(250));esp_restart();
    } else if(!strcmp(command,"abort")) {
        mbedtls_platform_zeroize(&s_staging,sizeof(s_staging));s_staging_active=false;printf("OK aborted\n");
    } else printf("ERR remote usage: status|begin <token>|cert <hex>|key <hex>|commit|abort|clear\n");
}
static void common_headers(httpd_req_t *r) {
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
    httpd_resp_set_hdr(r,"X-Frame-Options","DENY");
    httpd_resp_set_hdr(r,"Referrer-Policy","no-referrer");
}
static esp_err_t respond(httpd_req_t *r,const char *status,const char *msg) {
    common_headers(r); httpd_resp_set_status(r,status);
    httpd_resp_set_type(r,"text/plain; charset=utf-8");
    return httpd_resp_sendstr(r,msg);
}
static bool authorized(httpd_req_t *r) {
    char header[72]; uint8_t decoded[32], digest[32];
    if(httpd_req_get_hdr_value_str(r,"Authorization",header,sizeof(header))!=ESP_OK ||
       strncmp(header,"Bearer ",7) || !remote_hex_decode(header+7,decoded,32)) return false;
    mbedtls_platform_zeroize(decoded,sizeof(decoded));
    bool ok=mbedtls_sha256((const unsigned char*)header+7,64,digest,0)==0 &&
        remote_equal(digest,s_identity.token_sha,sizeof(digest));
    mbedtls_platform_zeroize(header,sizeof(header));mbedtls_platform_zeroize(digest,sizeof(digest));
    return ok;
}
static esp_err_t auth_fail(httpd_req_t *r) {
    respond(r,"401 Unauthorized","Authorization required");
    /* Close if a request had a body: do not reuse an unread body as another request. */
    return ESP_FAIL;
}
static bool operational(void){
    char actual_ip[16];net_tower_device_ip(actual_ip,sizeof(actual_ip));
    if(strcmp(actual_ip,s_identity.expected_ip))return false;
    if(display_lock(700)!=ESP_OK)return false;
    bool ok=g_spark.valid&&!g_spark.synthetic&&g_spark.source==SRC_WIFI&&spark_age_ms()<SPARK_STALE_MS&&
        g_spark.temp_c>0&&g_spark.temp_c<=150&&net_tower_target_valid()&&net_wifi_is_connected()&&!tower_fan_fault();
    display_unlock();return ok;
}
static bool wait_full(void){
    if(display_lock(1000)!=ESP_OK){tower_fan_failsafe();return false;}
    tower_fan_maintenance(true);bool ok=tower_fan_percent()==100&&!tower_fan_fault();display_unlock();
    return ok;
}
static void end_maintenance(void){
    if(display_lock(1000)==ESP_OK){tower_fan_maintenance(false);display_unlock();}
}
static void reboot_after_reply(void){vTaskDelay(pdMS_TO_TICKS(350));esp_restart();}
static bool pending_ota(void){
    esp_ota_img_states_t state;return esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK&&state==ESP_OTA_IMG_PENDING_VERIFY;
}
static esp_err_t root_get(httpd_req_t *r){
    common_headers(r);httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; frame-ancestors 'none'; form-action 'none'; base-uri 'none'");
    httpd_resp_set_type(r,"text/html; charset=utf-8");
    return httpd_resp_send(r,(const char*)tower_remote_html_start,tower_remote_html_end-tower_remote_html_start-1);
}
static esp_err_t status_get(httpd_req_t *r){
    if(!authorized(r))return auth_fail(r);
    char ssids[133],url[128],name[25],rot[8],curve[64],fan[160];bool pass_set;
    if(display_lock(700)!=ESP_OK)return respond(r,"503 Service Unavailable","busy");
    tower_fan_summary(fan,sizeof(fan));spark_t sample=g_spark;
    settings_get("name",name,sizeof(name),"");settings_get("rot",rot,sizeof(rot),"ccwr");
    settings_get("tower_fan",curve,sizeof(curve),"60,80,3,30,100,5");display_unlock();
    net_tower_public(ssids,sizeof(ssids),url,sizeof(url),&pass_set);
    cJSON *j=cJSON_CreateObject();if(!j)return respond(r,"503 Service Unavailable","memory");
    cJSON_AddStringToObject(j,"version",esp_app_get_description()->version);
    cJSON_AddStringToObject(j,"name",name);cJSON_AddStringToObject(j,"rot",rot);
    cJSON_AddStringToObject(j,"wifi_ssids",ssids);cJSON_AddBoolToObject(j,"wifi_pass_set",pass_set);
    cJSON_AddStringToObject(j,"spark_url",url);cJSON_AddStringToObject(j,"fan_curve",curve);
    cJSON_AddStringToObject(j,"fan_status",fan);
    cJSON_AddBoolToObject(j,"temp_valid",operational());if(operational())cJSON_AddNumberToObject(j,"temp_c",sample.temp_c);
    else cJSON_AddNullToObject(j,"temp_c");
    cJSON_AddBoolToObject(j,"ota_pending",pending_ota());cJSON_AddBoolToObject(j,"network_pending",net_tower_pending());
    char *body=cJSON_PrintUnformatted(j);cJSON_Delete(j);
    if(!body)return respond(r,"503 Service Unavailable","memory");
    common_headers(r);httpd_resp_set_type(r,"application/json");esp_err_t e=httpd_resp_sendstr(r,body);cJSON_free(body);return e;
}
static bool read_exact(httpd_req_t *r,char *buf,size_t len){
    size_t off=0;while(off<len){int n=httpd_req_recv(r,buf+off,len-off);if(n<=0)return false;off+=n;}return true;
}
static bool visible_ascii(const char *s,size_t cap){
    if(!s||strlen(s)>cap)return false;
    for(;*s;s++)if((unsigned char)*s<32||(unsigned char)*s>126)return false;
    return true;
}
static esp_err_t config_post(httpd_req_t *r){
    if(!authorized(r))return auth_fail(r);
    if(s_boot_selection_fault||pending_ota()||net_tower_pending())return respond(r,"409 Conflict","wait for recovery/validation");
    if(!r->content_len||r->content_len>=REMOTE_BATCH_MAX_BYTES)return respond(r,"400 Bad Request","body size");
    char *body=calloc(1,r->content_len+1);if(!body)return respond(r,"503 Service Unavailable","memory");
    if(!read_exact(r,body,r->content_len)){free(body);return respond(r,"400 Bad Request","incomplete");}
    const char *keys[REMOTE_BATCH_MAX_FIELDS],*vals[REMOTE_BATCH_MAX_FIELDS];size_t count=0;
    char *key,*val;bool parsed;
    if(!strncmp(body,"batch\n",6))parsed=remote_parse_batch(body,r->content_len,keys,vals,&count);
    else {parsed=remote_split_setting(body,r->content_len,&key,&val);if(parsed){keys[0]=key;vals[0]=val;count=1;}}
    bool ok=false,reboot=false;
    if(parsed && count==1&&!strcmp(keys[0],"fan")){
        if(display_lock(1000)==ESP_OK){ok=tower_fan_configure(vals[0]);display_unlock();}
    }else if(parsed&&count==1&&!strcmp(keys[0],"name")&&visible_ascii(vals[0],24)){
        if(display_lock(1000)==ESP_OK){ok=settings_set("name",vals[0])==ESP_OK;if(ok)ui_set_name(vals[0]);display_unlock();}
    }else if(parsed&&count==1&&!strcmp(keys[0],"rot")&&(!strcmp(vals[0],"ccw")||!strcmp(vals[0],"ccwr")||!strcmp(vals[0],"cw"))){
        if(display_lock(1000)==ESP_OK){
            int rot=display_rot_from_name(vals[0]);display_rot_t prev=display_get_rotation();
            if(rot>=0&&display_set_rotation((display_rot_t)rot)==ESP_OK){
                ok=settings_set("rot",vals[0])==ESP_OK;
                if(!ok)display_set_rotation(prev);
                ui_update_now();
            }display_unlock();
        }
    }else if(parsed){
        char ssids[133],url[128];bool pass_set;const char *pass=NULL;
        net_tower_public(ssids,sizeof(ssids),url,sizeof(url),&pass_set);
        bool valid=true;
        for(size_t i=0;i<count;i++){
            if(!strcmp(keys[i],"wifi_ssids")&&strlen(vals[i])<sizeof(ssids))strlcpy(ssids,vals[i],sizeof(ssids));
            else if(!strcmp(keys[i],"wifi_pass")&&strlen(vals[i])<=63)pass=vals[i];
            else if(!strcmp(keys[i],"spark_ip")&&tower_ipv4_valid(vals[i]))snprintf(url,sizeof(url),"http://%s:8787/stat",vals[i]);
            else valid=false;
        }
        if(valid&&wait_full()){ok=net_tower_stage(ssids,pass,url)==ESP_OK;reboot=ok;if(!ok)end_maintenance();}
    }
    mbedtls_platform_zeroize(body,r->content_len+1);free(body);
    if(!ok)return respond(r,"400 Bad Request","Invalid or unavailable setting");
    respond(r,"200 OK",reboot?"Network staged; rebooting. Automatic fallback if no real Wi-Fi feed.":"Saved");
    if(reboot)reboot_after_reply();
    return ESP_OK;
}
static esp_err_t ensure_rollback_anchor(const esp_partition_t *running){
    if(esp_ota_get_boot_partition()!=running||!operational())return ESP_ERR_INVALID_STATE;
    esp_ota_img_states_t state;esp_err_t e=esp_ota_get_state_partition(running,&state);
    if(e==ESP_OK&&state==ESP_OTA_IMG_VALID)return ESP_OK;
    if(e==ESP_OK&&state!=ESP_OTA_IMG_UNDEFINED)return ESP_ERR_INVALID_STATE;
    if(e!=ESP_OK&&e!=ESP_ERR_NOT_FOUND)return e;
    e=esp_ota_set_boot_partition(running);if(e!=ESP_OK)return e;
    e=esp_ota_mark_app_valid_cancel_rollback();if(e!=ESP_OK)return e;
    return esp_ota_get_state_partition(running,&state)==ESP_OK&&state==ESP_OTA_IMG_VALID?ESP_OK:ESP_ERR_INVALID_STATE;
}
static esp_err_t ota_post(httpd_req_t *r) {
    if(!authorized(r)) return auth_fail(r);
    if(s_boot_selection_fault||net_tower_pending()) {respond(r,"503 Service Unavailable","USB service or network validation required");return ESP_FAIL;}
    char hex[65]; uint8_t expected[32], actual[32];
    const esp_partition_t *part=esp_ota_get_next_update_partition(NULL);
    esp_ota_img_states_t state;
    const esp_partition_t *running=esp_ota_get_running_partition();
    if(esp_ota_get_state_partition(running,&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY) {
        respond(r,"409 Conflict","Current image is still being verified");return ESP_FAIL;
    }
    if(!part || part==running || r->content_len<256 || r->content_len>part->size ||
       httpd_req_get_hdr_value_str(r,"X-Image-SHA256",hex,sizeof(hex))!=ESP_OK ||
       !remote_hex_decode(hex,expected,32)) {
        respond(r,"400 Bad Request","Invalid app image size or SHA256");return ESP_FAIL;
    }
    if(!wait_full()) {respond(r,"503 Service Unavailable","Fan could not enter safe full-speed maintenance");return ESP_FAIL;}
    if(ensure_rollback_anchor(running)!=ESP_OK) {
        end_maintenance();
        respond(r,"409 Conflict","Baseline image is not healthy/rollback-ready; use USB service");
        return ESP_FAIL;
    }
    esp_ota_handle_t handle=0;
    bool begun=false;
    esp_err_t err=ESP_FAIL;
    mbedtls_sha256_context sha;mbedtls_sha256_init(&sha);
    uint8_t *buf=malloc(2048);
    if(!buf || mbedtls_sha256_starts(&sha,0)!=0) goto cleanup;
    err=esp_ota_begin(part,r->content_len,&handle);
    if(err!=ESP_OK) goto cleanup;
    begun=true;
    size_t left=r->content_len;int64_t deadline=esp_timer_get_time()+OTA_MAX_SECONDS*1000000LL;
    while(left) {
        if(esp_timer_get_time()>deadline) {err=ESP_ERR_TIMEOUT;goto cleanup;}
        int n=httpd_req_recv(r,(char*)buf,left>2048?2048:left);
        if(n<=0) {err=ESP_ERR_TIMEOUT;goto cleanup;}
        if(mbedtls_sha256_update(&sha,buf,n)!=0) {err=ESP_FAIL;goto cleanup;}
        err=esp_ota_write(handle,buf,n);if(err!=ESP_OK)goto cleanup;
        left-=n;
        vTaskDelay(1);
    }
    if(mbedtls_sha256_finish(&sha,actual)!=0 || !remote_equal(expected,actual,32)) {err=ESP_ERR_INVALID_CRC;goto cleanup;}
    err=esp_ota_end(handle);begun=false;
    if(err!=ESP_OK)goto cleanup;
    esp_app_desc_t desc;
    err=esp_ota_get_partition_description(part,&desc);
    if(err!=ESP_OK)goto cleanup;
    if(!tower_ota_app_descriptor(desc.project_name,sizeof(desc.project_name),desc.version,sizeof(desc.version))) {err=ESP_ERR_INVALID_ARG;goto cleanup;}
    err=esp_ota_set_boot_partition(part);
    if(err==ESP_OK && !esp_ota_check_rollback_is_possible()) {
        /* Do not reboot to a candidate without a demonstrated previous image. */
        esp_err_t revert=esp_ota_set_boot_partition(running);
        if(revert==ESP_OK)revert=esp_ota_mark_app_valid_cancel_rollback();
        if(revert!=ESP_OK) {
            free(buf);mbedtls_sha256_free(&sha);
            s_boot_selection_fault=true;
            ESP_LOGE(TAG,"Failed to restore boot selection; keeping maintenance full speed");
            respond(r,"500 Internal Server Error","Rollback baseline lost; do not reboot; USB service required");
            return ESP_FAIL;
        }
        err=ESP_ERR_OTA_ROLLBACK_FAILED;
    }
cleanup:
    if(begun)esp_ota_abort(handle);
    free(buf);mbedtls_sha256_free(&sha);
    if(err!=ESP_OK) {
        ESP_LOGW(TAG,"OTA rejected: %s",esp_err_to_name(err));
        end_maintenance();
        respond(r,"400 Bad Request","OTA failed; current boot partition unchanged");
        return ESP_FAIL;
    }
    respond(r,"200 OK","Image verified and selected. Rebooting controller; automatic rollback on failure.");
    reboot_after_reply(); return ESP_OK;
}
esp_err_t remote_mgmt_start(void) {
    if(load_identity(&s_identity)!=ESP_OK) {
        ESP_LOGI(TAG,"Wi-Fi management disabled (USB provisioning required)");
        return ESP_ERR_INVALID_STATE;
    }
    httpd_ssl_config_t c=HTTPD_SSL_CONFIG_DEFAULT();
    c.httpd.task_priority=3; /* control=6, temperature poll=5 */
    c.httpd.max_open_sockets=1;
    c.httpd.lru_purge_enable=true;
    c.httpd.max_uri_handlers=4;
    c.httpd.stack_size=12288;
    c.httpd.recv_wait_timeout=5;
    c.httpd.send_wait_timeout=5;
    c.servercert=(const uint8_t*)s_identity.cert;c.servercert_len=s_identity.cert_len+1;
    c.prvtkey_pem=(const uint8_t*)s_identity.key;c.prvtkey_len=s_identity.key_len+1;
    esp_err_t e=httpd_ssl_start(&s_server,&c);
    if(e!=ESP_OK)return e;
    const httpd_uri_t api[]={
        {.uri="/",.method=HTTP_GET,.handler=root_get},
        {.uri="/api/status",.method=HTTP_GET,.handler=status_get},
        {.uri="/api/config",.method=HTTP_POST,.handler=config_post},
        {.uri="/api/ota",.method=HTTP_POST,.handler=ota_post},
    };
    for(size_t i=0;i<sizeof(api)/sizeof(api[0]);i++) {
        e=httpd_register_uri_handler(s_server,&api[i]);
        if(e!=ESP_OK) {httpd_ssl_stop(s_server);s_server=NULL;return e;}
    }
    __atomic_store_n(&s_ready,true,__ATOMIC_RELEASE);
    ESP_LOGI(TAG,"HTTPS management ready, locally provisioned credentials required");
    return ESP_OK;
}
static void validate_pending(void *arg){
    (void)arg;bool ota=pending_ota(),network=net_tower_pending();
    if(!ota&&!network){vTaskDelete(NULL);return;}
    wait_full();
    tower_verify_t verification={.start_ms=spark_now_ms()};
    while(1){
        bool ready=operational()&&s_ready;uint32_t fed=0;
        if(ready&&display_lock(700)==ESP_OK){fed=g_spark.fed_ms;display_unlock();}
        else ready=false;
        tower_verify_result_t result=tower_verify_step(&verification,spark_now_ms(),ready,fed);
        if(result==TOWER_VERIFY_ACCEPT){
            esp_err_t e=network?net_tower_finish(true):ESP_OK;
            if(e==ESP_OK&&ota)e=esp_ota_mark_app_valid_cancel_rollback();
            if(e==ESP_OK){end_maintenance();vTaskDelete(NULL);return;}
            break;
        }
        if(result==TOWER_VERIFY_ROLLBACK)break;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if(network&&net_tower_finish(false)==ESP_OK)esp_restart();
    if(ota)esp_ota_mark_app_invalid_rollback_and_reboot();
    s_boot_selection_fault=true;tower_fan_failsafe();vTaskDelete(NULL);
}
void tower_remote_begin(void){
    if(pending_ota()||net_tower_pending())wait_full();
    (void)remote_mgmt_start();
    if(pending_ota()||net_tower_pending()){
        if(xTaskCreate(validate_pending,"tower_verify",4096,NULL,3,NULL)!=pdPASS){
            if(pending_ota())esp_ota_mark_app_invalid_rollback_and_reboot();
            if(net_tower_pending()&&net_tower_finish(false)==ESP_OK)esp_restart();
        }
    }
}
#else
void tower_remote_begin(void){}
#endif
