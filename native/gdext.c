// Godot GDExtension (순수 C): 클래스 SpikeCore (RefCounted)
//   init(scale:int, seed:int) -> int
//   frame(down:int, held:int, tx:int, ty:int, touching:int) -> int   (비트0 경기, 비트1 아래 화면 새로 그림)
//   read_top(buf:PackedByteArray) -> int     buf 크기 = 256*S * 192*S * 4 (미리 resize)
//   read_bottom(buf:PackedByteArray) -> int  buf 크기 = 256 * 192 * 4
//   scale() -> int
// 게임 상태는 C 전역이라 인스턴스는 하나만 의미가 있다.
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "gdextension_interface.h"
#include "host.h"
uint32_t net_tag(void);      // 온라인 대전 (net.h)
void net_link(bool up);
void net_code(int c);
void net_latest(int code);

static GDExtensionClassLibraryPtr lib;
static GDExtensionInterfaceGetProcAddress gp;
static GDExtensionInterfaceClassdbConstructObject2 construct_object;
static GDExtensionInterfaceObjectSetInstance set_instance;
static GDExtensionInterfaceStringNameNewWithLatin1Chars sn_new;
static GDExtensionInterfaceStringNewWithUtf8Chars s_new;
static GDExtensionInterfacePackedByteArrayOperatorIndex pba_index;
static GDExtensionVariantGetInternalPtrFunc pba_from_variant;
static GDExtensionTypeFromVariantConstructorFunc int_from_variant;
static GDExtensionVariantFromTypeConstructorFunc variant_from_int;

typedef struct { uint8_t opaque[16]; } Opaque;   // StringName·String 자리 (포인터 하나면 충분하지만 넉넉히)
static Opaque SN_CLASS, SN_PARENT, SN_EMPTY;
static Opaque S_EMPTY;
static int dummy_instance;

static GDExtensionStringNamePtr sn(Opaque *o, const char *s) { sn_new(o, s, 1); return o; }

static GDExtensionObjectPtr create(void *ud, GDExtensionBool post) {
    (void)ud; (void)post;
    GDExtensionObjectPtr obj = construct_object(&SN_PARENT);
    set_instance(obj, &SN_CLASS, &dummy_instance);
    return obj;
}
static void destroy(void *ud, GDExtensionClassInstancePtr inst) { (void)ud; (void)inst; }

#if defined(__APPLE__) && !defined(SPIKE_IOS)
// macOS: 게임 창을 모든 Space 에 같이 띄우고 다른 앱의 전체화면 위에도 뜨게 (2026-12-07 사용자: 항상 위가 좋은데 전체화면엔 안 온다)
// 같은 Space 안의 '항상 위'는 project.godot 의 always_on_top. Godot 에 Space 설정이 없어 Objective-C 런타임으로 직접 바꾼다.
// 다른 앱 전체화면 위에 뜨려면 앱이 보조 앱(Dock 아이콘 없음)이어야 한다
#include <objc/runtime.h>
#include <objc/message.h>
#include <stdlib.h>
#include <string.h>
static int pin_tries;
static void pin_all_spaces(void) {
    if (pin_tries < 0 || pin_tries++ > 600) return;   // 창이 생길 때까지 처음 몇 초만 시도 (헤드리스는 창이 없어 그냥 끝)
    if (pin_tries == 1 && strcmp(getprogname(), "Godot") != 0) { pin_tries = -1; return; }   // 개발용(Godot 로 바로 띄울 때)만. 배포판은 보통 창 그대로
    Class c = objc_getClass("NSApplication");
    if (!c) return;
    id app = ((id (*)(Class, SEL))objc_msgSend)(c, sel_registerName("sharedApplication"));
    if (!app) return;
    id wins = ((id (*)(id, SEL))objc_msgSend)(app, sel_registerName("windows"));
    unsigned long n = wins ? ((unsigned long (*)(id, SEL))objc_msgSend)(wins, sel_registerName("count")) : 0;
    if (!n) return;
    ((BOOL (*)(id, SEL, long))objc_msgSend)(app, sel_registerName("setActivationPolicy:"), 1);   // NSApplicationActivationPolicyAccessory
    for (unsigned long i = 0; i < n; i++) {
        id w = ((id (*)(id, SEL, unsigned long))objc_msgSend)(wins, sel_registerName("objectAtIndex:"), i);
        ((void (*)(id, SEL, unsigned long))objc_msgSend)(w, sel_registerName("setCollectionBehavior:"), (1UL << 0) | (1UL << 8));   // 모든 Space + 전체화면 보조
        ((void (*)(id, SEL, long))objc_msgSend)(w, sel_registerName("setLevel:"), 3);   // NSFloatingWindowLevel
        ((void (*)(id, SEL, BOOL))objc_msgSend)(w, sel_registerName("setHidesOnDeactivate:"), NO);
    }
    pin_tries = -1;
}
#else
static void pin_all_spaces(void) {}
#endif

