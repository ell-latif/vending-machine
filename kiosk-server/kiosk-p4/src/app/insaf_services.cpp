#include "insaf_services.h"
#include <Preferences.h>
#include <mbedtls/sha256.h>
#include <esp_random.h>
#include <esp_system.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

static Preferences prefs;
static bool ready=false, unlocked=false;
static uint8_t failures=0;
static uint32_t lock_until=0;
static uint32_t auth_last_activity=0;
static ins_role_t session_role=INS_ROLE_NONE;
static char session_username[16]={0};
static char session_display_name[24]={0};
static uint32_t clock_epoch_base=0;
static uint32_t clock_millis_base=0;
static bool clock_valid=false;
static const uint32_t AUTH_IDLE_TIMEOUT_MS=10UL*60UL*1000UL;
static const uint8_t TX_CAP=20;
static const uint32_t TX_RECORD_MAGIC=0x49415458UL; /* "IATX" */
static const uint16_t TX_RECORD_VERSION=2;
static const uint8_t USER_CAP=5;
static const uint32_t USER_MAGIC=0x49415553UL; /* "IAUS" */
static const uint16_t USER_VERSION=1;
static const uint8_t AUDIT_CAP=16;
static const uint32_t AUDIT_MAGIC=0x49414155UL; /* IAAU */
static const uint32_t BACKUP_MAGIC=0x4941424BUL; /* IABK */
typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint16_t version;
  ins_user_t user;
  uint8_t salt[16];
  uint8_t pin_hash[32];
  uint32_t crc32;
} user_disk_record_t;

typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint16_t version;
  uint16_t payload_size;
  ins_transaction_t payload;
  uint32_t crc32;
} tx_disk_record_t;

static uint32_t crc32_bytes(const uint8_t *data, size_t length) {
  uint32_t crc=0xFFFFFFFFUL;
  for(size_t i=0;i<length;i++) {
    crc ^= data[i];
    for(uint8_t bit=0;bit<8;bit++) crc=(crc>>1) ^ (0xEDB88320UL & (uint32_t)-(int32_t)(crc & 1U));
  }
  return ~crc;
}

typedef struct __attribute__((packed)) {
  uint32_t magic;
  ins_audit_entry_t payload;
  uint32_t crc32;
} audit_disk_record_t;
typedef struct {
  uint32_t magic;
  uint16_t version;
  ins_settings_t settings;
  uint32_t crc32;
} settings_backup_t;
static void audit_key(uint8_t slot, char key[8]) { snprintf(key,8,"au%02u",slot); }
static bool read_audit_slot(uint8_t slot, audit_disk_record_t *rec) {
  if (!ready || !rec || slot>=AUDIT_CAP) return false;
  char key[8]; audit_key(slot,key);
  if (prefs.getBytesLength(key)!=sizeof(*rec) || prefs.getBytes(key,rec,sizeof(*rec))!=sizeof(*rec)) return false;
  return rec->magic==AUDIT_MAGIC && rec->crc32==crc32_bytes((const uint8_t*)rec,offsetof(audit_disk_record_t,crc32));
}

static bool valid_tx_payload(const ins_transaction_t *tx) {
  if(!tx || !tx->order_id[0] || strnlen(tx->order_id,sizeof(tx->order_id))>=sizeof(tx->order_id)) return false;
  if(tx->state>INS_TX_REFUND_REVIEW || tx->package_id>=INS_PACKAGE_MAX || tx->amount==0) return false;
  if(tx->target_ml<1000 || tx->target_ml>100000) return false;
  for(size_t i=0;tx->order_id[i];i++) {
    char c=tx->order_id[i];
    if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_')) return false;
  }
  return true;
}

static bool transition_allowed(uint8_t from, uint8_t to) {
  if(from==to) return true;
  switch(from) {
    case INS_TX_PENDING: return to==INS_TX_PAID || to==INS_TX_FAILED;
    case INS_TX_PAID: return to==INS_TX_DISPENSING || to==INS_TX_REFUND_REVIEW;
    case INS_TX_DISPENSING: return to==INS_TX_DONE || to==INS_TX_REFUND_REVIEW;
    case INS_TX_DONE: case INS_TX_FAILED: case INS_TX_REFUND_REVIEW: return false;
    default: return false;
  }
}

