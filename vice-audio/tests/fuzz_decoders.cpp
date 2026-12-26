// Fuzzing de los decodificadores por el mismo camino que usa el mod (archivo -> ma_decoder).
// Uso: va_fuzz <archivo valido> <ogg|flac|mp3|wav> <semilla> <carpeta temporal> <segundos>. Compilar con -DVA_SANITIZE=ON.
#include "core/cover.h"
#include "core/library.h"
#include "miniaudio.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <chrono>
int main(int c,char**v){ std::string ext=v[2]; std::ifstream i(v[1],std::ios::binary); std::string s((std::istreambuf_iterator<char>(i)),{}); std::mt19937 r(atoi(v[3])); std::string f=std::string(v[4])+"/f"+v[3]+"."+ext; int n=0,ok=0; auto t0=std::chrono::steady_clock::now();
 while(std::chrono::steady_clock::now()-t0<std::chrono::seconds(atoi(v[5]))){ std::string m=s; int k=1+r()%12; size_t hdr=std::min<size_t>(m.size(), r()%3?6000:m.size()); for(;k--;){ size_t p=r()%hdr; switch(r()%4){case 0:m[p]=char(r());break;case 1:m[p]=char(0xFF);break;case 2:m[p]^=char(1<<(r()%8));break;case 3: if(r()%4==0) m.resize(p+1); else for(size_t q=p;q<std::min(m.size(),p+4);q++)m[q]=char(r()); hdr=std::min(hdr,m.size()); break;} }
  {std::ofstream o(f,std::ios::binary);o<<m;} n++;
  va::read_tags(f); va::read_cover(f);
  ma_decoder_config cf=ma_decoder_config_init(ma_format_f32,2,48000); ma_decoder d; if(ma_decoder_init_file(f.c_str(),&cf,&d)==MA_SUCCESS){ static float b[8192]; ma_uint64 g=0,t=0; while(ma_decoder_read_pcm_frames(&d,b,4096,&g)==MA_SUCCESS&&g&&t<48000*5)t+=g; ok++; ma_decoder_uninit(&d);} }
 printf("%s: %d archivos, %d abiertos\n",ext.c_str(),n,ok);}
