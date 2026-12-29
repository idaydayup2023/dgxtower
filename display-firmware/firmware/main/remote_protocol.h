#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Strict hex decoder, safe for untrusted bounded HTTP/USB inputs. */
bool remote_hex_decode(const char *hex, uint8_t *out, size_t bytes);
bool remote_equal(const uint8_t *a, const uint8_t *b, size_t bytes);
bool remote_split_setting(char *body, size_t len, char **key, char **value);

bool remote_setting_allowed(const char *key);

#define REMOTE_BATCH_MAX_FIELDS 16
#define REMOTE_BATCH_MAX_BYTES 2048
bool remote_parse_batch(char *body,size_t len,const char **keys,const char **values,size_t *count);

typedef enum {TOWER_VERIFY_WAIT,TOWER_VERIFY_ACCEPT,TOWER_VERIFY_ROLLBACK} tower_verify_result_t;
typedef struct{uint32_t start_ms,last_fed;unsigned streak;bool saw_sample;} tower_verify_t;
tower_verify_result_t tower_verify_step(tower_verify_t *s,uint32_t now,bool ready,uint32_t fed_ms);
bool tower_ota_app_descriptor(const char *project,size_t pcap,const char *version,size_t vcap);