// ── 메서드: 인자는 int 또는 PackedByteArray, 반환은 int
enum { M_INIT, M_FRAME, M_TOP, M_BOTTOM, M_SCALE, M_GPU, M_MESH, M_TEX, M_LAYERS, M_MODELS, M_ACTORS, M_CUTF, M_CUT, M_SND, M_SAVE, M_NCMD, M_NTAG, M_NLINK, M_NROOMS, M_NOUT, M_NIN, M_NCODE, M_WIDE, M_NVER };
static int64_t run(int m, const int64_t *iv, uint8_t *buf, int64_t bufsize) {
    switch (m) {
    case M_SAVE: host_set_save_path((const char *)buf); return 1;   // UTF-8, 끝에 0을 붙인 경로
    case M_INIT: host_init((int)iv[0], (uint32_t)iv[1]); return host_scale();
    case M_FRAME: pin_all_spaces(); return host_frame_el((uint32_t)iv[0], (uint32_t)iv[1], (int)iv[2], (int)iv[3], (iv[4] & 1) != 0, (int)(iv[4] >> 1));   // 비트0 터치, 비트1~ 진행 프레임 수(0이면 1)
    case M_TOP: {
        int s = host_scale();
        if (!buf || bufsize < (int64_t)256 * s * 192 * s * 4) return 0;
        host_top(buf);
        return 1;
    }
    case M_BOTTOM:
        if (!buf || bufsize < 256 * 192 * 4) return 0;
        host_bottom(buf);
        return 1;
    case M_SCALE: return host_scale();
    // GPU 모드 (2026-11-30 맥 최적화): 위 화면을 소프트웨어로 칠하지 않고 Godot 가 GPU 로 그린다
    case M_GPU: r3_gpu = (int)iv[0]; return r3_gpu;
    case M_MESH: return r3_gpu_export(buf, 3 * 8 + 8192 * 3 * 32);      // 위치·색·UV (Variant 직렬화 세 개), 반환 바이트 수
    case M_TEX: return r3_gpu_tex(buf, 2 * 512 * 256 + 64 * 32 * 4);   // 텍스처 뱅크 두 장 + 팔레트, 안 바뀌었으면 0
    case M_MODELS: r3_models = (int)iv[0]; return r3_models;
    case M_ACTORS: return r3_actor_export(buf);
    case M_CUTF: { float n; memcpy(&n, buf, 4); return r3_cut_frames(buf + 4, (int)n); }      // 3D 컷신의 카메라·공 (cut.bin 에서)
    case M_CUT: return r3_cut_export(buf);
    case M_SND: return host_sounds(buf);
    case M_NCMD: return host_net_cmd();
    case M_NTAG: return net_tag();
    case M_NLINK: net_link(iv[0] != 0); return 0;
    case M_NROOMS: return host_net_rooms(buf);
    case M_NOUT: return host_net_out(buf);      // 버퍼는 4 + 65536 바이트
    case M_NIN: return host_net_in(buf);
    case M_NCODE: net_code((int)iv[0]); return 0;
    case M_NVER: net_latest((int)iv[0]); return 0;
    case M_WIDE: host_wide((int)iv[0], iv[1] != 0); return 0;
    case M_LAYERS: return host_layers(buf, (256 + 456) * 192 * 4 + 20);      // 관중석·HUD RGBA + 배경색 + 카메라
    }
    return 0;
}
static const int NARGS[] = {2, 5, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 2, 1};
static const int IS_BUF[] = {0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0};

