/* Zero-flash 3DLUT refresh via SetColorDepth (av-cam 0x40f2 / ObjMsg 0x3100:0x76aa).
 * Briefly nudges ColorDepth RED from 0 to +1 for one frame (~50 ms) and then restores
 * all 6 channels to 0, forcing av-cam's check_3dlut_dirty() to reload 0x30004 without
 * changing ColorMode (0x01070175), triggering @M00B #40, blinking icons, or flashing
 * through another Creative Style.
 * Native TimerManager callbacks are ordinary dispatcher calls, not signals.
 */
#include "a7-fl-preview-cycle.h"
#include "a7-fl-preview-cycle-pins.h"
#ifndef A7_FL_PREVIEW_CYCLE_NS
#define A7_FL_PREVIEW_CYCLE_NS 50000000
#endif
#ifndef A7_FL_PREVIEW_TEMP_STYLE
#define A7_FL_PREVIEW_TEMP_STYLE 1
#endif
#ifdef A7_FL_GFX_DIAL_NATIVE
#include "a7-fl-dial-source.h"
#include "a7-fl-dial-profile.h"
static void *dial_view;
static a7_dial_lookup dial_lookup;
#else
struct stamp {int32_t sec,nsec;};
#endif
enum {
    A7_CD_OBJ_GET_OFF = 0x3ac55eu,
    A7_CD_OBJ_ID_CAM  = 8u,
    A7_CD_CAT_CAM     = 0x3100u,
    A7_CD_MSG_SET     = 0x76aau,
    A7_CD_PARAM_RED   = 0x9a06u,
};
#ifndef A7_FL_PREVIEW_CYCLE_TEST
/* Pinned 16-byte prologues from ILCE-7M3 4.04 libObj.so & libMWF.so. */
static const uint8_t pin_obj_get_if[16]     = {0x80,0xb5,0x00,0xaf,0xbd,0xe8,0x80,0x40,0x30,0xf0,0xbb,0xbc,0x80,0xb5,0x00,0xaf};
static const uint8_t pin_mwf_msg_c1[16]     = {0x2d,0xe9,0xf0,0x41,0x00,0xaf,0x0c,0x4d,0x04,0x46,0x88,0x46,0x16,0x46,0xfb,0xf7};
static const uint8_t pin_mwf_msg_d1[16]     = {0x98,0xb5,0x04,0x46,0x00,0xaf,0xfa,0xf7,0x08,0xeb,0x20,0x46,0x98,0xbd,0x88,0x42};
static const uint8_t pin_mwf_add_param[16]  = {0xf8,0xb5,0x00,0xaf,0x0e,0x46,0x15,0x46,0xfa,0xf7,0x7e,0xea,0x04,0x46,0xfb,0xf7};
static const uint8_t pin_mwf_param_c1[16]   = {0xf8,0xb5,0x00,0xaf,0x0a,0x4d,0x04,0x46,0x0e,0x46,0xf8,0xf7,0x1c,0xec,0x09,0x4b};
static const uint8_t pin_mwf_param_d1[16]   = {0x98,0xb5,0x04,0x46,0x00,0xaf,0xf7,0xf7,0x68,0xea,0x20,0x46,0x98,0xbd,0x80,0xb5};
static const uint8_t pin_mwf_issue_async[16]= {0x2d,0xe9,0xf0,0x43,0x8b,0xb0,0x22,0x4c,0x22,0x4b,0x00,0xaf,0x7c,0x44,0x05,0x46};
#endif

