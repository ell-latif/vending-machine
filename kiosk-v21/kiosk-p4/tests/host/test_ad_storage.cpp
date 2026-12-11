#include "src/advertising/ins_ad_storage.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <cstring>

struct FakeFile { char path[64]; uint32_t size; char hash[65]; bool used; };
static FakeFile files[16];
static bool fail_move=false;
static unsigned char manifest_bytes[2048];
static size_t manifest_size=0;
static bool fail_manifest_write=false;
static FakeFile *find_file(const char *p) {
  for (auto &f:files) if (f.used && strcmp(f.path,p)==0) return &f;
  return nullptr;
}
static bool file_size(const char *p,uint32_t *s,void*) {
  FakeFile *f=find_file(p); if(!f) return false; *s=f->size; return true;
}
static bool sha_file(const char *p,char out[65],void*) {
  FakeFile *f=find_file(p); if(!f) return false; strcpy(out,f->hash); return true;
}
static bool make_dirs(const char*,void*) { return true; }
static bool move_file(const char *from,const char *to,void*) {
  if(fail_move) return false;
  FakeFile *f=find_file(from); if(!f || find_file(to)) return false;
  strcpy(f->path,to); return true;
}
static bool remove_file(const char *p,void*) {
  FakeFile *f=find_file(p); if(!f) return false; f->used=false; return true;
}
static bool write_manifest(const char*,const void *data,size_t size,void*) {
  if(fail_manifest_write || size>sizeof(manifest_bytes)) return false;
  memcpy(manifest_bytes,data,size); manifest_size=size; return true;
}
static bool read_manifest(const char*,void *data,size_t capacity,size_t *size_out,void*) {
  if(!manifest_size || manifest_size>capacity) return false;
  memcpy(data,manifest_bytes,manifest_size); *size_out=manifest_size; return true;
}
static void put(const char *path,uint32_t size,const char *hash) {
  FakeFile *existing=find_file(path);
  if(existing) { existing->size=size; strcpy(existing->hash,hash); return; }
  for(auto &f:files) if(!f.used) { strcpy(f.path,path); f.size=size; strcpy(f.hash,hash); f.used=true; return; }
  assert(false);
}
static ins_ad_playlist_t playlist(uint32_t rev) {
  ins_ad_playlist_t p{}; p.schema_version=1; p.revision=rev; p.item_count=2;
  strcpy(p.items[0].id,"promo-air"); strcpy(p.items[0].path,"/ads/promo-air.jpg");
  memset(p.items[0].sha256,'a',64); p.items[0].sha256[64]=0;
  p.items[0].size_bytes=100; p.items[0].duration_seconds=10; p.items[0].media_type=INS_AD_IMAGE_JPEG; p.items[0].enabled=1;
  strcpy(p.items[1].id,"promo-filter"); strcpy(p.items[1].path,"/ads/promo-filter.png");
  memset(p.items[1].sha256,'b',64); p.items[1].sha256[64]=0;
  p.items[1].size_bytes=200; p.items[1].duration_seconds=12; p.items[1].media_type=INS_AD_IMAGE_PNG; p.items[1].enabled=1;
  return p;
}
int main() {
  ins_ad_clear_playlist();
  const ins_ad_storage_ops_t ops{file_size,sha_file,make_dirs,move_file,remove_file,write_manifest,read_manifest,nullptr};
  auto p=playlist(1);
  put("/ads/.staging/promo-air.part",100,std::string(64,'a').c_str());
  put("/ads/.staging/promo-filter.part",200,std::string(64,'b').c_str());
  assert(ins_ad_cache_commit(&p,&ops,0)==INS_AD_SYNC_OK);
  assert(ins_ad_active_revision()==1);
  assert(find_file("/ads/r1/promo-air.jpg") && find_file("/ads/r1/promo-filter.png"));
  ins_ad_clear_playlist();
  assert(ins_ad_restore_active(&ops,0)==INS_AD_SYNC_OK);
  assert(ins_ad_active_revision()==1); /* survives runtime restart */

  auto bad=playlist(2);
  put("/ads/.staging/promo-air.part",100,std::string(64,'a').c_str());
  put("/ads/.staging/promo-filter.part",200,std::string(64,'c').c_str());
  assert(ins_ad_cache_commit(&bad,&ops,1)==INS_AD_SYNC_ERR_HASH);
  assert(ins_ad_active_revision()==1); /* previous playlist remains active */
  assert(find_file("/ads/r1/promo-air.jpg"));

  auto failed=playlist(3);
  put("/ads/.staging/promo-air.part",100,std::string(64,'a').c_str());
  put("/ads/.staging/promo-filter.part",200,std::string(64,'b').c_str());
  fail_move=true;
  assert(ins_ad_cache_commit(&failed,&ops,1)==INS_AD_SYNC_ERR_MOVE);
  fail_move=false;
  assert(ins_ad_active_revision()==1);
  fail_manifest_write=true;
  auto manifest_fail=playlist(4);
  put("/ads/.staging/promo-air.part",100,std::string(64,'a').c_str());
  put("/ads/.staging/promo-filter.part",200,std::string(64,'b').c_str());
  assert(ins_ad_cache_commit(&manifest_fail,&ops,1)==INS_AD_SYNC_ERR_ACTIVATE);
  fail_manifest_write=false;
  assert(ins_ad_active_revision()==1);
  std::puts("v19 advertising persistence/recovery test PASS");
}
