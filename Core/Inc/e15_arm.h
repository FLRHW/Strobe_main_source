#ifndef E15_ARM_H
#define E15_ARM_H
#include <stdint.h>
#include <stdbool.h>
typedef struct {uint32_t token,peer,config,issued;bool calibration;} E15Arm;
static inline void e15_revoke(E15Arm *a){a->token=a->peer=a->config=a->issued=0;}
static inline void e15_enter(E15Arm *a){e15_revoke(a);a->calibration=true;}
static inline void e15_exit(E15Arm *a){e15_revoke(a);a->calibration=false;}
static inline bool e15_prepare(E15Arm *a,uint32_t peer,uint32_t cfg,uint32_t id,uint32_t now,bool ready){
    e15_revoke(a);
    if(a->calibration||!ready||!peer||!cfg||!id)return false;
    a->token=id;a->peer=peer;a->config=cfg;a->issued=now;return true;
}
static inline bool e15_confirm(E15Arm *a,uint32_t peer,uint32_t cfg,uint32_t token,uint32_t now,bool ready){
    bool ok=!a->calibration&&ready&&token&&a->token==token&&a->peer==peer&&a->config==cfg&&(uint32_t)(now-a->issued)<30000u;
    e15_revoke(a);return ok;
}
#endif
