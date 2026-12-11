#pragma once
#include <map>
#include <string>
#include <vector>
#include <cstring>
class Preferences { std::map<std::string,std::vector<unsigned char>> b; public:
 bool begin(const char*,bool){return true;}
 size_t getBytesLength(const char*k){auto i=b.find(k);return i==b.end()?0:i->second.size();}
 size_t getBytes(const char*k,void*out,size_t n){auto i=b.find(k);if(i==b.end()||i->second.size()!=n)return 0;std::memcpy(out,i->second.data(),n);return n;}
 size_t putBytes(const char*k,const void*in,size_t n){auto &v=b[k];v.resize(n);std::memcpy(v.data(),in,n);return n;}
 std::string getString(const char*k,const char*d){auto i=b.find(k);if(i==b.end())return d;return std::string(i->second.begin(),i->second.end());}
 size_t putString(const char*k,const std::string&s){return putBytes(k,s.c_str(),s.size()+1);}
 uint32_t getUInt(const char*k,uint32_t d){uint32_t v;return getBytes(k,&v,4)==4?v:d;}
 size_t putUInt(const char*k,uint32_t v){return putBytes(k,&v,4);}
 uint16_t getUShort(const char*k,uint16_t d){uint16_t v;return getBytes(k,&v,2)==2?v:d;}
 size_t putUShort(const char*k,uint16_t v){return putBytes(k,&v,2);}
 uint8_t getUChar(const char*k,uint8_t d){uint8_t v;return getBytes(k,&v,1)==1?v:d;}
 size_t putUChar(const char*k,uint8_t v){return putBytes(k,&v,1);}
};
