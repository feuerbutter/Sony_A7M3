/* No constructor and no raw flash writes. The loader must invoke install at a
 * verified native lifecycle seam. All Sony/calibration bytes are private inputs. */
#include "a7-fl-module.h"
#include "a7-fl-runtime-control.h"
#include "a7-fl-runtime-recovery.h"
#include "a7-fl-color.h"
#ifdef A7_FL_DUAL_LOOK
#include "a7-fl-cinema.h"
#ifdef A7_FL_LEICA_LOOK
#include "a7-fl-leica.h"
#endif
#ifdef A7_FL_SIX_LOOKS
#include "a7-fl-classic-looks.h"
#endif
#ifdef A7_FL_FUJI_GFX9
#include "a7-fl-fuji-models.h"
#ifdef A7_FL_CS_HOOK
#include "a7-fl-cs-hook.h"
#ifdef A7_FL_GFX_DIAL_NATIVE
#include "a7-fl-dial-source.h"
#endif
#endif
#endif
#endif
#include "native_adjust.h"
#ifdef A7_FL_CAPTURE_GRAIN_BACKEND
#include "a7-fl-grain-backend.h"
#endif
#include "a7-fl-module-data.h"
#ifdef A7_FL_CUSTOM_LOOKS
#include "a7-fl-custom-session.h"
#ifndef A7_FL_CUSTOM_TITLE_FIRST
#error Custom names require verified placeholder resources
#endif
extern void a7_custom_posix_io(struct a7_custom_io*);
static struct a7_custom_session custom;
static a7_menu_attachment custom_imports[A7_FL_MODULE_PARENTS];
#ifndef A7_FL_HIDE_MENU_ENTRY
static a7_menu_node *custom_pointers[A7_FL_MODULE_PARENTS][66];
static int custom_mode(void);
#endif
static unsigned custom_attached;
#endif
#ifdef A7_FL_FILM_CONTROLS
#if !defined(A7_FL_CAPTURE_CONTROLS) || !defined(A7_FL_LEICA_LOOK) || !defined(A7_FL_LOOK_BANKS) || !defined(A7_FL_SAVE_DIALOG)
#error Film curve needs the complete FL3 resident configuration
#endif
#include "a7-fl-fivepoint-preview.h"
#include "a7-fl-worklog.h"
#endif
#ifdef A7_FL_PREVIEW_REFRESH
#include "a7-fl-preview.h"
#ifdef A7_FL_CS_HOOK
#include "a7-fl-preview-cycle.h"
#endif
#endif
#ifdef A7_FL_SAVE_DIALOG
#include "a7-fl-dialog.h"
#endif
#ifdef A7_FL_SD_IMPORT
#include "a7-fl-sd-recipe.h"
#include "a7-fl-sd-files.h"
#ifndef A7_FL_SD_IMPORT_TITLE
#error Bind the import menu title to a verified locale resource
#endif
#define A7_FL_SD_IMPORT_ID 0x7012
#ifndef A7_FL_HIDE_MENU_ENTRY
static unsigned sd_generation,sd_selected,sd_length;
static struct a7_sd_api sd_api;
static struct a7_sd_list sd_files,sd_scratch;
static unsigned char sd_bytes[A7_SD_BYTES],sd_expected[A7_SD_BYTES];
static void *sd_handle;
#ifdef A7_FL_GFX_DIAL_OBSERVE
static int (*dial_seek)(void *,int64_t,int);
static unsigned (*dial_write)(const void *,unsigned,unsigned,void *);
#endif
#ifdef A7_FL_SD_TEST
void a7_fl_sd_test_api(const struct a7_sd_api *api){sd_api=*api;sd_handle=(void*)1;}
#ifdef A7_FL_GFX_DIAL_OBSERVE
void a7_fl_sd_test_writer(int (*seek)(void *,int64_t,int),
                          unsigned (*write)(const void *,unsigned,unsigned,void *)) {
    dial_seek = seek;
    dial_write = write;
}
#endif
#endif
#endif
#endif
#ifdef A7_FL_CAPTURE_LOOK
#include "a7-fl-capture.h"
static const uint8_t *const capture_stock[]={a7_pkg_original[1],a7_pkg_original[2]};
static const uint8_t *const capture_look[]={a7_pkg_capture1,a7_pkg_capture2};
#ifdef A7_FL_CAPTURE_CONTROLS
#include "a7-fl-capture-controls.h"
static struct a7_capture_controls capture_controls;
static A7FLColorParams capture_params(const struct a7_fl_preference *p) {
    A7FLColorParams result={p->parameters[0],p->parameters[1],p->parameters[2],p->parameters[3],p->parameters[4]};
    return result;
}
#endif
#endif
/* Compiler-emitted structure copies stay local to this freestanding DSO. */
__attribute__((visibility("hidden"))) void *memcpy(void *to,const void *from,size_t n) {
    unsigned char *d=to;const unsigned char *s=from;for(size_t i=0;i<n;i++)d[i]=s[i];return to;
}
__attribute__((visibility("hidden"))) void *memset(void *to,int value,size_t n) {
    unsigned char *d=to;for(size_t i=0;i<n;i++)d[i]=(unsigned char)value;return to;
}
static struct {
    uint32_t lock;
    struct a7_fl_platform platform;
    struct a7_fl_module_status status;
    struct a7_fl_context runtime;
    struct a7_fl_control control;
    struct a7_fl_store store;
    a7_menu_model model;
    a7_menu_attachment attachments[A7_FL_MODULE_PARENTS];
    a7_menu_node *pointers[A7_FL_MODULE_PARENTS][65];
    int parent_selected[A7_FL_MODULE_PARENTS];
    NativeAdjustTree trees[A7_FL_MODULE_PARENTS];
    unsigned attached,bound;
} module;
#ifdef A7_FL_FILM_CONTROLS
static struct a7_fl_worklog film_work;
#ifdef A7_FL_FUJI_GFX9
static uint8_t film_base[A7_FL_FUJI_MODELS][1280];
#else
static uint8_t film_base[A7_FL_FILM_BANKS][1280];
#endif
static unsigned film_saved;
static int film_equal(const uint8_t *a,const uint8_t *b){
    for(unsigned i=0;i<1280;i++)if(a[i]!=b[i])return 0;
    return 1;
}
static int film_generate(void *unused,const struct a7_fl_preference *p,unsigned t,uint8_t out[1280]){
    (void)unused;
    if(t>2||!a7_fl_preset_valid(p->enabled))return A7_FL_ARGUMENT;
    if(!p->enabled){memcpy(out,a7_pkg_original[t],1280);return 0;}
    A7FLColorParams color=capture_params(p);
    int points[5]={0};
    if(a7_fl_film_schema(p->schema)&&p->enabled>0)
        for(unsigned i=0;i<5;i++)points[i]=p->film[p->enabled-1][i+2];
#ifdef A7_FL_FUJI_GFX9
    unsigned model=(p->fuji_model>=7&&p->fuji_model<=A7_FL_FUJI_MODELS)?p->fuji_model:(unsigned)p->enabled;
    if(t)return a7_capture_generate_curve(&capture_controls,t-1,(int)model,&color,points,out);
    return a7_fl_fivepoint_preview(film_base[model-1],a7_pkg_expand,a7_pkg_compress,&color,points,out);
#else
    if(t)return a7_capture_generate_curve(&capture_controls,t-1,p->enabled,&color,points,out);
    return a7_fl_fivepoint_preview(film_base[p->enabled-1],a7_pkg_expand,a7_pkg_compress,&color,points,out);
#endif
}
static int film_read(void *unused,unsigned t,uint8_t out[1280]){
    (void)unused;
    const struct a7_fl_api *a=&module.platform.backup;
    if(t>3||a->size(A7_FL_PROPERTY+t)!=1280||a->attr(A7_FL_PROPERTY+t)!=8)return A7_FL_LAYOUT;
    return a->read(A7_FL_PROPERTY+t,out)==1280?0:A7_FL_READ;
}
static int film_write(void *unused,unsigned t,const uint8_t old[1280],const uint8_t next[1280]){
    uint8_t actual[1280];(void)unused;
    if(t>2||module.platform.identity(module.platform.opaque)!=1)return A7_FL_FOREIGN;
    if(film_read(0,t,actual)||!film_equal(actual,old))return A7_FL_FOREIGN;
    if(module.platform.backup.write(3,A7_FL_PROPERTY+t,next)!=1280)return A7_FL_WRITE;
    return film_read(0,t,actual)||!film_equal(actual,next)?A7_FL_VERIFY:0;
}
static struct a7_fl_curve_scratch film_scratch;
static const struct a7_fl_curve_io film_io={film_generate,film_read,film_write,0,&film_scratch};
static int film_crc(struct a7_fl_preference *p){
    uint8_t table[1280];
    if(!p->enabled) {
        A7FLColorParams color=capture_params(p);
        if(a7_fl_adjust_lut(a7_pkg_base,1280,a7_pkg_expand,a7_pkg_compress,&color,table,1280))return A7_FL_TABLE;
    } else if(film_generate(0,p,0,table))return A7_FL_TABLE;
    p->candidate_crc=a7_fl_crc(table,1280);return 0;
}
#ifdef A7_FL_CAPTURE_GRAIN_BACKEND
#ifdef A7_FL_CAPTURE_WET
static const struct a7_custom_catalog *wet_transition;
#endif
static int grain_sync(const struct a7_fl_preference *p){
#ifdef A7_FL_CAPTURE_VIGNETTE
    unsigned wire_mode=(unsigned)p->enabled;
#ifdef A7_FL_SIX_LOOKS
    /* Kernel only needs Off/On and the three strengths. Keep r16's wire format. */
    if(wire_mode>=A7_FL_EXTENDED_FIRST)wire_mode=A7_FL_PRESET_FL;
#endif
#ifdef A7_FL_CAPTURE_WET
    return a7_fl_wet_apply(wire_mode,p->enabled?(unsigned)p->film[p->enabled-1][0]:0,
        p->enabled?p->film[p->enabled-1][1]:0,p->enabled?p->vignette[p->enabled-1]:0,
        a7_custom_wet_value(wet_transition?wet_transition:&custom.working,(unsigned)p->enabled));
#else
    return a7_fl_vignette_apply(wire_mode,p->enabled?(unsigned)p->film[p->enabled-1][0]:0,
                               p->enabled?p->film[p->enabled-1][1]:0,p->enabled?p->vignette[p->enabled-1]:0);
#endif
#elif defined(A7_FL_CAPTURE_HALATION)
    return a7_fl_film_apply((unsigned)p->enabled,p->enabled?(unsigned)p->film[p->enabled-1][0]:0,
                           p->enabled?p->film[p->enabled-1][1]:0);
#else
    return a7_fl_grain_apply((unsigned)p->enabled,p->enabled?(unsigned)p->film[p->enabled-1][0]:0);
#endif
}
#endif
static int film_change(const struct a7_fl_preference *next){
#ifdef A7_FL_CAPTURE_GRAIN_BACKEND
    int grain_rc=grain_sync(next);
    if(grain_rc){
        if(grain_sync(&module.control.preference))module.status.fault=1;
        return grain_rc;
    }
#endif
    int rc=a7_fl_curve_transition(&film_work,&film_io,&module.control.preference,next);
    if(rc){
#ifdef A7_FL_CAPTURE_GRAIN_BACKEND
        (void)grain_sync(&module.control.preference);
#endif
        module.status.fault=1;return rc;
    }
    module.control.preference=*next;
    module.runtime.state=!!next->enabled;
    module.control.dirty=1;return 0;
}
#endif
#ifdef A7_FL_CUSTOM_LOOKS
static int custom_apply(void*unused,const struct a7_fl_preference*before,struct a7_fl_preference*next){
 (void)unused;(void)before;
 int rc=film_crc(next);return rc?rc:film_change(next);
}
#ifdef A7_FL_CAPTURE_WET
static int custom_apply_catalog(void*unused,const struct a7_fl_preference*before,struct a7_fl_preference*next,const struct a7_custom_catalog*c){
 wet_transition=c;
 int rc=custom_apply(unused,before,next);
 wet_transition=0;
 if(rc&&grain_sync(before))module.status.fault=1;
 return rc;
}
#endif
static int custom_start(void){
 struct a7_custom_io io;a7_custom_posix_io(&io);
 struct a7_custom_engine engine={custom_apply,0,0};
#ifdef A7_FL_CAPTURE_WET
 engine.apply_catalog=custom_apply_catalog;
#endif
 int rc=a7_custom_session_open(&custom,&io,&engine,&module.control.preference);
 if(rc<0)return rc;
#ifdef A7_FL_CAPTURE_WET
 if(a7_custom_wet_install(&custom))return A7_FL_CONTROL_PERSIST;
#endif
#ifdef A7_FL_FUJI_GFX9
 if(a7_custom_fuji_install(&custom))return A7_FL_CONTROL_PERSIST;
#endif
 module.control.committed=module.control.preference=custom.effective;
 module.control.dirty=0;return 0;
}
#ifndef A7_FL_HIDE_MENU_ENTRY
static int custom_mode(void){return custom.ready&&custom.working.active?(int)custom.working.active:module.control.preference.enabled;}
static const char *custom_name(uint32_t id){
 if(!custom.ready||id<A7_FL_CUSTOM_TITLE_FIRST)return 0;
 unsigned i=id-A7_FL_CUSTOM_TITLE_FIRST;
 return i<custom.working.count?custom.working.looks[i].name:0;
}
static int custom_refresh_nodes(void){
 for(unsigned j=0;j<module.platform.parent_count;j++)
  if(!native_adjust_custom_visible(&module.trees[j],custom.working.count,A7_FL_CUSTOM_TITLE_FIRST,custom.working.hidden_builtin))return -1;
 return 0;
}
#endif
#endif
static void snapshot(int error) {
    module.status.last_error=error;module.status.parents=module.attached;
    module.status.mode=module.runtime.state==A7_FL_ON?module.control.preference.enabled:module.runtime.state;module.status.dirty=module.control.dirty;
    module.status.generation=module.control.committed.generation;
    for(unsigned i=0;i<8;i++)module.status.parameters[i]=module.control.preference.parameters[i];
    if(module.control.fault)module.status.fault=1;
}
static int leave(int rc) {snapshot(rc);__atomic_store_n(&module.lock,0,__ATOMIC_RELEASE);return rc;}
static int enter(void) {return __atomic_exchange_n(&module.lock,1,__ATOMIC_ACQUIRE)==0;}
const struct a7_fl_module_status *a7_fl_status(void) {return &module.status;}
static int readable(uintptr_t p,unsigned n) {return module.platform.readable(module.platform.opaque,p,n)==1;}
static int refresh_preview(void) {
    snapshot(module.status.last_error);
#ifdef A7_FL_PREVIEW_REFRESH
    int rc=a7_fl_preview_request(module.platform.view_base,&module.platform.backup,
                                module.platform.readable,module.platform.opaque);
    return rc==1?0:rc;
#else
    return 0;
#endif
}
static int witnesses(enum a7_fl_platform_event event) {
    struct a7_fl_platform *p=&module.platform;
    return p->identity(p->opaque)==1 && p->event(p->opaque,event)==1;
}
#ifndef A7_FL_FILM_CONTROLS
static int capture_set(int mode) {
#ifdef A7_FL_CAPTURE_CONTROLS
    if(module.platform.identity(module.platform.opaque)!=1)return A7_FL_RECOVERY_IDENTITY;
    A7FLColorParams p=capture_params(&module.control.preference);
    return a7_capture_apply(&capture_controls,mode,&p);
#elif defined(A7_FL_CAPTURE_LOOK)
    if(module.platform.identity(module.platform.opaque)!=1)return A7_FL_RECOVERY_IDENTITY;
    return a7_fl_capture_set(&module.platform.backup,capture_stock,capture_look,mode);
#else
    (void)mode;return 0;
#endif
}
static int capture_check(int mode) {
#ifdef A7_FL_CAPTURE_CONTROLS
    A7FLColorParams p=capture_params(&module.control.preference);
    return a7_capture_verify(&capture_controls,mode,&p);
#elif defined(A7_FL_CAPTURE_LOOK)
    return a7_fl_capture_check(&module.platform.backup,capture_stock,capture_look,mode);
#else
    (void)mode;return 0;
#endif
}
#endif
static int commit_checked(void) {
#ifdef A7_FL_CUSTOM_LOOKS
 if(custom.ready&&(custom.working.active||custom.saved.active||custom.dirty)){
  if(a7_fl_curve_verify(&film_io,&module.control.preference))return A7_FL_VERIFY;
  if(a7_custom_session_save(&custom))return A7_FL_CONTROL_PERSIST;
  if(custom.working.active){module.control.committed=module.control.preference;module.control.dirty=0;return 0;}
 }
#endif
#ifdef A7_FL_CAPTURE_GRAIN_BACKEND
    int grain_rc=grain_sync(&module.control.preference);if(grain_rc)return grain_rc;
#endif
#ifdef A7_FL_FILM_CONTROLS
    int rc=a7_fl_curve_verify(&film_io,&module.control.preference);
    if(rc){module.status.fault=1;return rc;}
    if(!module.control.dirty)return 0;
    if(module.control.committed.generation>=0xfffffffeu)return A7_FL_CONTROL_GENERATION;
    struct a7_fl_preference next=module.control.preference;
    next.generation=film_saved?module.control.committed.generation+1:1;
    if(a7_fl_store_save(&module.store,&next))return A7_FL_CONTROL_PERSIST;
    film_saved=1;
    module.control.committed=module.control.preference=next;
    module.control.dirty=0;
#ifdef A7_FL_CUSTOM_LOOKS
    if(custom.ready)custom.builtin=custom.effective=next;
#endif
    return 0;
#else
    int rc=capture_check(module.control.preference.enabled);
    if(rc){module.status.fault=1;return rc;}
    return a7_fl_control_commit(&module.control);
#endif
}
#ifndef A7_FL_FILM_CONTROLS
static int reconcile_failed_color(int error) {
#ifdef A7_FL_CAPTURE_LOOK
    int mode=module.runtime.state;
    if((mode!=0 && mode!=1) || capture_set(mode?module.control.preference.enabled:0)) {
        module.status.fault=1;return A7_FL_RECOVERY;
    }
#endif
    return error;
}
#endif
int a7_fl_prepare(const struct a7_fl_platform *p) {
    if(!p||!p->view_base||!p->manager||!p->manager_vtable||!p->parent_vtable||!p->creative_style||
       !p->identity||!p->event||!p->readable||!p->backup.size||!p->backup.attr||!p->backup.read||!p->backup.write||
       !p->storage.read||!p->storage.replace||!p->parent_count||p->parent_count>A7_FL_MODULE_PARENTS)return A7_FL_MODULE_PLATFORM;
    if(!enter())return A7_FL_MODULE_BUSY;
    if(module.status.prepared||module.status.installed)return leave(A7_FL_MODULE_PLATFORM);
    module.platform=*p;module.status.prepared=1;return leave(0);
}
static int verify_parents(void) {
    struct a7_fl_platform *p=&module.platform;
    if(!readable((uintptr_t)p->manager,4)||*(uintptr_t **)p->manager!=p->manager_vtable||
       !readable((uintptr_t)(p->manager_vtable-2),(A7_MENU_MANAGER_WORDS+2)*4)||
       !readable((uintptr_t)(p->parent_vtable-2),268))return 0;
    for(unsigned j=0;j<p->parent_count;j++) {
        a7_menu_node *node=p->parents[j];
        if(!node||!readable((uintptr_t)node,sizeof *node)||node->vtable!=p->parent_vtable||node->count<1||node->count>64||
           !readable((uintptr_t)node->children,(unsigned)node->count*4))return 0;
        for(unsigned k=0;k<j;k++)if(node==p->parents[k])return 0;
        a7_menu_node *anchor=p->anchors[j]?p->anchors[j]:p->creative_style;
        unsigned hits=0;for(int i=0;i<node->count;i++)hits+=node->children[i]==anchor;
        if(hits!=1)return 0;
    }
    return 1;
}
int a7_fl_configure_menu(const struct a7_fl_platform *p) {
    if(!p)return A7_FL_MODULE_PLATFORM;
    if(!enter())return A7_FL_MODULE_BUSY;
    struct a7_fl_platform *old=&module.platform;
    if(!module.status.prepared||module.status.installed||module.status.fault||!p->view_manager||
       !p->creative_style||!p->parent_count||p->parent_count>A7_FL_MODULE_PARENTS ||
       p->view_base!=old->view_base||p->caution_base!=old->caution_base||p->manager!=old->manager||
       p->manager_vtable!=old->manager_vtable||p->parent_vtable!=old->parent_vtable||
       p->backup.size!=old->backup.size||p->backup.attr!=old->backup.attr||p->backup.read!=old->backup.read||p->backup.write!=old->backup.write||
       p->storage.read!=old->storage.read||p->storage.replace!=old->storage.replace||p->storage.opaque!=old->storage.opaque||
#ifdef A7_FL_FILM_CONTROLS
       p->film_storage.read!=old->film_storage.read||p->film_storage.replace!=old->film_storage.replace||
       p->film_storage.opaque!=old->film_storage.opaque||
#endif
       p->identity!=old->identity||p->event!=old->event||p->readable!=old->readable||p->opaque!=old->opaque)
        return leave(A7_FL_MODULE_PLATFORM);
    if(!witnesses(A7_FL_INSTALL_EVENT)||!readable((uintptr_t)p->view_manager,4))return leave(A7_FL_MODULE_WITNESS);
    struct a7_fl_platform before=*old;*old=*p;
    if(!verify_parents()){*old=before;return leave(A7_FL_MODULE_PARENT);}
    return leave(0);
}
#ifndef A7_FL_HIDE_MENU_ENTRY
static int accept_applied(void *unused,unsigned field,int value) {(void)unused;(void)field;(void)value;return 1;}
static void save_feedback(uint32_t title) {
    for(unsigned j=0;j<module.platform.parent_count;j++)
        (void)native_adjust_save_title(&module.trees[j],title);
}
#ifdef A7_FL_SAVE_DIALOG
static int owns_menu_root(const void *ptr) {
    const NativeAdjustNode *n=ptr;
    if(!n||!readable((uintptr_t)n,sizeof *n))return 0;
    for(unsigned j=0;j<module.platform.parent_count;j++) {
        NativeAdjustTree *t=&module.trees[j];
        if((n->vtable==t->node_vtable+2||n->vtable==t->clone_vtable+2)&&
           n->properties==&t->root_properties)return 1;
    }
    return 0;
}
#endif
static int synchronize(void) {
    for(unsigned j=0;j<module.platform.parent_count;j++) {
        if(!native_adjust_write(&module.trees[j],0x7000,
#ifdef A7_FL_CUSTOM_LOOKS
            custom_mode(),
#else
            module.control.preference.enabled,
#endif
            accept_applied,0))return 0;
        for(unsigned f=0;f<8;f++)
            if((A7_FL_EDITABLE_MASK&(1u<<f))&&
               !native_adjust_write(&module.trees[j],0x7001+(int)f,module.control.preference.parameters[f],accept_applied,0))return 0;
#ifdef A7_FL_FILM_CONTROLS
        for(unsigned f=8;f<NATIVE_ADJUST_FIELDS;f++)
            if(!native_adjust_write(&module.trees[j],native_adjust_field_id(f),
#ifdef A7_FL_CAPTURE_WET
                f==NATIVE_ADJUST_WET_FIELD?a7_custom_wet_value(&custom.working,(unsigned)module.control.preference.enabled):
#endif
                a7_fl_film_get(&module.control.preference,module.control.preference.enabled?module.control.preference.enabled-1:0,native_adjust_film_index(f)),accept_applied,0))return 0;
#endif
    }
    return 1;
}
#else
static int synchronize(void) { return 1; }
static void save_feedback(uint32_t title) { (void)title; }
#endif
#if defined(A7_FL_FUJI_GFX9) && defined(A7_FL_CS_HOOK)
static int cs_str_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
#ifdef A7_FL_CUSTOM_LOOKS
static uint32_t cs_find_extra_slot(unsigned model) {
    if (!custom.ready || model < 7u || model > A7_FL_FUJI_MODELS) return 0;
    const char *want_id = a7_fuji_extra_seed[model - 7u].id;
    for (unsigned i = 0; i < custom.working.count; i++) {
        if (custom.working.looks[i].base == (uint8_t)model &&
            cs_str_eq(custom.working.looks[i].id, want_id)) {
            return custom.working.looks[i].slot;
        }
    }
    return 0;
}
#endif
static int cs_current_slot(void) {
    if (!module.status.runtime_ready || module.status.fault) return 0;
#ifdef A7_FL_CUSTOM_LOOKS
    if (custom.ready && custom.working.active) {
        for (unsigned i = 0; i < custom.working.count; i++) {
            if (custom.working.looks[i].slot == custom.working.active) {
                uint8_t base = custom.working.looks[i].base;
                return (base >= 1u && base <= A7_FL_FUJI_MODELS) ? (int)base : 0;
            }
        }
        return 0;
    }
#endif
    if (module.control.preference.enabled <= 0) return 0;
    if (module.control.preference.fuji_model >= 7u &&
        module.control.preference.fuji_model <= A7_FL_FUJI_MODELS) {
        return (int)module.control.preference.fuji_model;
    }
    return module.control.preference.enabled;
}
static unsigned cs_isp_state(void) {
    unsigned flags = 0;
#if defined(A7_FL_GFX_DIAL) && defined(A7_FL_CUSTOM_LOOKS)
    if (custom.ready && custom.working.active &&
        custom.working.active != cs_find_extra_slot((unsigned)cs_current_slot()))
        flags |= A7_CS_IMPORTED_LOOK;
#endif
#ifdef A7_FL_PREVIEW_REFRESH
    const struct a7_fl_preview_cycle_report *cr = a7_fl_preview_cycle_status();
    if (cr && cr->pending) flags |= A7_CS_ISP_PENDING;
#endif
    const struct a7_fl_api *a = &module.platform.backup;
    static const uint32_t ids[4] = {0x1070175u, 0x1070178u, 0x1070187u, 0x107018au};
    uint8_t v[4];
    for (unsigned i = 0; i < 4; i++) {
        if (a->size(ids[i]) != 1 || a->read(ids[i], &v[i]) != 1) return flags;
    }
    uint8_t box = 0;
    int box_ok = (a->size(0x1070762u) == 1 && a->read(0x1070762u, &box) == 1);
    if (v[0] == 1u && box_ok && box == 0u) flags |= A7_CS_ISP_STYLE_STD;
    if (v[1] == 0u && v[2] == 0u && v[3] == 0u) flags |= A7_CS_ISP_NEUTRAL;
    return flags;
}
#ifdef A7_FL_GFX_DIAL
static int cs_change_slot(int slot, int from_dial) {
#else
static int cs_switch_slot(int slot) {
#endif
    if (slot < 0 || slot > (int)A7_FL_FUJI_MODELS) return A7_FL_CONTROL_ARGUMENT;
    if (!enter()) return A7_FL_MODULE_BUSY;
    if (!module.status.runtime_ready || module.status.fault ||
        module.platform.identity(module.platform.opaque) != 1) {
        return leave(A7_FL_MODULE_EVENT);
    }
#ifdef A7_FL_GFX_DIAL
    if (from_dial) {
        /* Avoid committing an unfinished menu edit. Do not require module.status.installed
         * so the exposure dial works immediately from cold boot and when Creative Look is hidden. */
        if (module.control.dirty)
            return leave(A7_FL_MODULE_EVENT);
#ifdef A7_FL_CUSTOM_LOOKS
        if (!custom.ready || custom.fault || custom.dirty ||
            (slot >= 1 && slot <= 6 && (custom.working.hidden_builtin & (1u << (slot - 1)))) ||
            (slot >= 7 && !cs_find_extra_slot((unsigned)slot)))
            return leave(A7_FL_MODULE_EVENT);
#endif
    }
#endif
    int rc = 0;
#ifdef A7_FL_CUSTOM_LOOKS
    if (slot >= 7 && custom.ready) {
        uint32_t target = cs_find_extra_slot((unsigned)slot);
        if (target) {
            if (custom.working.active == target && !custom.dirty && !module.control.dirty) {
                return leave(0);
            }
            if (!custom.working.active) {
                custom.builtin = module.control.committed;
            }
            rc = a7_custom_session_select(&custom, target);
            if (!rc) {
                module.control.dirty = module.control.dirty || custom.dirty;
                rc = commit_checked();
            }
            if (!rc && module.attached) {
                if (!synchronize()) { module.status.fault = 1; rc = A7_FL_MODULE_NODES; }
                else save_feedback(0x0204ef85);
            }
            return leave(rc);
        }
    }
    if (custom.ready && custom.working.active) {
        rc = a7_custom_session_select(&custom, 0);
        if (rc) return leave(rc);
        module.control.dirty = 1;
    }
#endif
    int want_enabled = slot >= 7 ? 1 : slot;
    uint8_t want_model = slot >= 7 ? (uint8_t)slot : 0u;
    if (module.control.preference.enabled == want_enabled &&
        module.control.preference.fuji_model == want_model &&
        !module.control.dirty
#ifdef A7_FL_CUSTOM_LOOKS
        && (!custom.ready || !custom.dirty)
#endif
       ) {
        return leave(0);
    }
    struct a7_fl_preference next = module.control.preference;
    if (next.enabled != want_enabled || next.fuji_model != want_model) {
        a7_fl_preference_switch(&next, want_enabled);
        next.fuji_model = want_model;
        rc = film_crc(&next);
        if (!rc) rc = film_change(&next);
    }
    if (!rc) rc = commit_checked();
    if (!rc && module.attached) {
        if (!synchronize()) { module.status.fault = 1; rc = A7_FL_MODULE_NODES; }
        else save_feedback(0x0204ef85);
    }
    return leave(rc);
}
#ifdef A7_FL_GFX_DIAL
static int cs_switch_slot(int slot) { return cs_change_slot(slot, 0); }
static int cs_switch_from_dial(int slot) { return cs_change_slot(slot, 1); }
int a7_fl_dial_input(const struct a7_fl_dial_sample *sample) {
    return a7_fl_cs_dial_dispatch(sample, cs_switch_from_dial);
}
#endif
#endif
#ifndef A7_FL_HIDE_MENU_ENTRY
static int model_read(void *unused,int id,int *value) {
    (void)unused;if(!module.status.installed||module.status.fault||!value)return 0;
    if(id==0x7000)return native_adjust_encode(&module.trees[0],id,
#ifdef A7_FL_CUSTOM_LOOKS
      custom_mode(),
#else
      module.control.preference.enabled,
#endif
      value);
    unsigned f=native_adjust_field_index(id);
#ifdef A7_FL_CAPTURE_WET
    if(f==NATIVE_ADJUST_WET_FIELD)return native_adjust_encode(&module.trees[0],id,a7_custom_wet_value(&custom.working,(unsigned)module.control.preference.enabled),value);
#endif
#ifdef A7_FL_FILM_CONTROLS
    if(f>=8&&f<NATIVE_ADJUST_FIELDS)
        return native_adjust_encode(&module.trees[0],id,a7_fl_film_get(&module.control.preference,module.control.preference.enabled?module.control.preference.enabled-1:0,native_adjust_film_index(f)),value);
#endif
    if(f>=8)return 0;
    /* Native SettingMenu reserves -1 as a missing-value sentinel. The UI uses
     * nonnegative selection enums; signed values belong only to our backend. */
    return native_adjust_encode(&module.trees[0],id,module.control.preference.parameters[f],value);
}
static int model_write(void *unused,int id,int value) {
    (void)unused;if(!enter())return 0;
    if(!module.status.installed||module.status.fault) {leave(A7_FL_MODULE_PLATFORM);return 0;}
    int decoded;
    if(!native_adjust_decode(&module.trees[0],id,value,&decoded)) {leave(A7_FL_CONTROL_ARGUMENT);return 0;}
#ifdef A7_FL_CUSTOM_LOOKS
#ifdef A7_FL_CAPTURE_WET
    if(native_adjust_field_index(id)==NATIVE_ADJUST_WET_FIELD){
        if(!custom.ready||!module.control.preference.enabled)return leave(A7_FL_CONTROL_UNSUPPORTED)==0;
        if(!custom.working.active)custom.builtin=module.control.preference;
        custom.effective=module.control.preference;
        if(a7_custom_wet_edit(&custom,(unsigned)module.control.preference.enabled,decoded))return leave(A7_FL_MODULE_EVENT)==0;
        module.control.dirty=module.control.dirty||custom.dirty;
        if(!synchronize())return leave(A7_FL_MODULE_NODES)==0;
        save_feedback(0x0204eaab);return leave(0)==0;
    }
#endif
    if(custom.ready&&((decoded>=7&&id==0x7000) || custom.working.active)){
        unsigned field=native_adjust_field_index(id);int rc;
        if(id==0x7000){
            if(!custom.working.active)custom.builtin=module.control.preference;
            rc=a7_custom_session_select(&custom,decoded>=7?(unsigned)decoded:0);
        }else{
            unsigned index=field<8?field:8+native_adjust_film_index(field);
            rc=a7_custom_session_edit(&custom,index,decoded);
        }
        if(rc)return leave(A7_FL_MODULE_EVENT)==0;
        module.control.dirty=custom.dirty;
        if(id!=0x7000||decoded>=7){
            if(!synchronize())return leave(A7_FL_MODULE_NODES)==0;
            save_feedback(0x0204eaab);return leave(refresh_preview())==0;
        }
    }
#endif
    int old_mode=module.control.preference.enabled;
    uint32_t old_crc=module.control.preference.candidate_crc;
#ifdef A7_FL_FILM_CONTROLS
    unsigned f=native_adjust_field_index(id);
    struct a7_fl_preference next=module.control.preference;
    if(id==0x7000){
        if(next.enabled==decoded){
#ifdef A7_FL_CUSTOM_LOOKS
            if(custom.ready&&custom.dirty){
                if(!synchronize())return leave(A7_FL_MODULE_NODES)==0;
                save_feedback(0x0204eaab);return leave(refresh_preview())==0;
            }
#endif
            leave(0);return 1;
        }
        a7_fl_preference_switch(&next,decoded);
    } else if(f<8&&(A7_FL_EDITABLE_MASK&(1u<<f))){
        if(next.parameters[f]==decoded){leave(0);return 1;}
        next.parameters[f]=decoded;
    } else if(f>=8&&f<NATIVE_ADJUST_FIELDS&&next.enabled>0){
        if(a7_fl_film_get(&next,next.enabled-1,native_adjust_film_index(f))==decoded){leave(0);return 1;}
        a7_fl_film_set(&next,next.enabled-1,native_adjust_film_index(f),decoded);
    } else {leave(A7_FL_CONTROL_UNSUPPORTED);return 0;}
    int rc=film_crc(&next);
    if(!rc)rc=film_change(&next);
    if(rc){leave(rc);return 0;}
#else
#ifdef A7_FL_CAPTURE_CONTROLS
    if(id>=0x7000&&id<=0x7005) {
        int rc=capture_check(module.control.preference.enabled);
        struct a7_fl_preference next=module.control.preference;
        if(id==0x7000)a7_fl_preference_switch(&next,decoded);else next.parameters[id-0x7001]=decoded;
        A7FLColorParams p=capture_params(&next);
        if(!rc&&module.platform.identity(module.platform.opaque)!=1)rc=A7_FL_RECOVERY_IDENTITY;
        if(!rc)rc=a7_capture_apply(&capture_controls,next.enabled,&p);
        if(rc){module.status.fault=1;leave(rc);return 0;}
    }
#else
    if(id==0x7000) {
        int rc=capture_check(module.control.preference.enabled);
        if(!rc && decoded!=module.control.preference.enabled)rc=capture_set(decoded);
        if(rc){module.status.fault=1;leave(rc);return 0;}
    }
#endif
    int accepted=native_adjust_write(&module.trees[0],id,decoded,a7_fl_control_preview,&module.control);
    if(!accepted) {leave(reconcile_failed_color(module.control.last_error));return 0;}
#endif
    if(!synchronize()) {module.status.fault=1;leave(A7_FL_MODULE_NODES);return 0;}
    if(module.control.dirty)save_feedback(0x0204eaab); /* Save */
    int refresh=old_mode!=module.control.preference.enabled ||
        (module.control.preference.enabled&&old_crc!=module.control.preference.candidate_crc);
    /* LUT writes were accepted already. A rejected refresh must not pretend the
     * scalar was rolled back. Expose the error and retry on explicit Save. */
    leave(refresh?refresh_preview():0);return 1;
}
static int save_commit(void) {
    if(!enter())return A7_FL_MODULE_BUSY;
    if(!module.status.installed||module.status.fault||module.platform.identity(module.platform.opaque)!=1) {
        return leave(A7_FL_MODULE_EVENT);
    }
    /* This callback is bound only to the native execProc slot for our explicit
     * Save node. It is never reached by scalar preview setters. External confirm
     * remains separately witness-gated and may be disabled by the bootstrap. */
    int rc=commit_checked();
    if(!rc)rc=refresh_preview();
    /* Async dialog commits also repopulate the cached native menu labels.
     * Only a successful durable commit may show Complete; edits restore Save. */
    save_feedback(rc?0x0204ef87:0x0204ef85); /* Not Complete / Complete */
    return leave(rc);
}
#ifdef A7_FL_SD_IMPORT
static int sd_different(const unsigned char *a,const unsigned char *b,unsigned n){
 while(n--){if(*a++!=*b++)return 1;}
 return 0;
}
static int sd_bind(void){
 if(sd_handle)return 0;
 void *(*open)(const char*,int)=(void*)(module.platform.view_base+0x15d958);
 void *(*symbol)(void*,const char*)=(void*)(module.platform.view_base+0x15c8dc);
 void *h=open("/usr/lib/libInfraFsys.so",6);if(!h)return -1;
 sd_api.first=(void*)symbol(h,"Fsys_FindFirst");
 sd_api.next=(void*)symbol(h,"Fsys_FindNext");
 sd_api.open=(void*)symbol(h,"pf2_fopen");
 sd_api.read=(void*)symbol(h,"pf2_fread");
 sd_api.close=(void*)symbol(h,"pf2_fclose");
 sd_api.eof=(void*)symbol(h,"pf2_feof");
 sd_api.error=(void*)symbol(h,"pf2_ferror");
 sd_api.drive_info=(void*)symbol(h,"GetDriveInfoFromFindInfo");
 sd_api.mounted=(void*)symbol(h,"Fsys_GetMountDrives");
#ifdef A7_FL_GFX_DIAL_OBSERVE
 dial_seek=symbol(h,"pf2_fseek");
 dial_write=symbol(h,"pf2_fwrite");
#endif
 if(!sd_api.first||!sd_api.next||!sd_api.open||!sd_api.read||!sd_api.close||
    !sd_api.eof||!sd_api.error||!sd_api.drive_info||!sd_api.mounted){
  ((int(*)(void*))(module.platform.view_base+0x15bf38))(h);return -1;
 }
 sd_handle=h;return 0;
}
static int read_sd_candidate(struct a7_fl_preference *next,unsigned *size) {
 if(sd_selected>=sd_files.count ||
    a7_sd_read_file(&sd_api,sd_files.paths[sd_selected],sd_files.internal[sd_selected],
                    sd_bytes,size))return -1;
#ifdef A7_FL_CUSTOM_LOOKS
 struct a7_custom_look item;(void)next;
 return a7_custom_parse(sd_bytes,*size,&item);
#else
 int changed=a7_fl_sd_recipe_apply(sd_bytes,*size,&module.control.preference,next);
 if(changed>=0&&film_crc(next))return -1;
 return changed;
#endif
}
static const char *sd_filename(unsigned index){
 return index<sd_files.count?sd_files.paths[index]:0;
}
static int sd_can_import(void) {
    return module.status.installed && !module.status.fault && !module.control.dirty &&
        module.platform.identity(module.platform.opaque)==1;
}
static int sd_confirm(void) {
    if(!enter())return A7_FL_MODULE_BUSY;
    struct a7_fl_preference next;unsigned size=0;
    if(!sd_can_import() || module.control.committed.generation!=sd_generation ||
       read_sd_candidate(&next,&size)<0 || size!=sd_length ||
       sd_different(sd_bytes,sd_expected,size))
        return leave(A7_FL_MODULE_EVENT);
#ifdef A7_FL_CUSTOM_LOOKS
    int rc=a7_custom_session_import(&custom,sd_bytes,size);
    if(!rc)rc=custom_refresh_nodes();
    if(rc)module.status.fault=custom.fault;
#else
    int rc=film_change(&next);
    if(!rc && !synchronize())rc=A7_FL_MODULE_NODES;
    if(!rc)rc=commit_checked();
#endif
    save_feedback(rc?0x0204ef87:0x0204ef85);
    return leave(rc);
}
static int sd_select(unsigned index){
 if(!enter())return A7_FL_MODULE_BUSY;
 if(!sd_can_import()||index>=sd_files.count)return leave(A7_FL_MODULE_EVENT);
 sd_selected=index;struct a7_fl_preference next;unsigned size=0;
 if(read_sd_candidate(&next,&size)<0)return leave(A7_FL_MODULE_EVENT);
 memcpy(sd_expected,sd_bytes,size);sd_length=size;
 sd_generation=module.control.committed.generation;
 return leave(0);
}
static int sd_action(void *unused,int id) {
 (void)unused;
 if(id!=A7_FL_SD_IMPORT_ID||!enter())return 0;
 if(!sd_can_import()||sd_bind())return leave(A7_FL_MODULE_EVENT)==0;
#ifdef A7_FL_GFX_DIAL_OBSERVE
 int exported=a7_dial_export(&sd_api,dial_seek,dial_write);
 if(exported){
  save_feedback(exported>0?0x0204ef85:0x0204ef87);
  return leave(exported>0?0:A7_FL_MODULE_EVENT)==0;
 }
#endif
 sd_files.count=0;uint32_t mounted=sd_api.mounted();
 for(unsigned drive=0;drive<26;drive++)if(mounted&(1u<<drive)){
  if(a7_sd_list_files(&sd_api,(char)('A'+drive),&sd_scratch))
   return leave(A7_FL_MODULE_EVENT)==0;
  for(unsigned n=0;n<sd_scratch.count;n++){
   if(sd_files.count>=A7_SD_FILES)return leave(A7_FL_MODULE_EVENT)==0;
   unsigned k=sd_files.count++;
   memcpy(sd_files.paths[k],sd_scratch.paths[n],sizeof sd_files.paths[k]);
   sd_files.internal[k]=sd_scratch.internal[n];
  }
 }
 if(!sd_files.count)return leave(A7_FL_MODULE_EVENT)==0;
 return leave(a7_fl_dialog_files(module.platform.view_base,module.platform.view_manager,
              sd_files.count,sd_filename,sd_select,sd_confirm))==0;
}
#endif
#ifdef A7_FL_CUSTOM_LOOKS
static unsigned delete_slot;
static int delete_confirm(void){
 if(!enter())return A7_FL_MODULE_BUSY;
 if(!custom.ready||custom_mode()!=(int)delete_slot||module.status.fault)return leave(A7_FL_MODULE_EVENT);
 int rc=delete_slot<7?a7_custom_session_delete_builtin(&custom,delete_slot):a7_custom_session_delete(&custom,delete_slot);
 if(!rc){
  module.control.preference=module.control.committed=custom.effective;module.control.dirty=0;
  rc=custom_refresh_nodes();
  if(!rc&&!synchronize())rc=A7_FL_MODULE_NODES;
  if(!rc)rc=refresh_preview();
 }
 if(rc&&custom.fault)module.status.fault=1;
 return leave(rc);
}
static int delete_action(void*unused,int id){
 (void)unused;if(id!=0x7013||!enter())return 0;
 if(!custom.ready||custom_mode()<=0||module.status.fault)return leave(A7_FL_MODULE_EVENT)==0;
 delete_slot=(unsigned)custom_mode();
 if(delete_slot<7){
#ifdef A7_FL_FUJI_GFX9
  custom.effective=module.control.preference;
  return leave(a7_fl_dialog_delete(module.platform.view_base,module.platform.view_manager,a7_fuji_builtin_names[delete_slot-1],delete_confirm))==0;
#else
  static const char*names[]={"FL","FL2","FL3","FL4","FL5","FL6"};
  custom.effective=module.control.preference;
  return leave(a7_fl_dialog_delete(module.platform.view_base,module.platform.view_manager,names[delete_slot-1],delete_confirm))==0;
#endif
 }
 unsigned index=delete_slot-7;
 if(index>=custom.working.count)return leave(A7_FL_MODULE_EVENT)==0;
 return leave(a7_fl_dialog_delete(module.platform.view_base,module.platform.view_manager,
    custom.working.looks[index].name,delete_confirm))==0;
}
#endif
static int model_action(void *unused,int id) {
    (void)unused;if(id!=0x7009)return 0;
#ifdef A7_FL_SAVE_DIALOG
    if(!enter())return 0;
    if(!module.status.installed||module.status.fault||module.platform.identity(module.platform.opaque)!=1) {
        leave(A7_FL_MODULE_EVENT);return 0;
    }
    int rc=a7_fl_dialog_open(module.platform.view_base,module.platform.view_manager,save_commit);
    return leave(rc)==0;
#else
    return save_commit()==0;
#endif
}
#endif
static int rollback(void) {
    int error=0;
#ifdef A7_FL_GFX_DIAL_NATIVE
    a7_dial_stop();
#endif
#if defined(A7_FL_FUJI_GFX9) && defined(A7_FL_CS_HOOK)
    (void)a7_fl_cs_hook_detach();
#endif
#ifdef A7_FL_CUSTOM_LOOKS
    while(custom_attached){if(a7_menu_detach(&custom_imports[custom_attached-1])<0)return -1;custom_attached--;}
#endif
    while(module.attached) {
        unsigned j=module.attached-1;a7_menu_node *parent=module.attachments[j].parent;
        if(a7_menu_detach(&module.attachments[module.attached-1])<0) {error=1;break;}
        module.attached--;
        /* Insertion initialization shifted stock sibling indices. Once exact
         * detach succeeds, native re-init restores the original ordering too.
         * A clone-changed child array fails detach above: keep all storage alive
         * and require restart/reconciliation rather than freeing guessed owners. */
        typedef int (*Init)(a7_menu_node *,a7_menu_node **,int,int);
        if(parent->depth>0 && !((Init)parent->vtable[0xf8/4])(parent,0,0,parent->depth))error=1;
        parent->selected=module.parent_selected[j];module.trees[j].root.parent=0;
    }
    if(!module.attached && module.bound) {
        if(a7_menu_unbind_model(&module.model)<0)error=1;else module.bound=0;
    }
#ifdef A7_FL_FILM_CONTROLS
    if(module.status.runtime_ready){
        struct a7_fl_preference off=module.control.preference;
        a7_fl_preference_switch(&off,0);
        if(film_crc(&off)||film_change(&off))error=1;
    }
#else
    if(module.runtime.initialized && a7_fl_set(&module.runtime,0))error=1;
    if(module.runtime.initialized && capture_set(0))error=1;
#endif
    module.status.installed=0;
    if(error)module.status.fault=1;
    return error?A7_FL_MODULE_ROLLBACK:0;
}
static int initialize_color(void) {
    if(module.status.runtime_ready)return 0;
    if(module.runtime.initialized)return A7_FL_MODULE_PLATFORM;
    struct a7_fl_preference preference={0};int present=0;
    if(a7_fl_store_open(&module.store,&module.platform.storage,a7_pkg_original_sha,a7_pkg_build,&preference,&present))return A7_FL_MODULE_STORE;
    if(!present) {
        preference.generation=1;preference.enabled=0;
        for(unsigned i=0;i<8;i++)preference.parameters[i]=i==6?1:0;
        preference.candidate_crc=a7_fl_crc(a7_pkg_base,1280);
    }
#ifdef A7_FL_FILM_CONTROLS
    uint8_t stock[1280];
    if(module.platform.identity(module.platform.opaque)!=1)return A7_FL_RECOVERY_IDENTITY;
    if(film_read(0,3,stock)||!film_equal(stock,a7_pkg_original[3]))return A7_FL_FOREIGN;
#ifdef A7_FL_FUJI_GFX9
    for(unsigned m=0;m<A7_FL_FUJI_MODELS;m++)
        if(a7_fuji_base(m,a7_pkg_original[0],a7_pkg_expand,a7_pkg_compress,film_base[m]))return A7_FL_TABLE;
#else
    memcpy(film_base[0],a7_pkg_base,1280);
    if(a7_cinema_base(a7_pkg_original[0],a7_pkg_expand,a7_pkg_compress,film_base[1])||
       a7_leica_base(a7_pkg_original[0],a7_pkg_expand,a7_pkg_compress,film_base[2]))return A7_FL_TABLE;
#ifdef A7_FL_SIX_LOOKS
    for(int preset=A7_FL_EXTENDED_FIRST;preset<=A7_FL_PRESET_MAX;preset++)
        if(a7_classic_base(preset,a7_pkg_original[0],a7_pkg_expand,a7_pkg_compress,film_base[preset-1]))return A7_FL_TABLE;
#endif
#endif
    int rc=0;
    if(!capture_controls.prepared)
        rc=a7_capture_prepare(&capture_controls,&module.platform.backup,capture_stock,capture_look,a7_pkg_expand,a7_pkg_compress);
    if(rc)return rc;
    /* Reuse the immutable prepared tables on startup retry. A failed native
     * write still requires restart and reconciliation, never an automatic retry. */
    if(film_work.fault)return A7_FL_WORKLOG_FAULT;
    rc=a7_fl_worklog_open(&film_work,&module.platform.film_storage,a7_pkg_original_sha,a7_pkg_build);
    if(rc)return rc;
    struct a7_fl_preference previous={0};int have_previous=0;
    if(present&&a7_fl_store_previous(&module.store,&preference,&previous,&have_previous))return A7_FL_MODULE_STORE;
    if(have_previous){
        uint32_t crc=previous.candidate_crc;
        if(previous.schema<4)have_previous=0;
        else if(a7_fl_preference_migrate_film(&previous)<0||film_crc(&previous)||crc!=previous.candidate_crc)return A7_FL_TABLE;
    }
    unsigned schema=preference.schema;
    uint32_t prior_crc=preference.candidate_crc;
    if(a7_fl_preference_migrate_film(&preference)<0||film_crc(&preference)||
       (schema>=3&&prior_crc!=preference.candidate_crc))return A7_FL_TABLE;
    rc=a7_fl_curve_recover_history(&film_work,&film_io,&preference,have_previous?&previous:0);
    if(rc==A7_FL_WORKLOG_UNKNOWN&&schema<4&&film_work.latest<0){
        A7FLColorParams parameters=capture_params(&preference);
        rc=a7_capture_adopt(&capture_controls,&parameters);
        if(rc)return rc;
        struct a7_fl_recovery recovery={0};
        recovery.api=&module.platform.backup;
        for(unsigned i=0;i<4;i++){recovery.original[i]=a7_pkg_original[i];recovery.original_crc[i]=a7_pkg_original_crc[i];}
        recovery.base_fl=a7_pkg_base;recovery.base_fl_crc=a7_pkg_base_crc;
        recovery.base_cinema=film_base[1];recovery.base_leica=film_base[2];
        recovery.expand=a7_pkg_expand;recovery.compress=a7_pkg_compress;
        recovery.identity_guard=module.platform.identity;recovery.identity_context=module.platform.opaque;
        for(unsigned i=0;i<2;i++)recovery.capture_alternate[i]=capture_controls.current[i];
        int recognized[5];
        rc=a7_fl_restore_baseline(&recovery,recognized);if(rc<0)return rc;
        rc=a7_capture_apply(&capture_controls,0,&parameters);if(rc)return rc;
        rc=a7_fl_curve_recover(&film_work,&film_io,&preference);
    }
    if(rc)return rc;
#ifdef A7_FL_CAPTURE_GRAIN_BACKEND
    rc=grain_sync(&preference);if(rc)return rc;
#endif
    film_saved=present;
    module.control.preference=module.control.committed=preference;
    module.runtime.state=!!preference.enabled;
    module.status.runtime_ready=1;
#ifdef A7_FL_CUSTOM_LOOKS
    rc=custom_start();
    if(rc){module.status.runtime_ready=0;return rc;}
#endif
#if defined(A7_FL_FUJI_GFX9) && defined(A7_FL_CS_HOOK)
    if(a7_fl_cs_hook_install(module.platform.view_base,module.platform.readable,
                             module.platform.opaque,cs_current_slot,cs_switch_slot,
                             cs_isp_state,refresh_preview)){
        module.status.runtime_ready=0;
        return A7_FL_MODULE_MODEL;
    }
#ifdef A7_FL_GFX_DIAL_NATIVE
    a7_dial_native_begin(module.platform.view_base,module.platform.readable,module.platform.opaque);
#endif
#endif
    return 0;
#else
    A7FLColorParams parameters={preference.parameters[0],preference.parameters[1],preference.parameters[2],preference.parameters[3],preference.parameters[4]};
    uint8_t candidate[1280];
    const uint8_t *base=a7_pkg_base;
#ifdef A7_FL_DUAL_LOOK
    uint8_t cinema[1280];
    if(a7_cinema_base(a7_pkg_original[0],a7_pkg_expand,a7_pkg_compress,cinema))return A7_FL_TABLE;
    if(preference.enabled==A7_FL_PRESET_CINEMA)base=cinema;
#ifdef A7_FL_LEICA_LOOK
    uint8_t leica[1280];
    if(a7_leica_base(a7_pkg_original[0],a7_pkg_expand,a7_pkg_compress,leica))return A7_FL_TABLE;
    if(preference.enabled==A7_FL_PRESET_LEICA)base=leica;
#endif
#endif
    if(a7_fl_adjust_lut(base,1280,a7_pkg_expand,a7_pkg_compress,&parameters,candidate,1280)||
       a7_fl_crc(candidate,1280)!=preference.candidate_crc)return A7_FL_TABLE;
    struct a7_fl_recovery recovery={0};
    recovery.api=&module.platform.backup;
    for(unsigned i=0;i<4;i++){recovery.original[i]=a7_pkg_original[i];recovery.original_crc[i]=a7_pkg_original_crc[i];}
    recovery.base_fl=a7_pkg_base;recovery.base_fl_crc=a7_pkg_base_crc;recovery.expand=a7_pkg_expand;recovery.compress=a7_pkg_compress;
#ifdef A7_FL_DUAL_LOOK
    recovery.base_cinema=cinema;
#ifdef A7_FL_LEICA_LOOK
    recovery.base_leica=leica;
#endif
#endif
    recovery.identity_guard=module.platform.identity;recovery.identity_context=module.platform.opaque;
#ifdef A7_FL_CAPTURE_CONTROLS
    int prepared=a7_capture_prepare(&capture_controls,&module.platform.backup,capture_stock,capture_look,a7_pkg_expand,a7_pkg_compress);
    if(prepared)return prepared;
    prepared=a7_capture_adopt(&capture_controls,&parameters);if(prepared)return prepared;
    for(unsigned i=0;i<2;i++)recovery.capture_alternate[i]=capture_controls.current[i];
#elif defined(A7_FL_CAPTURE_LOOK)
    for(unsigned i=0;i<2;i++)recovery.capture_alternate[i]=capture_look[i];
#endif
    int recognized[5],rc=a7_fl_restore_baseline(&recovery,recognized);
    if(rc<0)return rc;
#ifdef A7_FL_LOOK_BANKS
    /* Verify/reconcile the legacy candidate above BEFORE moving its shared
     * values to FL. FL2 starts from its own neutral controls. */
#ifdef A7_FL_LEICA_LOOK
    int migrated=a7_fl_preference_migrate_three(&preference);
#else
    int migrated=a7_fl_preference_migrate(&preference);
#endif
    if(migrated) {
        if(present) {
            if(preference.generation>=0xfffffffeu)return A7_FL_CONTROL_GENERATION;
            preference.generation++;
        }
        parameters=capture_params(&preference);
        if(a7_fl_adjust_lut(base,1280,a7_pkg_expand,a7_pkg_compress,&parameters,candidate,1280))return A7_FL_TABLE;
        preference.candidate_crc=a7_fl_crc(candidate,1280);
    }
#endif
    rc=a7_fl_init(&module.runtime,&module.platform.backup,a7_pkg_original[0],a7_pkg_original_crc[0],candidate,preference.candidate_crc);
    if(rc)return rc;
    if((!present
#ifdef A7_FL_LOOK_BANKS
        ||migrated
#endif
       ) && a7_fl_store_save(&module.store,&preference))return A7_FL_MODULE_STORE;
    rc=a7_fl_set(&module.runtime,!!preference.enabled);if(rc)return rc;
    rc=a7_fl_control_init(&module.control,&module.runtime,a7_pkg_base,a7_pkg_expand,a7_pkg_compress,&preference,a7_fl_store_save,&module.store);
    if(rc){rollback();return rc;}
    rc=capture_set(preference.enabled);
    if(rc){int restored=rollback();return restored?restored:rc;}
    module.status.runtime_ready=1;return 0;
#endif
}
int a7_fl_initialize_color_prepared(void) {
    if(!enter())return A7_FL_MODULE_BUSY;
    if(!module.status.prepared||module.status.fault)return leave(A7_FL_MODULE_PLATFORM);
    if(!witnesses(A7_FL_BOOT_EVENT))return leave(A7_FL_MODULE_WITNESS);
    int rc=initialize_color();
    if(rc && module.runtime.initialized)module.status.fault=1;
    return leave(rc);
}
int a7_fl_install_prepared(uintptr_t view_base,void *view_manager) {
    if(!enter())return A7_FL_MODULE_BUSY;
    if(!module.status.prepared||module.status.fault||view_base!=module.platform.view_base||!view_manager||
       (module.platform.view_manager && view_manager!=module.platform.view_manager))return leave(A7_FL_MODULE_PLATFORM);
    if(module.status.installed)return leave(0);
    if(!witnesses(A7_FL_INSTALL_EVENT))return leave(A7_FL_MODULE_WITNESS);
    if(!readable((uintptr_t)view_manager,4)||!verify_parents())return leave(A7_FL_MODULE_PARENT);
    module.platform.view_manager=view_manager;
    int rc=initialize_color();
    if(rc){if(module.runtime.initialized)module.status.fault=1;return leave(rc);}
#ifdef A7_FL_HIDE_MENU_ENTRY
    module.status.installed=1;
#ifdef A7_FL_GFX_DIAL_NATIVE
    a7_dial_native_begin(module.platform.view_base,module.platform.readable,module.platform.opaque);
#endif
    return leave(0);
#else
    struct a7_fl_preference preference=module.control.preference;
    NativeAdjustSpec specs[NATIVE_ADJUST_FIELDS];
    for(unsigned f=0;f<8;f++) {
        specs[f].title=0x0204fda0+f;specs[f].help=0x0204fd9f;
        specs[f].minimum=f==3||f==7?0:f==6?1:f==5?-3:-9;
        specs[f].maximum=f==6?5:f==5?3:9;specs[f].initial=preference.parameters[f];
    }
    unsigned editable=A7_FL_EDITABLE_MASK;
#ifdef A7_FL_FILM_CONTROLS
    if(!native_adjust_curve_specs(specs,preference.film[preference.enabled?preference.enabled-1:0]+2)){rollback();return leave(A7_FL_MODULE_NODES);}
    editable|=0x1f00u;
#ifdef A7_FL_CAPTURE_GRAIN
    if(!native_adjust_grain_spec(specs,preference.film[preference.enabled?preference.enabled-1:0][0])){rollback();return leave(A7_FL_MODULE_NODES);}
    editable|=1u<<NATIVE_ADJUST_GRAIN_FIELD;
#endif
#ifdef A7_FL_CAPTURE_HALATION
    if(!native_adjust_halation_spec(specs,preference.film[preference.enabled?preference.enabled-1:0][1])){rollback();return leave(A7_FL_MODULE_NODES);}
    editable|=1u<<NATIVE_ADJUST_HALATION_FIELD;
#endif
#ifdef A7_FL_CAPTURE_VIGNETTE
    if(!native_adjust_vignette_spec(specs,preference.vignette[preference.enabled?preference.enabled-1:0])){rollback();return leave(A7_FL_MODULE_NODES);}
    editable|=1u<<NATIVE_ADJUST_VIGNETTE_FIELD;
#endif
#endif
#ifdef A7_FL_CAPTURE_WET
    specs[NATIVE_ADJUST_WET_FIELD]=(NativeAdjustSpec){NATIVE_ADJUST_WET_TITLE,0,0,1,a7_custom_wet_value(&custom.working,(unsigned)preference.enabled)};
    editable|=1u<<NATIVE_ADJUST_WET_FIELD;
#endif
    for(unsigned j=0;j<module.platform.parent_count;j++) {
        if(!native_adjust_build(&module.trees[j],module.platform.caution_base,0x0204fd9e,0x0204fd9f,0x0204fd9f,specs,editable)) {
            rollback();return leave(A7_FL_MODULE_NODES);
        }
#ifdef A7_FL_DUAL_LOOK
        if(!native_adjust_add_look(&module.trees[j],
#ifdef A7_FL_LOOK_BANKS
            0x0204fda8 /* Added FL2 label; installed before this module. */
#else
            0x0204eceb
#endif
        )) {
            rollback();return leave(A7_FL_MODULE_NODES);
        }
#endif
#ifdef A7_FL_LEICA_LOOK
        if(!native_adjust_add_look(&module.trees[j],0x0204fda9)){rollback();return leave(A7_FL_MODULE_NODES);}
#endif
#ifdef A7_FL_SIX_LOOKS
        for(unsigned label=0x0204fdb2;label<=0x0204fdb4;label++)
            if(!native_adjust_add_look(&module.trees[j],label)){rollback();return leave(A7_FL_MODULE_NODES);}
#endif
        if(!native_adjust_add_save(&module.trees[j],0x0204eaab)){rollback();return leave(A7_FL_MODULE_NODES);}
#ifdef A7_FL_SD_IMPORT
#ifdef A7_FL_CUSTOM_LOOKS
        if(!native_adjust_add_import_sibling(&module.trees[j],A7_FL_SD_IMPORT_TITLE,A7_FL_SD_IMPORT_ID)){
#else
        if(!native_adjust_add_import(&module.trees[j],A7_FL_SD_IMPORT_TITLE,A7_FL_SD_IMPORT_ID)){
#endif
            rollback();return leave(A7_FL_MODULE_NODES);
        }
#endif
    }
#ifdef A7_FL_CUSTOM_LOOKS
    for(unsigned j=0;j<module.platform.parent_count;j++)
      if(!native_adjust_add_delete(&module.trees[j],0x0204e12b,0x7013)){rollback();return leave(A7_FL_MODULE_NODES);}
    if(custom_refresh_nodes()){rollback();return leave(A7_FL_MODULE_NODES);}
#endif
    if(!synchronize()){rollback();return leave(A7_FL_MODULE_NODES);}
    rc=a7_menu_bind_model(&module.model,module.platform.manager,module.platform.manager_vtable,model_read,model_write,0);
    if(rc!=1){rollback();return leave(A7_FL_MODULE_MODEL);}module.bound=1;
    if(a7_menu_bind_action(&module.model,0x7009,model_action)!=1){rollback();return leave(A7_FL_MODULE_MODEL);}
#ifdef A7_FL_SD_IMPORT
    if(a7_menu_bind_action(&module.model,A7_FL_SD_IMPORT_ID,sd_action)!=1){
        rollback();return leave(A7_FL_MODULE_MODEL);
    }
#endif
#ifdef A7_FL_CUSTOM_LOOKS
    if(a7_menu_bind_action(&module.model,0x7013,delete_action)!=1){rollback();return leave(A7_FL_MODULE_MODEL);}
#endif
    for(unsigned j=0;j<module.platform.parent_count;j++) {
        module.parent_selected[j]=module.platform.parents[j]->selected;
        a7_menu_node *anchor=module.platform.anchors[j]?module.platform.anchors[j]:module.platform.creative_style;
        rc=a7_menu_attach(&module.attachments[j],module.platform.parents[j],anchor,
                         (a7_menu_node *)&module.trees[j].root,module.pointers[j],65);
        if(rc!=1){rollback();return leave(A7_FL_MODULE_ATTACH);}module.attached++;
#ifdef A7_FL_CUSTOM_LOOKS
        rc=a7_menu_attach(&custom_imports[j],module.platform.parents[j],(a7_menu_node*)&module.trees[j].root,
            (a7_menu_node*)&module.trees[j].import_row,custom_pointers[j],66);
        if(rc!=1){rollback();return leave(A7_FL_MODULE_ATTACH);}custom_attached++;
#endif
    }
    /* The verified install seam is before SettingMenu construction while idle.
     * Its later UserInitialize initializes pages: for a warm graph invoke the native
     * four-argument deep init to fix parent/depth/indices, including stock
     * siblings following our new entry. It may create native owning clones. */
    for(unsigned j=0;j<module.platform.parent_count;j++) {
        a7_menu_node *parent=module.platform.parents[j];
        /* At a cold first MENU, original main-graph initialization occurs later
         * in ViewSettingMenu. Its verified constructor-state templates must
         * remain uninitialized so the stock root assigns the actual ancestry. */
        if(parent->depth==0 && !parent->parent && parent->state==0)continue;
        typedef int (*Init)(a7_menu_node *,a7_menu_node **,int,int);
        if(!((Init)parent->vtable[0xf8/4])(parent,0,0,parent->depth)) {
            module.status.fault=1;rollback();return leave(A7_FL_MODULE_NODES);
        }
    }
    if(!synchronize()){module.status.fault=1;rollback();return leave(A7_FL_MODULE_NODES);}
#ifdef A7_FL_SAVE_DIALOG
    if(a7_fl_dialog_watch_menu(view_base,view_manager,owns_menu_root)) {
        rollback();return leave(A7_FL_MODULE_MODEL);
    }
#endif
#ifdef A7_FL_CUSTOM_LOOKS
    if(a7_fl_dialog_names(module.platform.view_base,module.platform.view_manager,custom_name)){
        module.status.fault=1;return leave(A7_FL_MODULE_NODES);
    }
#endif
    module.status.installed=1;
#ifdef A7_FL_GFX_DIAL_NATIVE
    a7_dial_native_begin(module.platform.view_base,module.platform.readable,module.platform.opaque);
#endif
    return leave(0);
#endif
}
int a7_fl_confirm(void) {
    if(!enter())return A7_FL_MODULE_BUSY;
    if(!module.status.installed||module.status.fault)return leave(A7_FL_MODULE_PLATFORM);
    if(!witnesses(A7_FL_CONFIRM_EVENT))return leave(A7_FL_MODULE_EVENT);
    return leave(commit_checked());
}
int a7_fl_cancel(void) {
    if(!enter())return A7_FL_MODULE_BUSY;
    if(!module.status.installed||module.status.fault)return leave(A7_FL_MODULE_PLATFORM);
    if(!witnesses(A7_FL_CANCEL_EVENT))return leave(A7_FL_MODULE_EVENT);
    int old_mode=module.control.preference.enabled;
    uint32_t old_crc=module.control.preference.candidate_crc;
#ifdef A7_FL_FILM_CONTROLS
    int rc=0;
#ifdef A7_FL_CUSTOM_LOOKS
    if(custom.ready&&custom.dirty){
#ifdef A7_FL_CAPTURE_WET
        if(!custom.working.active&&!custom.saved.active)custom.builtin=module.control.committed;
#endif
        rc=a7_custom_session_cancel(&custom);
        if(!rc){module.control.preference=custom.effective;module.control.dirty=0;}
    }else
#endif
    if(module.control.dirty){
        rc=film_change(&module.control.committed);
        if(!rc)module.control.dirty=0;
    }
#else
    int rc=capture_check(module.control.preference.enabled);
#ifdef A7_FL_CAPTURE_CONTROLS
    if(!rc&&module.control.dirty) {
        A7FLColorParams p=capture_params(&module.control.committed);
        rc=a7_capture_apply(&capture_controls,module.control.committed.enabled,&p);
    }
#else
    if(!rc && module.control.dirty && module.control.preference.enabled!=module.control.committed.enabled)
        rc=capture_set(module.control.committed.enabled);
#endif
    if(rc){module.status.fault=1;return leave(rc);}
    rc=a7_fl_control_cancel(&module.control);
    if(rc)rc=reconcile_failed_color(rc);
#endif
    if(!rc&&module.attached&&!synchronize()){module.status.fault=1;rc=A7_FL_MODULE_NODES;}
    if(!rc&&(old_mode!=module.control.preference.enabled ||
       (module.control.preference.enabled&&old_crc!=module.control.preference.candidate_crc)))rc=refresh_preview();
    return leave(rc);
}
int a7_fl_uninstall(void) {
    if(!enter())return A7_FL_MODULE_BUSY;
    if(!module.status.installed)return leave(A7_FL_MODULE_PLATFORM);
    if(!witnesses(A7_FL_UNINSTALL_EVENT))return leave(A7_FL_MODULE_EVENT);
    return leave(rollback());
}
