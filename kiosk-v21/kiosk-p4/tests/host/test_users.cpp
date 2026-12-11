#include "src/app/insaf_services.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main() {
  assert(ins_services_begin());
  assert(ins_auth_set_pin("123456"));
  assert(ins_auth_verify_pin("123456")==INS_AUTH_OK);
  assert(ins_auth_role()==INS_ROLE_ADMIN);
  ins_settings_t cfg{}; assert(ins_settings_load(&cfg));
  std::strcpy(cfg.depot_name,"Depo Utama"); cfg.package[0].price=12000;
  assert(ins_settings_save(&cfg));
  assert(ins_backup_create());
  std::strcpy(cfg.depot_name,"Nama Sementara"); cfg.package[0].price=15000;
  assert(ins_settings_save(&cfg));
  assert(ins_backup_restore());
  ins_settings_t restored{}; assert(ins_settings_load(&restored));
  assert(std::strcmp(restored.depot_name,"Depo Utama")==0 && restored.package[0].price==12000);
  assert(ins_audit_count()>=3);
  ins_audit_entry_t audit{}; assert(ins_audit_read_latest(0,&audit));
  assert(std::strcmp(audit.action,"backup_restore")==0);
  assert(ins_auth_can_manage_users());
  assert(!ins_user_create("admin", "Fake Admin", INS_ROLE_OPERATOR, "123456"));
  assert(ins_user_create("operator1","Operator Satu",INS_ROLE_OPERATOR,"654321"));
  assert(ins_user_create("tech01","Teknisi",INS_ROLE_TECHNICIAN,"987654"));
  assert(!ins_user_create("operator1","Duplikat",INS_ROLE_OPERATOR,"111111"));
  assert(ins_user_count()==2);
  ins_user_t u{}; assert(ins_user_read(0,&u));
  assert(std::strcmp(u.username,"operator1")==0 || std::strcmp(u.username,"tech01")==0);
  assert(ins_user_verify("operator1","654321")==INS_AUTH_OK);
  assert(ins_auth_role()==INS_ROLE_OPERATOR);
  assert(!ins_auth_can_manage_users());
  assert(ins_auth_can_confirm_cash());
  assert(!ins_auth_can_manage_settings());
  assert(!ins_user_create("baduser","No",INS_ROLE_OPERATOR,"112233"));
  assert(ins_user_change_pin("operator1","222333"));
  assert(ins_user_verify("operator1","222333")==INS_AUTH_OK);
  assert(ins_user_disable("tech01")==false); /* operator cannot administer accounts */
  ins_auth_logout();
  assert(ins_auth_role()==INS_ROLE_NONE);
  assert(ins_auth_verify_pin("123456")==INS_AUTH_OK);
  assert(ins_user_disable("tech01"));
  assert(ins_user_count()==1);
  assert(ins_user_verify("tech01","987654")==INS_AUTH_BAD_PIN);
  assert(ins_user_create("newtech","Teknisi Baru",INS_ROLE_TECHNICIAN,"456789"));
  assert(ins_user_count()==2); /* slot akun nonaktif dipakai kembali */
  std::puts("v10 multi-user role/auth + v13 audit/backup test PASS");
}
