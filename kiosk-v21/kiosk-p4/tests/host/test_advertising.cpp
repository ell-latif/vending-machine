#include "src/advertising/ins_advertising.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static ins_ad_playlist_t sample() {
  ins_ad_playlist_t p{};
  p.schema_version=1; p.revision=2; p.item_count=2;
  strcpy(p.items[0].id,"promo-air");
  strcpy(p.items[0].path,"/ads/promo-air.jpg");
  memset(p.items[0].sha256,'a',64); p.items[0].sha256[64]='\0';
  p.items[0].size_bytes=120000; p.items[0].duration_seconds=10;
  p.items[0].media_type=INS_AD_IMAGE_JPEG; p.items[0].enabled=1;
  strcpy(p.items[1].id,"promo-filter");
  strcpy(p.items[1].path,"/ads/promo-filter.png");
  memset(p.items[1].sha256,'b',64); p.items[1].sha256[64]='\0';
  p.items[1].size_bytes=180000; p.items[1].duration_seconds=12;
  p.items[1].media_type=INS_AD_IMAGE_PNG; p.items[1].enabled=1;
  return p;
}
int main() {
  ins_ad_clear_playlist();
  ins_ad_playlist_t p=sample();
  assert(ins_ad_validate_playlist(&p)==INS_AD_OK);
  assert(ins_ad_activate_playlist(&p,false,0)==INS_AD_ERR_NOT_VERIFIED);
  assert(ins_ad_active_revision()==0);
  assert(ins_ad_activate_playlist(&p,true,0)==INS_AD_OK);
  assert(ins_ad_active_revision()==2 && ins_ad_active_item_count()==2);
  assert(ins_ad_playback_allowed(true,false,true,0));
  assert(!ins_ad_playback_allowed(false,false,true,0));
  assert(!ins_ad_playback_allowed(true,true,true,0));
  assert(!ins_ad_playback_allowed(true,false,false,0));
  const ins_ad_item_t *it=ins_ad_current(0);
  assert(it && strcmp(it->id,"promo-air")==0);
  it=ins_ad_advance(0);
  assert(it && strcmp(it->id,"promo-filter")==0);
  p.revision=3; p.valid_from_epoch=1800000000UL; p.valid_until_epoch=1801000000UL;
  assert(ins_ad_activate_playlist(&p,true,2)==INS_AD_OK);
  assert(!ins_ad_playback_allowed(true,false,true,0));
  assert(!ins_ad_playback_allowed(true,false,true,1799999999UL));
  assert(ins_ad_playback_allowed(true,false,true,1800000000UL));
  assert(!ins_ad_playback_allowed(true,false,true,1801000001UL));
  p.revision=4; strcpy(p.items[0].path,"/ads/../secret.jpg");
  assert(ins_ad_validate_playlist(&p)==INS_AD_ERR_PATH);
  p=sample(); p.revision=2;
  assert(ins_ad_activate_playlist(&p,true,2)==INS_AD_ERR_REVISION);
  std::puts("v16 advertising manifest/playback policy test PASS");
}