static void call_v(void *ud, GDExtensionClassInstancePtr inst, const GDExtensionConstVariantPtr *args, GDExtensionInt argc, GDExtensionVariantPtr ret, GDExtensionCallError *err) {
    (void)inst;
    int m = (int)(intptr_t)ud;
    if (argc < NARGS[m]) { err->error = GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS; err->expected = NARGS[m]; return; }
    int64_t iv[5] = {0};
    uint8_t *buf = NULL;
    int64_t bs = 0;
    if (IS_BUF[m]) {
        void *pba = pba_from_variant((GDExtensionVariantPtr)args[0]);
        buf = pba_index(pba, 0);   // 크기는 GDScript 쪽이 맞춰 둔다 (scale() 로 계산)
        bs = INT64_MAX;
    } else for (int i = 0; i < NARGS[m]; i++) int_from_variant(&iv[i], (GDExtensionVariantPtr)args[i]);
    int64_t r = run(m, iv, buf, bs);
    variant_from_int(ret, &r);
    err->error = GDEXTENSION_CALL_OK;
}

static void call_p(void *ud, GDExtensionClassInstancePtr inst, const GDExtensionConstTypePtr *args, GDExtensionTypePtr ret) {
    (void)inst;
    int m = (int)(intptr_t)ud;
    int64_t iv[5] = {0};
    uint8_t *buf = NULL;
    int64_t bs = 0;
    if (IS_BUF[m]) {
        void *pba = (void *)args[0];
        buf = pba_index(pba, 0);
        bs = INT64_MAX;
    } else for (int i = 0; i < NARGS[m]; i++) iv[i] = *(const int64_t *)args[i];
    *(int64_t *)ret = run(m, iv, buf, bs);
}

static void reg_method(const char *name, int m) {
    static Opaque names[24], argn[24][5];
    static GDExtensionPropertyInfo ainfo[24][5];
    static GDExtensionClassMethodArgumentMetadata ameta[24][5];
    static GDExtensionPropertyInfo rinfo;
    rinfo = (GDExtensionPropertyInfo){GDEXTENSION_VARIANT_TYPE_INT, &SN_EMPTY, &SN_EMPTY, 0, &S_EMPTY, 6};
    for (int i = 0; i < NARGS[m]; i++) {
        char an[8] = {'a', (char)('0' + i), 0};
        ainfo[m][i] = (GDExtensionPropertyInfo){IS_BUF[m] ? GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY : GDEXTENSION_VARIANT_TYPE_INT,
                                                 sn(&argn[m][i], an), &SN_EMPTY, 0, &S_EMPTY, 6};
        ameta[m][i] = IS_BUF[m] ? GDEXTENSION_METHOD_ARGUMENT_METADATA_NONE : GDEXTENSION_METHOD_ARGUMENT_METADATA_INT_IS_INT64;
    }
    GDExtensionClassMethodInfo mi = {
        .name = sn(&names[m], name), .method_userdata = (void *)(intptr_t)m,
        .call_func = call_v, .ptrcall_func = call_p, .method_flags = GDEXTENSION_METHOD_FLAGS_DEFAULT,
        .has_return_value = 1, .return_value_info = &rinfo, .return_value_metadata = GDEXTENSION_METHOD_ARGUMENT_METADATA_INT_IS_INT64,
        .argument_count = (uint32_t)NARGS[m], .arguments_info = ainfo[m], .arguments_metadata = ameta[m],
    };
    ((GDExtensionInterfaceClassdbRegisterExtensionClassMethod)gp("classdb_register_extension_class_method"))(lib, &SN_CLASS, &mi);
}