struct native_api {
    void *(*get_obj_if)(unsigned);
    void (*msg_ctor)(void *,unsigned,unsigned);
    void (*msg_dtor)(void *);
    int (*msg_add_param)(void *,unsigned,const void *);
    void (*param_ctor)(void *,int);
    void (*param_dtor)(void *);
    int (*issue_async)(void *,void *);
    void *(*timer_add)(void *,struct stamp *,void (*)(void *,struct stamp *,void *),void *);
    int (*timer_remove)(void *,void *);
};
static struct a7_fl_preview_report report;
static struct a7_fl_preview_cycle_report cycle;
static struct {
    uint32_t lock;
    uintptr_t base,obj;
    void *handle,*mwf_handle,*timer,*record;
    uint32_t expired,repeat;
    int (*readable)(void *,uintptr_t,unsigned);
    void *opaque;
    struct native_api n;
    struct a7_fl_api backup;
    int original[4];
} state;
const struct a7_fl_preview_report *a7_fl_preview_status(void){return &report;}
const struct a7_fl_preview_cycle_report *a7_fl_preview_cycle_status(void){return &cycle;}
static int finish(int rc){report.last_result=rc;__atomic_store_n(&state.lock,0,__ATOMIC_RELEASE);return rc;}
#ifndef A7_FL_PREVIEW_CYCLE_TEST
static int pin_ok(uintptr_t addr,const uint8_t expected[16],
                  int (*readable)(void *,uintptr_t,unsigned),void *opaque) {
    if(readable(opaque,addr,16)!=1)return 0;
    const uint8_t *p=(const uint8_t *)addr;
    for(unsigned i=0;i<16;i++)if(p[i]!=expected[i])return 0;
    return 1;
}
#endif
static int active(const struct a7_fl_api *api,int out[4]) {
    static const uint32_t ids[]={0x1070175,0x1070178,0x1070187,0x107018a};
    for(unsigned i=0;i<4;i++) {
        uint8_t value=0;
        if(api->size(ids[i])!=1||api->read(ids[i],&value)!=1)return A7_FL_PREVIEW_READ;
        out[i]=i?(int)(int8_t)value:(int)value;
    }
    if(!((out[0]>=1&&out[0]<=12)||out[0]==14))return A7_FL_PREVIEW_VALUE;
    for(unsigned i=1;i<4;i++)if(out[i]<-3||out[i]>3)return A7_FL_PREVIEW_VALUE;
    return 0;
}
static int deadline(struct stamp *t) {
#ifdef A7_FL_PREVIEW_CYCLE_TEST
    extern int cycle_test_clock(struct stamp *);
    int rc=cycle_test_clock(t);
#else
    register long nr __asm__("r7")=263,r0 __asm__("r0")=1,r1 __asm__("r1")=(long)t;
    __asm__ volatile("svc #0":"+r"(r0):"r"(nr),"r"(r1):"memory","cc");
    int rc=(int)r0;
#endif
    if(rc||t->sec<0||t->sec>=0x7ffffffe||t->nsec<0||t->nsec>=1000000000)return 0;
    t->nsec+=A7_FL_PREVIEW_CYCLE_NS;if(t->nsec>=1000000000){t->nsec-=1000000000;t->sec++;}return 1;
}
static int send_color_depth(int red_delta) {
    if(!state.n.get_obj_if||!state.n.msg_ctor||!state.n.msg_dtor||
       !state.n.msg_add_param||!state.n.param_ctor||!state.n.param_dtor||
       !state.n.issue_async)return A7_FL_PREVIEW_LIBRARY;
    void *cam=state.n.get_obj_if(A7_CD_OBJ_ID_CAM);
    if(!cam)return A7_FL_PREVIEW_LIBRARY;
    /* Both MWF::ObjMsg and MWF::ParamStd_Template<int,7> are 8 bytes in 4.04;
     * 16-byte aligned slots provide safe stack headroom. */
    uint64_t msg[2]={0,0};
    state.n.msg_ctor(msg,A7_CD_CAT_CAM,A7_CD_MSG_SET);
    int vals[6]={red_delta,0,0,0,0,0};
    for(unsigned i=0;i<6;i++) {
        uint64_t p[2]={0,0};
        state.n.param_ctor(p,vals[i]);
        state.n.msg_add_param(msg,A7_CD_PARAM_RED+i,p);
        state.n.param_dtor(p);
    }
    (void)state.n.issue_async(cam,msg);
    state.n.msg_dtor(msg);
    return 0;
}
static void restore(void *record,struct stamp *now,void *opaque) {
    (void)now;
    while(__atomic_exchange_n(&state.lock,1,__ATOMIC_ACQUIRE)){}
    if(opaque!=&state||!cycle.pending){finish(A7_FL_PREVIEW_TIMER);return;}
    if(cycle.pending==1){
        state.expired=1;finish(A7_FL_PREVIEW_TIMER);
        state.n.timer_remove(state.timer,record);return;
    }
    if(cycle.pending!=2||record!=state.record){finish(A7_FL_PREVIEW_TIMER);return;}
    cycle.pending=3;state.repeat=0;
    __atomic_store_n(&state.lock,0,__ATOMIC_RELEASE);
    state.n.timer_remove(state.timer,record);
    int rc=send_color_depth(0);
    while(__atomic_exchange_n(&state.lock,1,__ATOMIC_ACQUIRE)){}
    state.record=0;cycle.pending=0;cycle.temporary_style=0;
    cycle.restored++;cycle.restore_result=rc?rc:1;
    unsigned repeat=state.repeat;finish(rc?rc:2);
    if(repeat)a7_fl_preview_request(state.base,&state.backup,state.readable,state.opaque);
}
static int process_id(void) {
#ifdef A7_FL_PREVIEW_CYCLE_TEST
    return 42;
#else
    register long nr __asm__("r7")=20,r0 __asm__("r0");
    __asm__ volatile("svc #0":"=r"(r0):"r"(nr):"memory","cc");return (int)r0;
#endif
}
static int prepare(uintptr_t base,int (*readable)(void*,uintptr_t,unsigned),void *opaque) {
    (void)a7_cycle_view_offsets;(void)a7_cycle_view_pins;
    if(state.handle)return state.base==base&&((int*)state.timer)[9]==process_id()?0:A7_FL_PREVIEW_LIBRARY;
    void *(*open)(const char*,int)=(void*)(base+0x15d958);
    void *(*symbol)(void*,const char*)=(void*)(base+0x15c8dc);
    int (*close)(void*)=(void*)(base+0x15bf38);
#ifdef A7_FL_PREVIEW_CYCLE_TEST
    extern void cycle_test_loader(void *(**)(const char*,int),void *(**)(void*,const char*),int (**)(void*));
    cycle_test_loader(&open,&symbol,&close);
#endif
    void *h=open("/usr/lib/libObj.so",6);if(!h)return A7_FL_PREVIEW_LIBRARY;
    void *mh=0;
    uintptr_t f=(uintptr_t)symbol(h,"_ZN12TimerManager3addEP8timespecPFvP18timeCallBackRecordS1_PvES4_");
    if(f<=0x8641b3u)goto bad;
    uintptr_t obj=f-0x8641b3u;
    if(obj>UINT32_MAX-0x13288c0u||
       (uintptr_t)symbol(h,"timerManager")!=obj+0x13288bc||
       (uintptr_t)symbol(h,"_ZN12TimerManager6removeEP18timeCallBackRecord")!=obj+0x86420d)goto bad;
    for(unsigned i=0;i<sizeof a7_cycle_obj_offsets/sizeof a7_cycle_obj_offsets[0];i++) {
        uintptr_t address=obj+a7_cycle_obj_offsets[i];
        if(readable(opaque,address,16)!=1)goto bad;
        for(unsigned j=0;j<16;j++)if(*(const uint8_t*)(address+j)!=a7_cycle_obj_pins[i][j])goto bad;
    }
    if(readable(opaque,obj+0x13288bc,4)!=1)goto bad;
    void *manager=*(void**)(obj+0x13288bc);
    if(!manager||readable(opaque,(uintptr_t)manager,40)!=1||
       ((int*)manager)[9]!=process_id())goto bad;
#ifdef A7_FL_PREVIEW_CYCLE_TEST
    state.n=(struct native_api){0,0,0,0,0,0,0,(void*)(obj+0x8641b3),(void*)(obj+0x86420d)};
    extern void cycle_test_bind(struct native_api *);
    cycle_test_bind(&state.n);
#else
    if(!pin_ok(obj+A7_CD_OBJ_GET_OFF,pin_obj_get_if,readable,opaque))goto bad;
    mh=open("/usr/lib/libMWF.so",6);
    if(!mh)mh=open("libMWF.so",6);
    if(!mh)goto bad;
    void *msg_c1=symbol(mh,"_ZN3MWF6ObjMsgC1Ejj");
    void *msg_d1=symbol(mh,"_ZN3MWF6ObjMsgD1Ev");
    void *add_p=symbol(mh,"_ZN3MWF6ObjMsg8AddParamEjPKNS_5ParamE");
    void *prm_c1=symbol(mh,"_ZN3MWF17ParamStd_TemplateIiLNS_5Param4TypeE7EEC1Ei");
    void *prm_d1=symbol(mh,"_ZN3MWF17ParamStd_TemplateIiLNS_5Param4TypeE7EED1Ev");
    void *issue=symbol(mh,"_ZN3MWF5ObjIf17IssueCommandAsyncEPvPNS_6ObjMsgE");
    if(!msg_c1||!msg_d1||!add_p||!prm_c1||!prm_d1||!issue)goto bad;
    if(!pin_ok((uintptr_t)msg_c1&~(uintptr_t)1u,pin_mwf_msg_c1,readable,opaque)||
       !pin_ok((uintptr_t)msg_d1&~(uintptr_t)1u,pin_mwf_msg_d1,readable,opaque)||
       !pin_ok((uintptr_t)add_p&~(uintptr_t)1u,pin_mwf_add_param,readable,opaque)||
       !pin_ok((uintptr_t)prm_c1&~(uintptr_t)1u,pin_mwf_param_c1,readable,opaque)||
       !pin_ok((uintptr_t)prm_d1&~(uintptr_t)1u,pin_mwf_param_d1,readable,opaque)||
       !pin_ok((uintptr_t)issue&~(uintptr_t)1u,pin_mwf_issue_async,readable,opaque))goto bad;
    state.n=(struct native_api){
        (void *)(obj+A7_CD_OBJ_GET_OFF+1u),
        (void (*)(void *,unsigned,unsigned))msg_c1,
        (void (*)(void *))msg_d1,
        (int (*)(void *,unsigned,const void *))add_p,
        (void (*)(void *,int))prm_c1,
        (void (*)(void *))prm_d1,
        (int (*)(void *,void *))issue,
        (void *)(obj+0x8641b3),
        (void *)(obj+0x86420d)
    };
#endif
#ifdef A7_FL_GFX_DIAL_NATIVE
    /* Stay on the already-loaded view and the same timer as Fn preview.
     * An unavailable optional reader must not disable the working preview. */
    dial_view=open("/usr/lib/viewUnified2.so",6);
    if(!dial_view)dial_view=open("viewUnified2.so",6);
    dial_lookup=symbol;
#endif
    state.base=base;state.obj=obj;state.timer=manager;state.handle=h;state.mwf_handle=mh;return 0;
bad:
    if(mh)close(mh);
    close(h);return A7_FL_PREVIEW_LIBRARY;
}
#ifdef A7_FL_GFX_DIAL_NATIVE
static int dial_clock_now(int clock_id,struct stamp *t) {
#ifdef A7_FL_PREVIEW_CYCLE_TEST
    (void)clock_id;
    extern int cycle_test_clock(struct stamp *);
    return cycle_test_clock(t);
#else
    register long nr __asm__("r7")=263,r0 __asm__("r0")=clock_id,r1 __asm__("r1")=(long)t;
    __asm__ volatile("svc #0":"+r"(r0):"r"(nr),"r"(r1):"memory","cc");
    return (int)r0;
#endif
}
static uintptr_t dial_thread_id(void) {
#ifdef A7_FL_PREVIEW_CYCLE_TEST
    return 1;
#else
    register long nr __asm__("r7")=224,r0 __asm__("r0");
    __asm__ volatile("svc #0":"=r"(r0):"r"(nr):"memory","cc");
    return (uintptr_t)r0;
#endif
}
void a7_dial_native_begin(uintptr_t base,int (*readable)(void *,uintptr_t,unsigned),void *opaque) {
    struct a7_dial_reader reader;
    a7_dial_diag_mark(1u << 0);
    if(!base || !readable) return;
    if(prepare(base,readable,opaque)) {
        (void)a7_dial_start(0,0,0);
        return;
    }
    a7_dial_diag_mark(1u << 1);
    a7_dial_diag_mark(1u << 2);
    if(dial_view) a7_dial_diag_mark(1u << 3);
    if(!a7_dial_bind(&reader,state.handle,dial_view,dial_lookup)) {
        (void)a7_dial_start(0,0,0);
        return;
    }
    a7_dial_diag_mark(1u << 4);
    struct a7_dial_clock clock={state.timer,state.n.timer_add,state.n.timer_remove,
        dial_clock_now,dial_thread_id};
    if(a7_dial_start(&reader,&clock,A7_DIAL_LOCAL_PROFILE)) a7_dial_diag_mark(1u << 5);
}
#endif
int a7_fl_preview_request(uintptr_t base,const struct a7_fl_api *api,
                         int (*readable)(void *,uintptr_t,unsigned),void *opaque) {
    if(__atomic_exchange_n(&state.lock,1,__ATOMIC_ACQUIRE))return A7_FL_PREVIEW_CHANGED;
    report.attempts++;
    if(!base||base>UINT32_MAX-0x1617dcu||!api||!api->size||!api->read||!readable)
        return finish(A7_FL_PREVIEW_ARGUMENT);
    if(cycle.pending){
        if(base!=state.base||api->read!=state.backup.read||api->size!=state.backup.size)return finish(A7_FL_PREVIEW_CHANGED);
        cycle.coalesced++;if(cycle.pending==3)state.repeat=1;return finish(1);
    }
    int values[4],rc=active(api,values);if(rc)return finish(rc);
    rc=prepare(base,readable,opaque);if(rc)return finish(rc);
    struct stamp when;if(!deadline(&when))return finish(A7_FL_PREVIEW_TIMER);
    for(unsigned i=0;i<4;i++)state.original[i]=report.active[i]=values[i];
    state.backup=*api;state.readable=readable;state.opaque=opaque;
    state.expired=0;cycle.pending=1;
    /* Avoid lock inversion with the native timer dispatcher. */
    __atomic_store_n(&state.lock,0,__ATOMIC_RELEASE);
    void *record=state.n.timer_add(state.timer,&when,restore,&state);
    while(__atomic_exchange_n(&state.lock,1,__ATOMIC_ACQUIRE)){}
    if(!record||state.expired){cycle.pending=0;return finish(A7_FL_PREVIEW_TIMER);}
    state.record=record;
    cycle.pending=2;cycle.restore_result=0;
    cycle.temporary_style=1;
    rc=send_color_depth(1);
    if(rc){
        cycle.pending=0;cycle.temporary_style=0;state.record=0;
        __atomic_store_n(&state.lock,0,__ATOMIC_RELEASE);
        state.n.timer_remove(state.timer,record);
        while(__atomic_exchange_n(&state.lock,1,__ATOMIC_ACQUIRE)){}
        return finish(rc);
    }
    report.issued++;return finish(1);
}