static void tx_key(uint8_t slot, char key[8]) { snprintf(key,8,"tx%02u",slot); }

/* v1 journal stored raw ins_transaction_t. Read and migrate it once to CRC-protected v2. */
static bool read_tx_slot(uint8_t slot, ins_transaction_t *out) {
  if(!ready || !out || slot>=TX_CAP) return false;
  char key[8]; tx_key(slot,key);
  size_t stored=prefs.getBytesLength(key);
  if(stored==sizeof(tx_disk_record_t)) {
    tx_disk_record_t rec;
    if(prefs.getBytes(key,&rec,sizeof(rec))!=sizeof(rec)) return false;
    uint32_t expected=crc32_bytes((const uint8_t*)&rec,offsetof(tx_disk_record_t,crc32));
    ins_transaction_t payload;
    memcpy(&payload,&rec.payload,sizeof(payload));
    if(rec.magic!=TX_RECORD_MAGIC || rec.version!=TX_RECORD_VERSION ||
       rec.payload_size!=sizeof(ins_transaction_t) || rec.crc32!=expected ||
       !valid_tx_payload(&payload)) return false;
    *out=payload;
    return true;
  }
  if(stored==sizeof(ins_transaction_t)) {
    ins_transaction_t legacy;
    if(prefs.getBytes(key,&legacy,sizeof(legacy))!=sizeof(legacy) || !valid_tx_payload(&legacy)) return false;
    tx_disk_record_t rec; memset(&rec,0,sizeof(rec));
    rec.magic=TX_RECORD_MAGIC; rec.version=TX_RECORD_VERSION;
    rec.payload_size=sizeof(ins_transaction_t); rec.payload=legacy;
    rec.crc32=crc32_bytes((const uint8_t*)&rec,offsetof(tx_disk_record_t,crc32));
    if(prefs.putBytes(key,&rec,sizeof(rec))!=sizeof(rec)) return false;
    *out=legacy;
    return true;
  }
  return false;
}

static bool write_tx_slot(uint8_t slot, const ins_transaction_t *tx) {
  if(!valid_tx_payload(tx)) return false;
  tx_disk_record_t rec; memset(&rec,0,sizeof(rec));
  rec.magic=TX_RECORD_MAGIC; rec.version=TX_RECORD_VERSION;
  rec.payload_size=sizeof(ins_transaction_t); rec.payload=*tx;
  rec.crc32=crc32_bytes((const uint8_t*)&rec,offsetof(tx_disk_record_t,crc32));
  char key[8]; tx_key(slot,key);
  return prefs.putBytes(key,&rec,sizeof(rec))==sizeof(rec);
}