static void initialize(void *ud, GDExtensionInitializationLevel lv) {
    (void)ud;
    if (lv != GDEXTENSION_INITIALIZATION_SCENE) return;
    construct_object = (GDExtensionInterfaceClassdbConstructObject2)gp("classdb_construct_object2");
    set_instance = (GDExtensionInterfaceObjectSetInstance)gp("object_set_instance");
    sn_new = (GDExtensionInterfaceStringNameNewWithLatin1Chars)gp("string_name_new_with_latin1_chars");
    s_new = (GDExtensionInterfaceStringNewWithUtf8Chars)gp("string_new_with_utf8_chars");
    pba_index = (GDExtensionInterfacePackedByteArrayOperatorIndex)gp("packed_byte_array_operator_index");
    pba_from_variant = ((GDExtensionInterfaceGetVariantGetInternalPtrFunc)gp("variant_get_ptr_internal_getter"))(GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY);
    int_from_variant = ((GDExtensionInterfaceGetVariantToTypeConstructor)gp("get_variant_to_type_constructor"))(GDEXTENSION_VARIANT_TYPE_INT);
    variant_from_int = ((GDExtensionInterfaceGetVariantFromTypeConstructor)gp("get_variant_from_type_constructor"))(GDEXTENSION_VARIANT_TYPE_INT);
    sn(&SN_CLASS, "SpikeCore");
    sn(&SN_PARENT, "RefCounted");
    sn(&SN_EMPTY, "");
    s_new(&S_EMPTY, "");
    GDExtensionClassCreationInfo4 ci = {0};
    ci.is_exposed = 1;
    ci.create_instance_func = create;
    ci.free_instance_func = destroy;
    ((GDExtensionInterfaceClassdbRegisterExtensionClass4)gp("classdb_register_extension_class4"))(lib, &SN_CLASS, &SN_PARENT, &ci);
    reg_method("init", M_INIT);
    reg_method("frame", M_FRAME);
    reg_method("read_top", M_TOP);
    reg_method("read_bottom", M_BOTTOM);
    reg_method("scale", M_SCALE);
    reg_method("gpu", M_GPU);
    reg_method("read_mesh", M_MESH);
    reg_method("read_tex", M_TEX);
    reg_method("read_layers", M_LAYERS);
    reg_method("models", M_MODELS);
    reg_method("read_actors", M_ACTORS);
    reg_method("cut_frames", M_CUTF);
    reg_method("read_cut", M_CUT);
    reg_method("read_sounds", M_SND);
    reg_method("save_path", M_SAVE);
    reg_method("net_cmd", M_NCMD);
    reg_method("net_tag", M_NTAG);
    reg_method("net_link", M_NLINK);
    reg_method("net_rooms", M_NROOMS);
    reg_method("net_out", M_NOUT);
    reg_method("net_in", M_NIN);
    reg_method("net_code", M_NCODE);
    reg_method("wide", M_WIDE);
    reg_method("net_latest", M_NVER);
}
static void deinitialize(void *ud, GDExtensionInitializationLevel lv) { (void)ud; (void)lv; }

#ifdef _WIN32
__declspec(dllexport)   // 윈도우 DLL: Godot 이 GetProcAddress 로 찾는다
#else
__attribute__((visibility("default")))
#endif
GDExtensionBool spike_init(GDExtensionInterfaceGetProcAddress p_gp, GDExtensionClassLibraryPtr p_lib, GDExtensionInitialization *r) {
    gp = p_gp;
    lib = p_lib;
    r->initialize = initialize;
    r->deinitialize = deinitialize;
    r->userdata = NULL;
    r->minimum_initialization_level = GDEXTENSION_INITIALIZATION_SCENE;
    return 1;
}
