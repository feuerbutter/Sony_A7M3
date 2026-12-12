#include "a7-fl-custom-effective.h"
int a7_custom_effective(const struct a7_custom_catalog*c,uint32_t slot,
 const struct a7_fl_preference*builtin,struct a7_fl_preference*out){
 if(!builtin||!out||builtin==out||builtin->schema!=6)return -1;
 struct a7_custom_look look;
 if(a7_custom_resolve(c,slot,&look))return -1;
 struct a7_fl_preference p=*builtin;
#ifdef A7_FL_FUJI_GFX9
 unsigned bank=look.base>=7?1u:look.base;
 a7_fl_preference_switch(&p,(int)bank);
 p.fuji_model=look.base>=7?look.base:0;
 for(unsigned i=0;i<8;i++)p.parameters[i]=look.values[i];
 for(unsigned i=0;i<7;i++)p.film[bank-1][i]=look.values[i+8];
 p.vignette[bank-1]=look.values[15];
#else
 a7_fl_preference_switch(&p,look.base);
 for(unsigned i=0;i<8;i++)p.parameters[i]=look.values[i];
 for(unsigned i=0;i<7;i++)p.film[look.base-1][i]=look.values[i+8];
 p.vignette[look.base-1]=look.values[15];
#endif
 p.candidate_crc=0;*out=p;return 0;
}
