// Offline checks of the terminal controls table (terminals.hpp). Prints a VERDICT.
#include "terminals.hpp"
#include <cstdio>
using namespace votv::term;
int main(){ int f=0;
 auto def=[](const std::string&,int d){return d;};
 auto m=keys_for(find("ui_consolesAtlas_C"),def);
 std::string d=describe(m); printf("%s\n",d.c_str());
 if(d!="a=Enter b=Three l_thumb=LeftShift l_trigger=LeftAlt x=One y=Two") f++;
 if(find("ui_whatever_C")!=5) f++;
 if(find("ui_laptop_C")!=1) f++;
 for(auto&t:kTerminals) for(auto*l:t.defaults) if(std::string(l)!="Normal" && key_index(l)==0) {printf("bad default %s\n",l); f++;}
 auto m2=keys_for(0,[](const std::string& k,int d){return k=="term_coords_a"?1:d;});
 if(m2.at("a")!="") f++;
 printf("VERDICT %s\n", f?"FAIL":"PASS"); return f; }