static void user_key(uint8_t slot, char key[8]) { snprintf(key,8,"usr%u",(unsigned)slot); }
static bool valid_username(const char *s) {
  if(!s) return false;
  size_t n=strlen(s);
  if(n<3 || n>15) return false;
  for(size_t i=0;i<n;i++) { char c=s[i]; if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-')) return false; }
  return true;
}
static bool read_user_slot_any(uint8_t slot, user_disk_record_t *rec) {
  if(!ready || slot>=USER_CAP || !rec) return false;
  char key[8]; user_key(slot,key);
  if(prefs.getBytesLength(key)!=sizeof(*rec) || prefs.getBytes(key,rec,sizeof(*rec))!=sizeof(*rec)) return false;
  uint32_t crc=crc32_bytes((const uint8_t*)rec,offsetof(user_disk_record_t,crc32));
  return rec->magic==USER_MAGIC && rec->version==USER_VERSION && rec->crc32==crc &&
    rec->user.enabled<=1 && rec->user.role>=INS_ROLE_ADMIN && rec->user.role<=INS_ROLE_TECHNICIAN &&
    valid_username(rec->user.username) && rec->user.display_name[0] &&
    strnlen(rec->user.display_name,sizeof(rec->user.display_name))<sizeof(rec->user.display_name);
}
static bool read_user_slot(uint8_t slot, user_disk_record_t *rec) {
  return read_user_slot_any(slot,rec) && rec->user.enabled==1;
}
static bool write_user_slot(uint8_t slot, user_disk_record_t *rec) {
  if(slot>=USER_CAP || !rec) return false;
  rec->magic=USER_MAGIC; rec->version=USER_VERSION;
  rec->crc32=crc32_bytes((const uint8_t*)rec,offsetof(user_disk_record_t,crc32));
  char key[8]; user_key(slot,key);
  return prefs.putBytes(key,rec,sizeof(*rec))==sizeof(*rec);
}
static bool make_pin_hash(const char *pin,const uint8_t salt[16],uint8_t out[32]) {
  char input[64]; size_t used=0;
  for(size_t i=0;i<16;i++) { int n=snprintf(input+used,sizeof(input)-used,"%02x",salt[i]); if(n!=2) return false; used+=2; }
  int n=snprintf(input+used,sizeof(input)-used,":%s",pin);
  if(n<0 || (size_t)n>=sizeof(input)-used) return false;
  mbedtls_sha256((const unsigned char*)input,strlen(input),out,0); memset(input,0,sizeof(input)); return true;
}
static bool valid_pin(const char *pin) {
  if (!pin) return false;
  size_t n=strlen(pin);
  if (n<6 || n>8) return false;
  for(size_t i=0;i<n;i++) if(pin[i]<'0'||pin[i]>'9') return false;
  return true;
}

static bool pin_hash(const char *pin, uint8_t out[32]) {
  uint8_t salt[16];
  if (prefs.getBytes("pin_salt", salt, sizeof(salt)) != sizeof(salt)) return false;
  char input[64]; size_t used=0;
  for (size_t i=0;i<sizeof(salt);i++) {
    int n=snprintf(input+used,sizeof(input)-used,"%02x",salt[i]);
    if(n!=2) return false;
    used+=(size_t)n;
  }
  int n=snprintf(input+used,sizeof(input)-used,":%s",pin);
  if(n<0 || (size_t)n>=sizeof(input)-used) return false;
  mbedtls_sha256((const unsigned char*)input,strlen(input),out,0);
  memset(input,0,sizeof(input)); memset(salt,0,sizeof(salt));
  return true;
}

bool ins_services_begin(void) { ready=prefs.begin("insaf",false); return ready; }

bool ins_time_set_epoch(uint32_t unix_epoch) {
  /* Reject implausible pre-2020 values and avoid overflowing signed time APIs. */
  if (unix_epoch < 1577836800UL || unix_epoch > 4102444799UL) return false;
  clock_epoch_base = unix_epoch;
  clock_millis_base = millis();
  clock_valid = true;
  return true;
}

uint32_t ins_time_now_epoch(void) {
  if (!clock_valid) return 0;
  return clock_epoch_base + (uint32_t)((millis() - clock_millis_base) / 1000UL);
}

bool ins_time_is_valid(void) { return clock_valid; }

bool ins_settings_load(ins_settings_t *out) {
  if(!ready || !out) return false;
  memset(out,0,sizeof(*out));
  strlcpy(out->depot_name,prefs.getString("depot","Insaf Air").c_str(),sizeof(out->depot_name));
  static const char *dl[3]={"Galon penuh","Setengah galon","Jeriken kecil"};
  static const uint32_t dp[3]={9500,5000,2500}, dm[3]={19000,10000,5000};
  uint8_t n=prefs.getUChar("nprod",3);
  if(n>INS_PACKAGE_MAX) n=3;
  out->package_count=n;
  for(int i=0;i<INS_PACKAGE_MAX;i++) {
    char k[12];
    const char *fallback=i<3?dl[i]:"Ukuran baru";
    snprintf(k,sizeof(k),"lab%d",i);
    strlcpy(out->package[i].label,prefs.getString(k,fallback).c_str(),sizeof(out->package[i].label));
    if(!out->package[i].label[0]) strlcpy(out->package[i].label,fallback,sizeof(out->package[i].label));
    snprintf(k,sizeof(k),"p%d",i);
    out->package[i].price=prefs.getUInt(k,i<3?dp[i]:1000);
    snprintf(k,sizeof(k),"ml%d",i);
    out->package[i].ml=prefs.getUInt(k,i<3?dm[i]:1000);
  }
  out->rinse_seconds=prefs.getUShort("rinse",10);
  out->brightness=prefs.getUChar("bright",100);
  return true;
}

bool ins_settings_save(const ins_settings_t *s) {
  if(!ready || !s || !s->depot_name[0] || strnlen(s->depot_name,sizeof(s->depot_name))>=sizeof(s->depot_name) || s->brightness>100 || s->rinse_seconds>300) return false;
  if(s->package_count>INS_PACKAGE_MAX) return false;
  for(int i=0;i<s->package_count;i++) {
    if(!s->package[i].label[0] || strnlen(s->package[i].label,sizeof(s->package[i].label))>=sizeof(s->package[i].label)) return false;
    if(s->package[i].price>1000000 || s->package[i].ml<50 || s->package[i].ml>20000) return false;
  }
  if(prefs.putString("depot",s->depot_name)==0) return false;
  if(prefs.putUChar("nprod",s->package_count)==0) return false;
  for(int i=0;i<s->package_count;i++) {
    char k[12];
    snprintf(k,sizeof(k),"lab%d",i); if(prefs.putString(k,s->package[i].label)==0) return false;
    snprintf(k,sizeof(k),"p%d",i); if(prefs.putUInt(k,s->package[i].price)==0) return false;
    snprintf(k,sizeof(k),"ml%d",i); if(prefs.putUInt(k,s->package[i].ml)==0) return false;
  }
  if(prefs.putUShort("rinse",s->rinse_seconds)==0) return false;
  if(prefs.putUChar("bright",s->brightness)==0) return false;
  (void)ins_audit_append("settings_save",s->depot_name); return true;
}

bool ins_auth_is_configured(void) { return ready && prefs.getBytesLength("pin_hash")==32 && prefs.getBytesLength("pin_salt")==16; }

bool ins_auth_set_pin(const char *pin) {
  if(!ready || !valid_pin(pin)) return false;
  uint8_t salt[16]; for(size_t i=0;i<sizeof(salt);i++) salt[i]=(uint8_t)esp_random();
  if(prefs.putBytes("pin_salt",salt,sizeof(salt))!=sizeof(salt)) { memset(salt,0,sizeof(salt)); return false; }
  uint8_t hash[32]; bool hashed=pin_hash(pin,hash); bool ok=hashed && prefs.putBytes("pin_hash",hash,sizeof(hash))==sizeof(hash);
  memset(hash,0,sizeof(hash)); memset(salt,0,sizeof(salt)); unlocked=false; failures=0; lock_until=0;
  return ok;
}

ins_auth_result_t ins_auth_verify_pin(const char *pin) {
  if(!ready) return INS_AUTH_STORAGE_ERROR;
  if(!ins_auth_is_configured()) return INS_AUTH_NOT_CONFIGURED;
  if((int32_t)(millis()-lock_until)<0) return INS_AUTH_LOCKED;
  if(!valid_pin(pin)) return INS_AUTH_BAD_PIN;
  uint8_t expected[32],actual[32];
  if(prefs.getBytes("pin_hash",expected,sizeof(expected))!=sizeof(expected)) return INS_AUTH_STORAGE_ERROR;
  if(!pin_hash(pin,actual)) { memset(expected,0,sizeof(expected)); return INS_AUTH_STORAGE_ERROR; }
  uint8_t diff=0; for(size_t i=0;i<sizeof(actual);i++) diff|=(uint8_t)(actual[i]^expected[i]);
  memset(expected,0,sizeof(expected)); memset(actual,0,sizeof(actual));
  if(diff==0) { failures=0; unlocked=true; session_role=INS_ROLE_ADMIN; strlcpy(session_username,"admin",sizeof(session_username)); strlcpy(session_display_name,"Administrator",sizeof(session_display_name)); auth_last_activity=millis(); (void)ins_audit_append("login","admin"); return INS_AUTH_OK; }
  if(++failures>=5) { failures=0; lock_until=millis()+30000UL; return INS_AUTH_LOCKED; }
  return INS_AUTH_BAD_PIN;
}
void ins_auth_logout(void) { if(unlocked) (void)ins_audit_append("logout",session_username); unlocked=false; auth_last_activity=0; session_role=INS_ROLE_NONE; session_username[0]=0; session_display_name[0]=0; }
bool ins_auth_is_unlocked(void) {
  if (unlocked && (uint32_t)(millis()-auth_last_activity)>=AUTH_IDLE_TIMEOUT_MS) {
    ins_auth_logout();
  }
  return unlocked;
}
void ins_auth_touch(void) {
  if (unlocked) auth_last_activity=millis();
}

ins_role_t ins_auth_role(void) { return ins_auth_is_unlocked()?session_role:INS_ROLE_NONE; }
const char *ins_auth_username(void) { return ins_auth_is_unlocked()?session_username:""; }
const char *ins_auth_display_name(void) { return ins_auth_is_unlocked()?session_display_name:""; }
bool ins_auth_can_manage_users(void) { return ins_auth_role()==INS_ROLE_ADMIN; }
bool ins_auth_can_manage_settings(void) { ins_role_t r=ins_auth_role(); return r==INS_ROLE_ADMIN || r==INS_ROLE_TECHNICIAN; }
bool ins_auth_can_confirm_cash(void) { ins_role_t r=ins_auth_role(); return r==INS_ROLE_ADMIN || r==INS_ROLE_OPERATOR; }
bool ins_auth_can_maintenance(void) { ins_role_t r=ins_auth_role(); return r==INS_ROLE_ADMIN || r==INS_ROLE_TECHNICIAN; }
uint8_t ins_user_count(void) { if(!ready) return 0; uint8_t n=0; for(uint8_t i=0;i<USER_CAP;i++){user_disk_record_t r; if(read_user_slot(i,&r)) n++;} return n; }
bool ins_user_read(uint8_t index,ins_user_t *out) { if(!out || index>=USER_CAP) return false; user_disk_record_t r; if(!read_user_slot(index,&r)) return false; *out=r.user; return true; }
bool ins_user_create(const char *username,const char *display_name,ins_role_t role,const char *pin) {
  if(!ready || !ins_auth_can_manage_users() || !valid_username(username) || strcmp(username,"admin")==0 || !display_name || !display_name[0] ||
     strnlen(display_name,24)>=24 || role<INS_ROLE_OPERATOR || role>INS_ROLE_TECHNICIAN || !valid_pin(pin)) return false;
  int free_slot=-1;
  for(uint8_t i=0;i<USER_CAP;i++) {
    user_disk_record_t old;
    if(read_user_slot_any(i,&old)) {
      if(old.user.enabled && strcmp(old.user.username,username)==0) return false;
      if(!old.user.enabled && free_slot<0) free_slot=i;
    }
  }
  for(uint8_t i=0;i<USER_CAP && free_slot<0;i++) { char key[8]; user_key(i,key); if(prefs.getBytesLength(key)==0) free_slot=i; }
  if(free_slot<0) return false;
  user_disk_record_t rec; memset(&rec,0,sizeof(rec)); strlcpy(rec.user.username,username,sizeof(rec.user.username));
  strlcpy(rec.user.display_name,display_name,sizeof(rec.user.display_name)); rec.user.role=(uint8_t)role; rec.user.enabled=1;
  for(size_t i=0;i<sizeof(rec.salt);i++) rec.salt[i]=(uint8_t)esp_random();
  if(!make_pin_hash(pin,rec.salt,rec.pin_hash)) return false;
  bool ok=write_user_slot((uint8_t)free_slot,&rec);
  if(ok) (void)ins_audit_append("user_create",username);
  return ok;
}
ins_auth_result_t ins_user_verify(const char *username,const char *pin) {
  if(!ready) return INS_AUTH_STORAGE_ERROR;
  if(!valid_username(username) || !valid_pin(pin)) return INS_AUTH_BAD_PIN;
  if((int32_t)(millis()-lock_until)<0) return INS_AUTH_LOCKED;
  user_disk_record_t rec; bool found=false;
  for(uint8_t i=0;i<USER_CAP;i++){ if(read_user_slot(i,&rec) && strcmp(rec.user.username,username)==0){found=true;break;} }
  if(!found) { if(++failures>=5){failures=0;lock_until=millis()+30000UL;return INS_AUTH_LOCKED;} return INS_AUTH_BAD_PIN; }
  uint8_t actual[32]; if(!make_pin_hash(pin,rec.salt,actual)) return INS_AUTH_STORAGE_ERROR;
  uint8_t diff=0; for(size_t i=0;i<32;i++) diff|=(uint8_t)(actual[i]^rec.pin_hash[i]); memset(actual,0,sizeof(actual));
  if(diff) { if(++failures>=5){failures=0;lock_until=millis()+30000UL;return INS_AUTH_LOCKED;} return INS_AUTH_BAD_PIN; }
  failures=0; unlocked=true; session_role=(ins_role_t)rec.user.role;
  strlcpy(session_username,rec.user.username,sizeof(session_username)); strlcpy(session_display_name,rec.user.display_name,sizeof(session_display_name)); auth_last_activity=millis();
  (void)ins_audit_append("login",username); return INS_AUTH_OK;
}
bool ins_user_disable(const char *username) {
  if(!ready || !ins_auth_can_manage_users() || !valid_username(username) || strcmp(username,session_username)==0) return false;
  for(uint8_t i=0;i<USER_CAP;i++){ user_disk_record_t rec; if(read_user_slot(i,&rec) && strcmp(rec.user.username,username)==0){ rec.user.enabled=0; bool ok=write_user_slot(i,&rec); if(ok) (void)ins_audit_append("user_disable",username); return ok; } }
  return false;
}
bool ins_user_change_pin(const char *username,const char *new_pin) {
  if(!ready || !username || !valid_pin(new_pin)) return false;
  bool self=(strcmp(username,session_username)==0 && ins_auth_is_unlocked());
  if(!self && !ins_auth_can_manage_users()) return false;
  for(uint8_t i=0;i<USER_CAP;i++){ user_disk_record_t rec; if(read_user_slot(i,&rec) && strcmp(rec.user.username,username)==0){ for(size_t j=0;j<16;j++) rec.salt[j]=(uint8_t)esp_random(); if(!make_pin_hash(new_pin,rec.salt,rec.pin_hash)) return false; bool ok=write_user_slot(i,&rec); if(ok) (void)ins_audit_append("pin_change",username); return ok; } }
  return false;
}

bool ins_audit_append(const char *action, const char *detail) {
  if (!ready || !action || !action[0] || strnlen(action,24)>=24 || !detail || strnlen(detail,40)>=40) return false;
  uint8_t count=prefs.getUChar("au_count",0), head=prefs.getUChar("au_head",0);
  if (count>AUDIT_CAP) count=AUDIT_CAP;
  head=(uint8_t)(head%AUDIT_CAP);
  uint8_t slot=head; audit_disk_record_t rec; memset(&rec,0,sizeof(rec)); rec.magic=AUDIT_MAGIC;
  rec.payload.uptime_ms=millis(); strlcpy(rec.payload.username,unlocked?session_username:"system",sizeof(rec.payload.username));
  strlcpy(rec.payload.action,action,sizeof(rec.payload.action)); strlcpy(rec.payload.detail,detail,sizeof(rec.payload.detail));
  rec.crc32=crc32_bytes((const uint8_t*)&rec,offsetof(audit_disk_record_t,crc32));
  char key[8]; audit_key(slot,key); if(prefs.putBytes(key,&rec,sizeof(rec))!=sizeof(rec)) return false;
  head=(uint8_t)((head+1U)%AUDIT_CAP); if(count<AUDIT_CAP) count++;
  return prefs.putUChar("au_head",head)>0 && prefs.putUChar("au_count",count)>0;
}
bool ins_audit_clear(void) {
  if (!ready || !ins_auth_is_unlocked()) return false;
  if (prefs.putUChar("au_count", 0) == 0) return false;
  if (prefs.putUChar("au_head", 0) == 0) return false;
  return true;
}
uint8_t ins_audit_count(void) { if(!ready) return 0; uint8_t n=prefs.getUChar("au_count",0); return n>AUDIT_CAP?AUDIT_CAP:n; }
bool ins_audit_read_latest(uint8_t index, ins_audit_entry_t *out) {
  uint8_t count=ins_audit_count(), head=prefs.getUChar("au_head",0); if(!out || index>=count) return false;
  uint8_t slot=(uint8_t)((head+AUDIT_CAP-1U-index)%AUDIT_CAP); audit_disk_record_t rec;
  if(!read_audit_slot(slot,&rec)) return false;
  *out=rec.payload; return true;
}
bool ins_backup_create(void) {
  if(!ready || !ins_auth_can_manage_users()) return false;
  settings_backup_t b; memset(&b,0,sizeof(b)); b.magic=BACKUP_MAGIC; b.version=1;
  if(!ins_settings_load(&b.settings)) return false;
  b.crc32=crc32_bytes((const uint8_t*)&b,offsetof(settings_backup_t,crc32));
  bool ok=prefs.putBytes("cfg_backup",&b,sizeof(b))==sizeof(b);
  if(ok) (void)ins_audit_append("backup_create","checkpoint konfigurasi tersimpan");
  return ok;
}
bool ins_backup_restore(void) {
  if(!ready || !ins_auth_can_manage_users()) return false;
  settings_backup_t b; if(prefs.getBytes("cfg_backup",&b,sizeof(b))!=sizeof(b)) return false;
  if(b.magic!=BACKUP_MAGIC || b.version!=1 || b.crc32!=crc32_bytes((const uint8_t*)&b,offsetof(settings_backup_t,crc32))) return false;
  if(!ins_settings_save(&b.settings)) return false;
  (void)ins_audit_append("backup_restore","restore konfigurasi dari checkpoint");
  return true;
}

/*
 * Reconcile transactions left in an in-flight state by a power loss/reboot.
 * A pending order was not verified as paid, so it is closed as failed.
 * A paid/dispensing order may have received water; it must be reviewed and
 * must never be silently replayed on boot.
 */
void ins_tx_recover_on_boot(void) {
  if (!ready) return;
  uint8_t count=ins_tx_count();
  for (uint8_t i=0;i<count;i++) {
    ins_transaction_t tx;
    if (!ins_tx_read_latest(i,&tx)) continue;
    bool changed=false;
    if (tx.state==INS_TX_PENDING) {
      tx.state=INS_TX_FAILED;
      changed=true;
    } else if (tx.state==INS_TX_PAID || tx.state==INS_TX_DISPENSING) {
      tx.state=INS_TX_REFUND_REVIEW;
      changed=true;
    }
    if (changed) ins_tx_upsert(&tx);
  }
}

bool ins_tx_upsert(const ins_transaction_t *tx) {
  if(!ready || !valid_tx_payload(tx)) return false;
  uint8_t count=prefs.getUChar("tx_count",0), head=prefs.getUChar("tx_head",0);
  if(count>TX_CAP) count=TX_CAP;
  head=(uint8_t)(head%TX_CAP);

  /* Update an existing order in place; enforce forward-only state transitions. */
  for(uint8_t i=0;i<count;i++) {
    uint8_t slot=(uint8_t)((head+TX_CAP-1-i)%TX_CAP);
    ins_transaction_t old;
    if(read_tx_slot(slot,&old) && strncmp(old.order_id,tx->order_id,sizeof(old.order_id))==0) {
      if(!transition_allowed(old.state,tx->state)) return false;
      if(tx->delivered_ml<old.delivered_ml) return false;
      if(tx->target_ml!=old.target_ml || tx->amount!=old.amount || tx->package_id!=old.package_id) return false;
      return write_tx_slot(slot,tx);
    }
  }

  /* Never permit a duplicate order ID to be inserted as a second row. */
  char key[8]; tx_key(head,key);
  if(!write_tx_slot(head,tx)) return false;
  uint8_t next=(uint8_t)((head+1)%TX_CAP);
  if(prefs.putUChar("tx_head",next)!=1) return false;
  if(count<TX_CAP && prefs.putUChar("tx_count",(uint8_t)(count+1))!=1) return false;
  return true;
}
bool ins_tx_append(const ins_transaction_t *tx) { return ins_tx_upsert(tx); }
uint8_t ins_tx_count(void) { if(!ready) return 0; uint8_t n=prefs.getUChar("tx_count",0); return n>TX_CAP?TX_CAP:n; }
bool ins_tx_read_latest(uint8_t newest_index, ins_transaction_t *out) {
  if(!ready || !out) return false;
  uint8_t count=ins_tx_count(); if(newest_index>=count) return false;
  uint8_t head=(uint8_t)(prefs.getUChar("tx_head",0)%TX_CAP);
  uint8_t slot=(uint8_t)((head+TX_CAP-1-newest_index)%TX_CAP);
  return read_tx_slot(slot,out);
}

bool ins_tx_journal_health(uint8_t *valid_records, uint8_t *corrupt_records) {
  if(!ready || !valid_records || !corrupt_records) return false;
  uint8_t good=0,bad=0,count=ins_tx_count();
  uint8_t head=(uint8_t)(prefs.getUChar("tx_head",0)%TX_CAP);
  for(uint8_t i=0;i<count;i++) {
    uint8_t slot=(uint8_t)((head+TX_CAP-1-i)%TX_CAP);
    ins_transaction_t tx;
    if(read_tx_slot(slot,&tx)) good++; else bad++;
  }
  *valid_records=good; *corrupt_records=bad;
  return bad==0;
}


bool ins_tx_report_read(ins_tx_report_t *out) {
  if (!ready || !out) return false;
  memset(out, 0, sizeof(*out));
  uint8_t count = ins_tx_count();
  out->total_records = count;
  uint8_t head = (uint8_t)(prefs.getUChar("tx_head", 0) % TX_CAP);
  for (uint8_t i = 0; i < count; ++i) {
    uint8_t slot = (uint8_t)((head + TX_CAP - 1U - i) % TX_CAP);
    ins_transaction_t tx;
    if (!read_tx_slot(slot, &tx)) { out->unreadable_records++; continue; }
    switch (tx.state) {
      case INS_TX_DONE:
        if (out->done_count < UINT8_MAX) out->done_count++;
        out->completed_revenue += tx.amount;
        out->delivered_ml += tx.delivered_ml;
        break;
      case INS_TX_FAILED:
        if (out->failed_count < UINT8_MAX) out->failed_count++;
        break;
      case INS_TX_PAID:
      case INS_TX_DISPENSING:
      case INS_TX_REFUND_REVIEW:
        if (out->review_count < UINT8_MAX) out->review_count++;
        out->review_amount += tx.amount;
        out->delivered_ml += tx.delivered_ml;
        break;
      case INS_TX_PENDING:
      default:
        if (out->active_count < UINT8_MAX) out->active_count++;
        break;
    }
  }
  return true;
}

bool ins_storage_health_read(ins_storage_health_t *out) {
  if (!ready || !out) return false;
  memset(out, 0, sizeof(*out));
  out->transaction_ok = ins_tx_journal_health(&out->transaction_valid, &out->transaction_corrupt);
  uint8_t count = ins_audit_count();
  for (uint8_t i = 0; i < count; ++i) {
    ins_audit_entry_t entry;
    if (ins_audit_read_latest(i, &entry)) out->audit_valid++;
    else out->audit_corrupt++;
  }
  out->audit_ok = (out->audit_corrupt == 0 && out->audit_valid == count);
  return true;
}
