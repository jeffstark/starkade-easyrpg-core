// Self-check for patches/liblcf-apple-public-api.patch (macOS): build liblcf with -DLIBLCF_WITH_ICU=OFF, then
// clang++ -std=c++17 -I<liblcf>/src -I<liblcf>/src/generated -I<build>/src this.cpp <build>/liblcf.a ini.o -liconv -framework CoreFoundation
#include <lcf/reader_util.h>
#include <cstdio>
#include <iconv.h>
#include <string>
std::string enc(const char* to, const std::string& u8) { iconv_t c = iconv_open(to, "UTF-8"); std::string out(u8.size()*4,'\0'); char* in=(char*)u8.data(); size_t il=u8.size(), ol=out.size(); char* o=out.data(); iconv(c,&in,&il,&o,&ol); iconv_close(c); out.resize(out.size()-ol); return out; }
int main() {
  struct { const char* cs; const char* text; } t[] = {
    {"SHIFT_JIS", "勇者は村を出て、魔王の城へ向かった。"}, {"CP949", "용사는 마을을 떠나 마왕의 성으로 향했다."},
    {"CP936", "勇者离开了村庄，前往魔王的城堡。"}, {"CP1251", "Герой покинул деревню и отправился в замок."},
    {"CP1252", "Le héros quitta le village et partit vers le château."}, {"CP1252", "Plain ASCII hero text."},
    {"SHIFT_JIS", "アイテム"}, {"SHIFT_JIS", "魔王城"} };
  for (auto& x : t) { auto e = lcf::ReaderUtil::DetectEncodings(enc(x.cs, x.text)); printf("%-9s -> %s (%zu)\n", x.cs, e.empty()?"-":e[0].c_str(), e.size()); }
  printf("norm: [%s] [%s]\n", lcf::ReaderUtil::Normalize("ＡＢＣ Ｈｅｒｏ.TXT").c_str(), lcf::ReaderUtil::Normalize("ﾃｽﾄ").c_str());
}
