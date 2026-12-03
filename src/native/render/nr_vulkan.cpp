/* SPDX-License-Identifier: CC0-1.0 */
/* Vulkan backend of the native device (gpu_internal.h GpuBackend; docs/NATIVE-VULKAN.md): the
 * same work as nr_d3d11.cpp's native-only build (no GS-exact draw path), for Linux and as a second
 * backend on Windows.  Vulkan 1.3 (dynamic rendering, push descriptors), the loader opened at run
 * time by volk (third_party/volk: the exe starts without Vulkan), memory from VMA
 * (third_party/vma).  Shaders: the HLSL of src/gpu/shaders compiled to SPIR-V by DXC at build time
 * (nr_vulkan.cmake), one descriptor set per pipeline with D3D's registers as bindings
 * ("Bindings" below), filled per draw / dispatch from a slot table as D3D11's Set* calls do.
 *
 * Synchronisation model (docs/NATIVE-VULKAN.md "Synchronisation"): every image stays in
 * VK_IMAGE_LAYOUT_GENERAL; one global memory barrier (all commands -> all commands) before any
 * operation that follows a write, and consecutive draws into the same attachments share one
 * dynamic-rendering instance (attachment writes are ordered by the rasterizer, ordered views by
 * fragment shader interlock).  Uploads go through a host-visible ring; read-backs submit and wait. */
#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY && defined(RG_HAVE_VULKAN)
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"   /* { VK_STRUCTURE_TYPE_... } initialisers */
#endif
#include "volk.h"
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#include "vk_mem_alloc.h"

#include <math.h>   /* floorf / fminf / sqrtf (the RT code; MSVC headers pull it in, glibc's do not) */
#include <stdio.h>
#include <time.h>   /* (rt13) timespec_get: $RG_RT_GI_HRCUT=2 debug lines */
#if defined(__i386__) || defined(__x86_64__) || defined(_M_IX86) || defined(_M_X64)
#include <xmmintrin.h>   /* (gfxperf7) _mm_getcsr: RG_VK_DRAWLOG */
#endif
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "gpu_internal.h"
#include "nr_texrep.h"
#include "nr_texreg.h"   /* (gsm stage B2) tr_prof_* */
#include "nr_emi.h"   /* (rt8) emissive surfaces (docs/RAYTRACING.md "RT8") */
#include "nr_fpukeep.h"   /* (gfxperf8) NR_FPU_KEEP: x87 / MXCSR kept around driver calls */
extern "C" int gpu_nr_rt_csmode_cur(void);   /* (rt14q) graphics.rt_char_shadows now (nr_dev.cpp) */
extern "C" void gpu_nr_backend_notice_set(const char *s);   /* (rt14q) the settings overlay's status line (nr_dev.cpp) */

#if defined(_WIN32)
extern "C" __declspec(dllimport) void *__stdcall LoadLibraryA(const char *);
extern "C" __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);
extern "C" __declspec(dllimport) int __stdcall MoveFileExA(const char *, const char *, unsigned long);   /* (gfxquick) */
#else
#include <dlfcn.h>
#endif

#include "vk_VS_quad.h"
#include "vk_PS_copy_depth.h"
#include "vk_PS_copy_color.h"
/* (gsm stage B) the store (gs_store.hlsli) */
#include "vk_PS_store_load_color.h"
#include "vk_PS_store_load_depth.h"
#include "vk_PS_store_load_depth_rt.h"
#include "vk_PS_store_display.h"
#include "vk_CS_store_decode.h"
#include "vk_CS_store_pal.h"
#include "vk_CS_store_wb_color.h"
#include "vk_CS_store_wb_depth.h"
#include "vk_CS_store_copy.h"
#include "vk_CS_store_compose.h"
#include "vk_CS_store_read.h"
#include "vk_CS_store_scatter.h"
#include "vk_PS_resample.h"
#include "vk_PS_fxaa.h"
#include "vk_PS_sharpen.h"
#include "vk_PS_final.h"
#include "vk_VS_nr.h"
#include "vk_GS_nr.h"
#include "vk_VS_im.h"
#include "vk_PS_nr.h"
#include "vk_PS_nr_z.h"
#include "vk_PS_nr_c.h"
#include "vk_PS_nr_cz.h"
#include "vk_PS_nr_cl.h"    /* (gfxperf9) $RG_VK_CLR */
#include "vk_PS_nr_czl.h"
#include "vk_PS_nr_zd.h"    /* (vkdirect) graphics.pipeline = direct: NR_ZDSV meshes, NR_DIRECT immediates */
#include "vk_PS_nr_d.h"
#include "vk_PS_nr_dzd.h"
#include "vk_PS_nr_ze.h"   /* (lane imclear) */
#include "vk_PS_nr_dze.h"
#include "vk_PS_nri_n.h"
#include "vk_PS_nri_nzd.h"
#include "vk_PS_nri_nd.h"
#include "vk_PS_nri_ndzd.h"
#include "vk_PS_nri_nze.h"
#include "vk_PS_nri_ndze.h"
#include "vk_PS_nri_s.h"
#include "vk_PS_nri_szd.h"
#include "vk_PS_nri_sd.h"
#include "vk_PS_nri_sdzd.h"
#include "vk_PS_nri_sze.h"
#include "vk_PS_nri_sdze.h"
#include "vk_PS_nri_g.h"
#include "vk_PS_nri_gzd.h"
#include "vk_PS_nri_gd.h"
#include "vk_PS_nri_gdzd.h"
#include "vk_PS_nri_gze.h"
#include "vk_PS_nri_gdze.h"
#include "vk_PS_nri_t.h"
#include "vk_PS_nri_tzd.h"
#include "vk_PS_nri_td.h"
#include "vk_PS_nri_tdzd.h"
#include "vk_PS_nri_tze.h"
#include "vk_PS_nri_tdze.h"
#include "vk_PS_nri_b.h"
#include "vk_PS_nri_bzd.h"
#include "vk_PS_nri_bd.h"
#include "vk_PS_nri_bdzd.h"
#include "vk_PS_nri_bze.h"
#include "vk_PS_nri_bdze.h"
#ifndef RG_VK_CLR_DEFAULT
#define RG_VK_CLR_DEFAULT 0   /* (gfxperf9) $RG_VK_CLR when unset */
#endif
#include "vk_VS_nr_rt.h"
#include "vk_GS_nr_rt.h"
#include "vk_PS_nr_rt.h"
#include "vk_PS_nr_zrt.h"
#include "vk_PS_nr_rtez.h"   /* (rtperf) */
#include "vk_PS_nr_rtzp.h"
#include "vk_CS_rtgi.h"
#include "vk_CS_rtgif.h"

#define pre_op() pre_op_at(__LINE__)
namespace {

/* ---- Bindings: one set, binding = D3D register + base (DXC -fvk-*-shift, nr_vulkan.cmake) */
enum { B_CB = 0, B_T = 16, B_S = 32, B_U = 48, B_N = 64 };

/* ------------------------------------------------------------ validation layer, loaded by the backend
 * $RG_VK_LAYER_DLL=path (with RG_VK_VALIDATE=1; docs/NATIVE-VULKAN.md "Validation"): the loader
 * ignores every layer path variable in an elevated process and only reads the system registry, so
 * the backend can put the layer in front of the loader itself: the layer library's
 * vkGetInstanceProcAddr creates the instance and the device with the loader's interface structures
 * (vk_layer.h, declared here: the vendored headers do not carry it) whose "next" is the loader.
 * Every call of this backend then goes through the layer; the window's renderer (SDL) calls the
 * loader directly and is not validated. */
namespace vkl {
enum { LINK_INFO = 0, DATA_CALLBACK = 1 };
struct InstanceLink { InstanceLink *pNext; PFN_vkGetInstanceProcAddr gipa; void *gpdpa; };
struct InstanceCreateInfo {
    VkStructureType sType;
    const void *pNext;
    int function;
    union { InstanceLink *link; VkResult (VKAPI_PTR *set_data)(VkInstance, void *); void *pad[2]; } u;
};
struct DeviceLink { DeviceLink *pNext; PFN_vkGetInstanceProcAddr gipa; PFN_vkGetDeviceProcAddr gdpa; };
struct DeviceCreateInfo {
    VkStructureType sType;
    const void *pNext;
    int function;
    union { DeviceLink *link; VkResult (VKAPI_PTR *set_data)(VkDevice, void *); } u;
};
struct Negotiate {
    int sType;   /* LAYER_NEGOTIATE_INTERFACE_STRUCT = 1 */
    void *pNext;
    uint32_t version;
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkGetDeviceProcAddr gdpa;
    void *gpdpa;
};
static VkResult VKAPI_PTR set_instance_data(VkInstance i, void *obj) { memcpy(obj, (void *)i, sizeof(void *)); return VK_SUCCESS; }
static VkResult VKAPI_PTR set_device_data(VkDevice d, void *obj) { memcpy(obj, (void *)d, sizeof(void *)); return VK_SUCCESS; }
/* the layer's vkGetInstanceProcAddr (NULL: not loadable) */
static PFN_vkGetInstanceProcAddr load(const char *path)
{
#if defined(_WIN32)
    void *h = LoadLibraryA(path);
    void *f = h ? GetProcAddress(h, "vkNegotiateLoaderLayerInterfaceVersion") : NULL;
    void *g = h ? GetProcAddress(h, "vkGetInstanceProcAddr") : NULL;
#else
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    void *f = h ? dlsym(h, "vkNegotiateLoaderLayerInterfaceVersion") : NULL;
    void *g = h ? dlsym(h, "vkGetInstanceProcAddr") : NULL;
#endif
    if (f) {
        Negotiate n = {};
        n.sType = 1;
        n.version = 2;
        typedef VkResult(VKAPI_PTR * PFN_neg)(Negotiate *);
        PFN_neg neg;
        memcpy(&neg, &f, sizeof f);
        if (neg(&n) == VK_SUCCESS && n.gipa) return n.gipa;
    }
    PFN_vkGetInstanceProcAddr r = NULL;
    if (g) memcpy(&r, &g, sizeof g);
    return r;
}
} /* namespace vkl */

/* ------------------------------------------------------------ SPIR-V reflection */
struct Bind {
    uint32_t binding;
    VkDescriptorType type;
    uint32_t fmt;        /* storage image format (SPIR-V ImageFormat: 3 R32f, 33 R32ui) */
};

/* the resource variables (binding, descriptor type) and the vertex inputs (name -> location) */
static bool spv_reflect(const uint32_t *w, size_t n, std::vector<Bind> &binds,
                        std::vector<std::pair<std::string, uint32_t>> &inputs)
{
    if (n < 5 || w[0] != 0x07230203u) return false;
    std::unordered_map<uint32_t, uint32_t> binding, location, ptr_to, elem;
    std::unordered_map<uint32_t, std::string> names;
    std::unordered_map<uint32_t, std::pair<int, uint32_t>> kind;   /* type -> (descriptor type, image format) */
    std::vector<uint32_t> bufblock;
    struct Var { uint32_t type, id, sc; };
    std::vector<Var> vars;
    for (size_t i = 5; i < n;) {
        uint32_t op = w[i] & 0xFFFFu, wc = w[i] >> 16;
        if (!wc || i + wc > n) return false;
        const uint32_t *a = w + i + 1;
        switch (op) {
        case 5: /* OpName */ names[a[0]] = std::string((const char *)(a + 1)); break;
        case 71: /* OpDecorate */
            if (a[1] == 33) binding[a[0]] = a[2];
            else if (a[1] == 30) location[a[0]] = a[2];
            else if (a[1] == 3) bufblock.push_back(a[0]);
            break;
        case 25: { /* OpTypeImage result sampled-type dim depth arrayed ms sampled format */
            uint32_t dim = a[2], sampled = a[6], fmt = a[7];
            int t = dim == 5 ? (sampled == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER)
                             : (sampled == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
            if (dim == 6) t = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;   /* (gfxperf9) SubpassData: PS_nr_cl / PS_nr_czl */
            kind[a[0]] = std::make_pair(t, fmt);
            break;
        }
        case 26: kind[a[0]] = std::make_pair((int)VK_DESCRIPTOR_TYPE_SAMPLER, 0u); break;
        case 5341: kind[a[0]] = std::make_pair((int)VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 0u); break;   /* OpTypeAccelerationStructureKHR */
        case 27: kind[a[0]] = std::make_pair((int)VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0u); break;
        case 28: case 29: elem[a[0]] = a[1]; break;                 /* arrays */
        case 32: ptr_to[a[0]] = a[2]; break;                       /* OpTypePointer result sc type */
        case 59: vars.push_back(Var{ a[0], a[1], a[2] }); break;  /* OpVariable type result sc */
        default: break;
        }
        i += wc;
    }
    for (const Var &v : vars) {
        if (v.sc == 1) {   /* Input */
            auto l = location.find(v.id);
            auto nm = names.find(v.id);
            if (l != location.end() && nm != names.end()) inputs.push_back(std::make_pair(nm->second, l->second));
            continue;
        }
        auto b = binding.find(v.id);
        if (b == binding.end()) continue;
        uint32_t t = ptr_to.count(v.type) ? ptr_to[v.type] : 0;
        while (elem.count(t)) t = elem[t];
        Bind bd = { b->second, VK_DESCRIPTOR_TYPE_MAX_ENUM, 0 };
        if (v.sc == 12) bd.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        else if (v.sc == 2)
            bd.type = std::find(bufblock.begin(), bufblock.end(), t) != bufblock.end() ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                                                                                    : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        else if (kind.count(t)) { bd.type = (VkDescriptorType)kind[t].first; bd.fmt = kind[t].second; }
        else continue;
        binds.push_back(bd);
    }
    return true;
}

/* Storage images of a fragment shader (the ordered views) get the Coherent decoration: D3D's
 * rasterizer-ordered views are coherent between the ordered invocations, DXC's SPIR-V is not
 * (without it a later draw's interlocked read can see a stale cached value). */
static void spv_coherent_images(std::vector<uint32_t> &w)
{
    if (w.size() < 5) return;
    std::unordered_map<uint32_t, uint32_t> ptr_to;
    std::vector<uint32_t> storage_imgs, vars;
    std::unordered_map<uint32_t, uint32_t> var_type, bind_of;
    size_t first_dec = 0;
    for (size_t i = 5; i < w.size();) {
        uint32_t op = w[i] & 0xFFFFu, wc = w[i] >> 16;
        if (!wc || i + wc > w.size()) return;
        const uint32_t *a = &w[i + 1];
        if (op == 71 && !first_dec) first_dec = i;
        if (op == 25 && a[6] == 2 && a[2] != 5 && a[2] != 6) storage_imgs.push_back(a[0]);   /* (gfxperf9: not SubpassData) */
        if (op == 32) ptr_to[a[0]] = a[2];
        if (op == 59 && a[2] == 0) { vars.push_back(a[1]); var_type[a[1]] = a[0]; }
        if (op == 71 && wc >= 4 && a[1] == 33u) bind_of[a[0]] = a[2];   /* OpDecorate %v Binding n */
        i += wc;
    }
    if (!first_dec) return;
    std::vector<uint32_t> ins;
    for (uint32_t v : vars) {
        uint32_t t = ptr_to.count(var_type[v]) ? ptr_to[var_type[v]] : 0;
        if (std::find(storage_imgs.begin(), storage_imgs.end(), t) == storage_imgs.end()) continue;
        /* (not the ray-tracing penumbra history, u7 / u8: never read and written by the same draw
         * at one pixel in order, a cached access is enough) */
        if (bind_of.count(v) && (bind_of[v] == 48u + 7u || bind_of[v] == 48u + 8u)) continue;
        ins.push_back((3u << 16) | 71u);   /* OpDecorate %v Coherent */
        ins.push_back(v);
        ins.push_back(23u);
    }
    w.insert(w.begin() + (long)first_dec, ins.begin(), ins.end());
}

/* (gfxperf7, docs/NATIVE-RENDER.md "GPU throughput 6") the 32-bit NVIDIA Vulkan driver's pipeline compiler
 * leaves the calling thread's x87 control word at round toward zero (0x027F -> 0x0E7F; MXCSR keeps its
 * mode).  Pipelines are made lazily, also on the EE thread inside the kernel step, and the i686 UCRT's
 * double libm (the game's Sin / Cos / Tan / Atan wrappers, src/crt/crt_math.c) runs on the x87 there:
 * the town's camera matrices then came out 1-3 ulp off (Vulkan i686 only; D3D11 and x64 never touch
 * the x87).  FpuKeep restores the caller's x87 control word and MXCSR controls around those driver
 * calls; RG_VK_FPU_KEEP=0 = as before (measurement).  No-op off i686. */
struct FpuKeep {
#if defined(__i386__) || defined(_M_IX86)
    /* (gfxperf8) the same, through nr_fpukeep.h (one helper for every guarded driver call; RG_FPU_KEEP_LOG) */
    nr_fpukeep k;
    explicit FpuKeep(const char *what = "vk create") : k(nr_fpukeep_enter(what)) {}
    ~FpuKeep() { nr_fpukeep_leave(&k); }
#else
    explicit FpuKeep(const char * = NULL) {}   /* (gfxperf8) named call sites; nothing to keep off i686 */
#endif
};

/* (gfxperf7, measurement with RG_VK_DRAWLOG) a driver call that leaves MXCSR (i686: | x87 control word << 16) changed */
#define DL_MX0 const unsigned dl_mx0_ = drawlog_f ? dl_csr() : 0u
#define DL_MX1(what) do { if (drawlog_f && dl_csr() != dl_mx0_) fprintf(drawlog_f, "mxcsr %08x -> %08x after %s (draw %llu)\n", dl_mx0_, dl_csr(), what, (unsigned long long)drawlog_n); } while (0)

struct Buf {
    VkBuffer b = VK_NULL_HANDLE;
    VmaAllocation a = NULL;
    uint8_t *map = NULL;
    VkDeviceSize size = 0;
    VkBufferView view = VK_NULL_HANDLE;   /* R32_UINT texel view (when made) */
};

struct Shader {
    VkShaderModule m = VK_NULL_HANDLE;
    VkShaderStageFlagBits stage = VK_SHADER_STAGE_VERTEX_BIT;
    const char *entry = "";
    std::vector<Bind> binds;
    std::vector<std::pair<std::string, uint32_t>> inputs;
    uint32_t input_loc(const char *sem) const
    {
        std::string want = std::string("in.var.") + sem;
        for (const auto &p : inputs) if (p.first == want) return p.second;
        return ~0u;
    }
};

struct Prog {
    const Shader *vs = NULL, *ps = NULL, *cs = NULL;
    const Shader *gs = NULL;   /* the VU clipper (nr_draw.hlsl GS_nr), prog_gs */
    std::vector<Bind> binds;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkPipelineLayout pl = VK_NULL_HANDLE;
    VkPipeline comp = VK_NULL_HANDLE;
};

/* fixed-function state of a graphics pipeline (all bytes significant: zero-initialised) */
struct GKey {
    const Prog *p;
    uint32_t cf, df;          /* colour / depth attachment formats (VK_FORMAT_UNDEFINED: none) */
    uint8_t vin;              /* 0 none, 1 native mesh (28-byte vertices), 2 immediate (GpuImVtx) */
    uint8_t blend, sb, db, op, cmask;
    uint8_t cull;             /* 0 none, 1 front (D3D clockwise), 2 back */
    uint8_t zt, zw, zf;       /* depth test, write, VkCompareOp */
    uint8_t clamp;            /* depth clamp (D3D DepthClipEnable FALSE) */
    int8_t bias;              /* constant depth bias */
    uint8_t brep;             /* 1: bias in the float representation (no depth attachment, VK_EXT_depth_bias_control) */
    uint8_t pad[1];
};

struct Target {
    int used = 0;
    int depth = 0;
    int dsv = 0;              /* depth: a D32 depth attachment (not an ordered view) */
    int w = 0, h = 0;         /* native */
    int sc = 0;               /* (lane alistex) the internal resolution it was made at */
    VkImage img = VK_NULL_HANDLE;
    VmaAllocation al = NULL;
    VkFormat fmt = VK_FORMAT_UNDEFINED;
    VkImageView view = VK_NULL_HANDLE;   /* attachment / sampled */
    VkImageView uv = VK_NULL_HANDLE;     /* storage: colour R32_UINT, depth (ordered) R32_SFLOAT */
    VkImage snap = VK_NULL_HANDLE;       /* colour snapshot (tex_snap) */
    VmaAllocation snap_al = NULL;
    VkImageView snap_view = VK_NULL_HANDLE;
};

struct Img {
    VkImage i = VK_NULL_HANDLE;
    VmaAllocation a = NULL;
    VkImageView v = VK_NULL_HANDLE, uv = VK_NULL_HANDLE;
    VkFormat fmt = VK_FORMAT_UNDEFINED;
    int w = 0, h = 0;
};

/* a destruction deferred until the command buffer that may use it completed */
struct Del {
    VkBuffer b = VK_NULL_HANDLE;
    VkImage i = VK_NULL_HANDLE;
    VmaAllocation a = NULL;
    VkImageView v[3] = { VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkBufferView bv = VK_NULL_HANDLE;
    VkAccelerationStructureKHR as = VK_NULL_HANDLE;   /* ray tracing (docs/RAYTRACING.md) */
};

struct Slot {
    VkBuffer buf;
    VkDeviceSize off, range;
    VkBufferView bv;
    VkImageView iv;
    VkSampler smp;
    VkAccelerationStructureKHR as;
};

/* submissions in flight before the CPU waits for the oldest (with interpolated presentation
 * the GS worker submits ~10 times a field: 6 made it wait for the GPU, 19 % of its samples) */
static const int NSUB = 16;

class VkBackend : public GpuBackend {
public:
    int scale = 1;
    char devname[192] = "vulkan";
    VkInstance inst = VK_NULL_HANDLE;
    PFN_vkGetInstanceProcAddr layer_gipa = NULL, loader_gipa = NULL;   /* $RG_VK_LAYER_DLL (vkl) */
    VkDebugUtilsMessengerEXT dbg = VK_NULL_HANDLE;
    VkPhysicalDevice pd = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t qf = 0;
    VmaAllocator vma = NULL;
    VkPhysicalDeviceLimits lim = {};
    bool rov_ok = false, zrov_ok = false;
    /* ordered-depth draws: the rasterizer bias D3D11 applies to SV_Position.z without a depth view
     * (2^(e - 23) units, as for a float buffer); 0 = none (no VK_EXT_depth_bias_control) */
    int zrov_brep = 0;
    /* without the extension: a D32 attachment that is neither tested nor written, bound only so
     * the rasterizer computes the bias in the float representation (one per target size) */
    int zrov_bias_att = 0;
    std::map<std::pair<int, int>, Img> zbias_img;
    VkPipelineCache pcache = VK_NULL_HANDLE;

    /* ---- submissions ---- */
    /* GPU profile ($RG_GPU_PROFILE=1): a timestamp pair per event, both in one submission */
    enum { PQ_MAX = 4096 };
    struct PEv { int cat; uint32_t q0, q1; double px; uint32_t fr; };   /* (rtperf: fr the game frame being recorded) */
    struct Sub {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cb = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        bool busy = false;
        uint64_t serial = 0;
        std::vector<Del> dels;
        VkQueryPool qp = VK_NULL_HANDLE;   /* timestamps (profile) */
        uint32_t qn = 0;
        std::vector<PEv> ev;
        VkQueryPool gq = VK_NULL_HANDLE;   /* (gfxperf) $RG_VK_GPUTIME=1: the submission's first and last timestamp */
    } subs[NSUB];
    /* (gfxperf, measurement) $RG_VK_GPUTIME=1: GPU time of the run as the union of the submissions'
     * [first, last] timestamp intervals (idle between submissions excluded, stalls inside included),
     * printed at exit */
    bool gput = false;
    std::vector<std::pair<uint64_t, uint64_t>> gput_iv;
    int ci = 0;               /* the sub recording (or next to record) */
    bool recording = false;
    uint64_t serial_next = 1;
    bool dirty = false;       /* a write since the last barrier */
    bool dirty_other = false; /* (gfxperf) ... by something other than a draw or an image transfer ($RG_VK_GFXBAR) */
    bool dirty_gfx = false;   /* ... by draws */
    bool dirty_ximg = false;  /* ... by image transfers (copies, clears) */
    bool dirty_cimg = false;  /* ... by dispatches writing images only (texture decodes) */
    bool dirty_cbuf = false;  /* (gfxperf4) ... by other dispatches (buffers and / or images; $RG_VK_CBAR bit 1) */
    bool dirty_xbuf = false;  /* (gfxperf4) ... by the buffer copies of a transfer batch ($RG_VK_CBAR bit 4) */
    int gfxbar = -1;
    /* (gfxperf4, docs/NATIVE-RENDER.md "GPU throughput 4") $RG_VK_CBAR bits (default 15 since gfxperf6, 7 = gfxperf4's; 0 = as before):
     * 1 a dispatch's writes are its own kind (a compute dispatch next: a compute barrier), 2 the
     * barrier after CLUT uploads waits only for the uploads, before compute and transfers (the CLUT
     * buffer's only readers), 4 a transfer batch's buffer copies before its dispatch: a transfer ->
     * compute barrier; 8 (gfxperf6, "GPU throughput 5") the local-memory snapshot copy (snap_copy) and
     * the transfer batch's copies: a transfer barrier (kind 6), and the snapshot copy counts as a
     * transfer write (the next draws take the draw barrier) */
    int cbar = -1;
    int gfxbar_bits() { if (gfxbar < 0) { const char *e = getenv("RG_VK_GFXBAR"); gfxbar = e ? atoi(e) : 7; } return gfxbar; }
    int cbar_bits() { if (cbar < 0) { const char *e = getenv("RG_VK_CBAR"); cbar = e ? atoi(e) : 15; } return cbar; }

    /* ---- upload ring (host visible, coherent) ---- */
    Buf ring;
    VkDeviceSize ring_head = 0;

    /* ---- the local-memory mirror and helpers ---- */
    Buf clut, clut_rb;   /* (gsm stage B: no local-memory image; the store is st) */
    Buf snapb[SNAP_SLOTS];
    uint64_t snap_serial[SNAP_SLOTS] = {};
    int snap_next = 0;

    /* ---- dummies for unbound slots (D3D: reads 0) ---- */
    Buf dummy_buf;
    Img dummy_rgba, dummy_r32f;
    VkSampler smp_lin = VK_NULL_HANDLE;
    VkSampler smp_nr[2][2][2] = {};
    /* graphics.anisotropic: [log2(degree) - 1][clamp u][clamp v]; NULL without the
     * samplerAnisotropy feature (the plain bilinear sampler then) */
    VkSampler smp_nr_an[4][2][2] = {};
    bool aniso_ok = false;
    float aniso_max = 16.0f;

    /* ---- shaders, programs, pipelines ---- */
    Shader sh_vs_quad, sh_ps_copy_depth, sh_ps_resample, sh_ps_fxaa, sh_ps_sharpen, sh_ps_final, sh_vs_nr, sh_vs_im, sh_ps_nr,
        sh_ps_nr_z, sh_ps_nr_c, sh_ps_nr_cz, sh_gs_nr;
    Shader sh_ps_copy_color;   /* (emufinal tex) target copies as draws (copy_draw) */
    Shader sh_ps_st_load_color, sh_ps_st_load_depth, sh_ps_st_load_depth_rt, sh_ps_st_display, sh_cs_st_decode, sh_cs_st_pal, sh_cs_st_wb_color, sh_cs_st_wb_depth, sh_cs_st_copy, sh_cs_st_compose, sh_cs_st_read, sh_cs_st_scatter;   /* (gsm stage B) the store */
    Buf st, st_out, st_rb;   /* (gsm stage B) the store buffer (t12 / u6), its read-back chunk (u7) and host copy */
    enum { ST_OUT = 1u << 20 };
    uint64_t n_st_put = 0, n_st_put_bytes = 0;
    Shader sh_ps_nr_cl, sh_ps_nr_czl;   /* (gfxperf9) $RG_VK_CLR: PS_nr_c / PS_nr_cz reading the colour as an input attachment */
    /* (lane vkdirect 2026-11-14) graphics.pipeline = direct (docs/NATIVE-VULKAN.md "Direct pipeline"):
     * PS_nr_zd = NR_ZDSV (depth through a D32 attachment, fixed-function test and write, the value the
     * ordered view would hold as the shader's depth output), PS_nr_d / PS_nr_dzd = NR_DIRECT (premultiplied
     * source term, one fixed-function destination factor).  vkd: $RG_VK_DIRECT 1 (default) on, 0 = the
     * mode stays exact, 2 ("legacy") = the 2026-11-13 try, a control (direct-mode draws through the exact
     * shaders: a wrong picture).  vkd_now: the last draw came in direct mode (new depth targets are D32) */
    Shader sh_ps_nr_zd, sh_ps_nr_d, sh_ps_nr_dzd;
    /* (lane imclear) $RG_NR_ZCULL bit 1: immediates on the depth attachment without a depth output (PS_nr_ze / _dze);
     * $RG_NR_IMLEAN: the lean immediate variants [mask n s g t b][0 plain, 1 zd, 2 d, 3 dzd, 4 ze, 5 dze] (as nr_d3d11.cpp) */
    Shader sh_ps_nr_ze, sh_ps_nr_dze, sh_ps_nri[5][6];
    int imlean_vk = -1, zcull_vk = -1;
    uint64_t n_imlean_vk[5] = {}, n_zcull_vk = 0;
    int vkd = 0;
    bool vkd_now = false;
    Buf zconv;   /* zlay: a depth target's values between its two layouts */
    /* [0] direct immediates, [1] second draws, [2] drawn twice, [3] depth targets made attachments,
     * [4] made ordered views, [5] other draws on a depth attachment in direct mode, [6] depth sampled
     * while attached (a copy first) */
    uint64_t n_vkd[8] = {};
    /* $RG_VK_DKEEP (default 1): a direct-mode draw without a depth target into the colour target of the
     * running instance keeps that instance's depth attachment (never tested or written by it) instead of
     * ending the instance: n_vkd[7].  rp_zatt: the running instance's depth attachment when it is a depth
     * target's D32 view */
    int dkeep_on = -1;
    VkImageView rp_zatt = VK_NULL_HANDLE;
    Img zsamp;   /* [6]: the copy sampled */
    Shader sh_vs_nr_rt, sh_gs_nr_rt, sh_ps_nr_rt, sh_ps_nr_zrt, sh_ps_nr_rtez, sh_ps_nr_rtzp;   /* (rtperf: rtez, rtzp) */
    int rt_zpre = 0;   /* (rtperf) $RG_RT_ZPRE=1: a receiver on the depth attachment (graphics.pipeline direct) draws twice: depth only (its discards, no
                        * colour), then shaded with depth EQUAL, no write and early tests -- the rays, history and GI work only for the fragment
                        * the depth test keeps (not for hidden ones).  Approximate (docs/RAYTRACING.md "RT14p"); 2 = only with GI on (where it pays);
                        * 0 = one pass (default) */
    uint64_t rt_zpre_n = 0;
    Shader sh_cs_rtgi;
    Shader sh_cs_rtgif;   /* (rt13c) the GI history's a-trous pass after a camera cut (nr_draw.hlsl CS_rtgif) */   /* (rtnext) the half-resolution GI pass (nr_draw.hlsl CS_rtgi) */
    bool gs_ok = false;   /* geometryShader: meshes with the VU clipper through GS_nr */
    std::map<std::pair<const Shader *, const Shader *>, Prog *> progs;
    std::map<const Shader *, Prog *> progs_gs;   /* VS_nr + GS_nr + this pixel shader */
    std::map<const Shader *, Prog *> progs_gs_rt;   /* VS_nr_rt + GS_nr_rt + this pixel shader */
    /* (gfxquick) graphics pipelines by the key's bytes (keys are built from key0's memset: no
     * stray padding) + the last key looked up; RG_VK_PIPEKEY=0 = no last-key shortcut */
    struct GKeyHash {
        size_t operator()(const GKey &k) const
        {
            const unsigned char *b = (const unsigned char *)&k;
            uint32_t h = 2166136261u;
            for (size_t i = 0; i < sizeof k; i++) h = (h ^ b[i]) * 16777619u;
            return (size_t)h;
        }
    };
    struct GKeyEq {
        bool operator()(const GKey &a, const GKey &b) const { return memcmp(&a, &b, sizeof a) == 0; }
    };
    std::unordered_map<GKey, VkPipeline, GKeyHash, GKeyEq> gpipes;
    GKey gp_last_key;
    VkPipeline gp_last = VK_NULL_HANDLE;
    int gp_last_ok = 0;
    /* (gfxquick) the pipeline cache kept in a file ($RG_VK_PIPECACHE_FILE, set by rg-game beside
     * the settings file; $RG_VK_PIPECACHE=0 = off): docs/NATIVE-VULKAN.md "Pipeline cache file" */
    std::string pc_path;
    uint8_t pc_uuid[VK_UUID_SIZE] = {};
    uint32_t pc_vendor = 0, pc_device = 0;
    size_t pc_loaded = 0;        /* bytes handed to vkCreatePipelineCache */
    int pc_state = 0;            /* 0 none, 1 loaded, 2 no file, 3 rejected (header / checksum / size) */
    uint64_t pc_n = 0, pc_hit = 0, pc_lookup = 0, pc_short = 0;   /* graphics pipelines created, of them cache hits; lookups, last-key hits */
    double pc_ms = 0;            /* CPU ms in vkCreateGraphicsPipelines */
    uint64_t pc_n_saved = 0;     /* pc_n - pc_hit at the last save */
    enum { PC_CAP = 64u << 20 };
    static uint32_t pc_sum(const uint8_t *b, size_t n)
    {
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
        return h;
    }
    /* file = "RGVKPC1\0", u32 payload size, u32 FNV-1a of the payload, payload (the driver's cache
     * data: its header must name this device and driver build) */
    void pc_load(std::vector<uint8_t> &out)
    {
        out.clear();
        pc_state = 2;
        FILE *f = fopen(pc_path.c_str(), "rb");
        if (!f) return;
        pc_state = 3;
        uint8_t hd[16];
        uint32_t n = 0, sum = 0;
        if (fread(hd, 1, 16, f) == 16 && memcmp(hd, "RGVKPC1", 8) == 0) {
            memcpy(&n, hd + 8, 4);
            memcpy(&sum, hd + 12, 4);
            if (n >= 32 && n <= (uint32_t)PC_CAP) {
                out.resize(n);
                uint8_t extra;
                if (fread(out.data(), 1, n, f) != n || fread(&extra, 1, 1, f) != 0 || pc_sum(out.data(), n) != sum) out.clear();
            }
        }
        fclose(f);
        if (out.size() >= 32) {
            uint32_t h[4];
            memcpy(h, out.data(), 16);
            if (h[0] != 32 || h[1] != (uint32_t)VK_PIPELINE_CACHE_HEADER_VERSION_ONE || h[2] != pc_vendor || h[3] != pc_device ||
                memcmp(out.data() + 16, pc_uuid, VK_UUID_SIZE) != 0)
                out.clear();
        }
        if (!out.empty()) pc_state = 1;
    }
    /* to a temporary file, then renamed over the old one */
    size_t pc_save()
    {
        if (pc_path.empty() || !pcache) return 0;
        size_t n = 0;
        if (vkGetPipelineCacheData(dev, pcache, &n, NULL) != VK_SUCCESS || n < 32 || n > (size_t)PC_CAP) return 0;
        std::vector<uint8_t> d(n);
        if (vkGetPipelineCacheData(dev, pcache, &n, d.data()) != VK_SUCCESS || n < 32) return 0;
        std::string tmp = pc_path + ".tmp";
        FILE *f = fopen(tmp.c_str(), "wb");
        if (!f) return 0;
        uint8_t hd[16];
        uint32_t n32 = (uint32_t)n, sum = pc_sum(d.data(), n);
        memcpy(hd, "RGVKPC1", 8);
        memcpy(hd + 8, &n32, 4);
        memcpy(hd + 12, &sum, 4);
        bool ok = fwrite(hd, 1, 16, f) == 16 && fwrite(d.data(), 1, n, f) == n;
        ok = fclose(f) == 0 && ok;
#ifdef _WIN32
        if (ok) ok = MoveFileExA(tmp.c_str(), pc_path.c_str(), 1 /* MOVEFILE_REPLACE_EXISTING */) != 0;
#else
        if (ok) ok = rename(tmp.c_str(), pc_path.c_str()) == 0;
#endif
        if (!ok) { remove(tmp.c_str()); return 0; }
        pc_n_saved = pc_n - pc_hit;
        return n;
    }

    Slot slots[B_N];

    std::vector<Target> targets;
    std::vector<Target> rt_pool;
    int rt_pool_on = -1;
    /* bounded by bytes as nr_d3d11.cpp ($RG_GPU_RT_POOL_MB, default 512): 24 entries missed
     * several times a field with interpolated presentation (allocations + VMA frees) */
    int64_t rt_pool_cap = -1, rt_pool_bytes = 0;
    int64_t rt_bytes(const Target &t) const
    {
        int64_t b = (int64_t)t.w * scale * t.h * scale * 4;
        return b + (t.snap ? b : 0);
    }
    bool destroying = false;

    /* ---- rendering instance ---- */
    bool in_rp = false;
    struct RpKey { VkImageView c, d; int w, h, noatt; } rp = {};
    VkPipeline bound_pipe = VK_NULL_HANDLE;

    /* ---- display / post ---- */
    Img disp;
    Img post[3];
    Buf out_rb;           /* read-back of the display / post output */

    /* ---- zero-copy presentation (docs/NATIVE-VULKAN.md "Presentation") ----
     * The window's renderer shares this device (vk_present_device): display / display_post with
     * out == NULL copy the frame into one of two images (they only grow; the frame is the top-left
     * w x h), left in SHADER_READ_ONLY_OPTIMAL, and shared_out() returns its gpu_vk_frame.  The
     * presenter's acquire waits on the timeline semaphore (every submission signals its serial)
     * and marks the slot busy; release (after the presenter's GPU work read it) frees it. */
    bool surf_ok = false;          /* the instance has VK_KHR_surface + a window-system surface */
    bool pres_ok = false;          /* + swapchain extension, a second queue, timeline semaphores */
    uint32_t qi = 0;               /* the backend's queue index in qf (1 with a presenter) */
    VkSemaphore tl = VK_NULL_HANDLE;
    struct PSlot {
        Img img;
        std::atomic<int> st{ 0 };  /* 0 free, 1 handed to the presenter, 2 the presenter draws it */
        uint64_t serial = 0;       /* the submission that wrote it */
        gpu_vk_frame fr = {};
        VkBackend *be = NULL;
    } ps[2];
    int ps_cur = 0;
    void *ps_last = NULL;
    uint64_t ps_count = 0;
    struct Retired { Img img; uint64_t at; };
    std::vector<Retired> ps_retired;   /* grown-out slot images (the presenter may still wrap them) */
    /* ---- pipelined read-back (gpu_config.readback_lag, as nr_d3d11.cpp) ---- */
    bool lag = false;
    struct LagSlot { Buf b; int w = 0, h = 0; bool pending = false; uint64_t serial = 0; } lagq[2];
    int lag_cur = 0;
    /* ---- GPU profile ---- */
    bool prof = false;
    float ts_period_ns = 1.0f;
    enum { PC_DECODE = 32, PC_WB, PC_LOAD, PC_DISPLAY, PC_SNAP, PC_NR, PC_RT, PC_RTR, PC_STPUT, PC_STRD, PC_RTGI, PC_RTF, PC_N,   /* (perf lane: store put / read) */
           PC_RTB = PC_N, PC_RTD, PC_RTT, PC_NSUB };   /* (rtperf) the GI pass, the a-trous filter; parts of PC_RT (not in the total): map BLAS, characters, TLAS */
    struct PfAcc { double tot = 0.0, rt = 0.0; };
    std::map<uint32_t, PfAcc> pf_acc;   /* (rtperf) GPU ms per game frame (the record frame current when the work was recorded): all, ray tracing */
    uint32_t pf_frame = 0;
    double p_ms[64] = {}, p_px[64] = {};
    uint64_t p_n[64] = {};
    uint64_t disp_q0 = ~0ull;      /* display(): compose + copy, ended in the read-back / share */

    /* $RG_VK_STATS=1: counters printed at exit (measurement) */
    enum { ST_SUBMIT, ST_WAIT, ST_WRAP, ST_BARRIER, ST_RP, ST_DRAW, ST_DISPATCH, ST_PIPE, ST_GFXBAR, ST_XBAR, ST_CBAR, ST_KBAR, ST_UBAR, ST_N };
    uint64_t st_n[ST_N] = {};
    /* RG_VK_STATS=1: where rendering instances end (source line of the pre_op / end_rp that
     * ended an open one; line 0: begin_rp with other attachments) */
    std::map<int, uint64_t> st_break;
    void rp_break(int line) { if (in_rp) { st_break[line]++; rp_brk_line = line; } }
    int meas_noclear = -1;
    int st_on = -1;   /* (RG_VK_STATS=1) */
    std::map<int, uint64_t> st_resume;   /* (gfxperf2) instances begun on the attachments of the one a break at line ended */
    int rp_brk_line = -1;
    /* (gfxperf2, RG_VK_STATS) attachment switches between native draws: [0] the same colour target
     * between its ordered view and its attachment, [1] the same colour target, another depth
     * attachment, [2] another colour target, [3] other; [4] of [2]: back to the target before */
    uint64_t st_sw[5] = {};
    std::map<std::string, uint64_t> st_pp;
    int rp_ct = -1, rp_ct_prev = -1, rp_next_ct = -1;
    bool rp_crov = false, rp_next_crov = false;
    /* (gfxperf9, docs/NATIVE-RENDER.md "GPU throughput 8") $RG_VK_CLR: ordered-view immediate draws (g.crov: the
     * GS saturating blend As > 0x80 and the other back-end states) read the colour target as an input attachment
     * of the rendering instance it is already the attachment of (VK_KHR_dynamic_rendering_local_read) instead of
     * switching the target to its ordered view (a new rendering instance each way).  0 = the old path (the
     * extension is not even enabled); bit 1 on; bit 2 MEASUREMENT ONLY: no barrier between such a draw's reads
     * and a later draw's writes (write after read).  Inside an instance a by-region barrier precedes a draw that
     * reads what an earlier draw of the instance wrote: after any other draw, or when its primitives overlap
     * those of the local-read draws since the last barrier; a draw whose own primitives overlap is cut into
     * groups with a barrier between them (the input attachment does not see the draw's own writes).  Depth stays
     * in its ordered view, interlocked as before (colour + depth draws included). */
    int clr_bits = 0;
    bool clr_ok = false;
    bool clr_dirty = false;   /* the attachment written by another draw since the instance began / the last in-instance barrier */
    bool clr_war = false;     /* a local-read draw since then (its reads before a later draw's writes) */
    float clr_map[6] = {};    /* the GS-window -> pixel mapping of clr_box (cb row 11, viewport) */
    std::vector<float> clr_box, clr_ubox;   /* x0 x1 y0 y1 kind per unit: since the last barrier / of the draw */
    std::vector<uint32_t> clr_ufirst;       /* the draw's units: first vertex */
    std::vector<uint32_t> clr_split;        /* the draw's groups after the first: first vertex (a barrier before each) */
    /* RG_VK_STATS: [0] local-read draws, barriers before one [1] after another draw, [2] overlap with earlier
     * local-read draws, [3] another mapping; [4] inside one (a split); [5] before another draw (write after read) */
    uint64_t clr_n[6] = {};
    VkBackend() { memset(slots, 0, sizeof slots); }

    /* ======================================================== setup */
    static VKAPI_ATTR VkBool32 VKAPI_CALL dbg_cb(VkDebugUtilsMessageSeverityFlagBitsEXT sev, VkDebugUtilsMessageTypeFlagsEXT,
                                                 const VkDebugUtilsMessengerCallbackDataEXT *d, void *)
    {
        static int n = 0;
        if (n < 400 && (sev & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT))) {
            fprintf(stderr, "vk validation: %s [ %s ] %s\n", (sev & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "error" : "warning",
                    d->pMessageIdName ? d->pMessageIdName : "-", d->pMessage);
            n++;
        }
        return VK_FALSE;
    }

    bool init(const gpu_config *cfg, int s, char *err, size_t cap)
    {
        NR_FPU_KEEP("vk init");   /* (gfxperf8) loader, instance, device, VMA, start-up shaders */
        scale = s;
        if (volkInitialize() != VK_SUCCESS) {
            snprintf(err, cap, "Vulkan loader not found");
            return false;
        }
        if (volkGetInstanceVersion() < VK_API_VERSION_1_3) {
            snprintf(err, cap, "Vulkan 1.3 instance not available");
            return false;
        }
        const char *ve = getenv("RG_VK_VALIDATE");
        bool validate = ve && ve[0] == '1';
        std::vector<const char *> layers, iexts;
        if (validate) {
            uint32_t n = 0;
            vkEnumerateInstanceLayerProperties(&n, NULL);
            std::vector<VkLayerProperties> lp(n);
            vkEnumerateInstanceLayerProperties(&n, lp.data());
            for (auto &l : lp)
                if (!strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) layers.push_back("VK_LAYER_KHRONOS_validation");
            const char *ld = getenv("RG_VK_LAYER_DLL");
            if (layers.empty() && ld && *ld) {
                layer_gipa = vkl::load(ld);
                if (layer_gipa) fprintf(stderr, "rg vulkan: validation layer loaded by the backend (%s)\n", ld);
                else fprintf(stderr, "rg vulkan: RG_VK_LAYER_DLL=%s: not a layer library\n", ld);
            }
            if (layers.empty() && !layer_gipa)
                fprintf(stderr, "rg vulkan: RG_VK_VALIDATE=1 but VK_LAYER_KHRONOS_validation is not installed\n");
            else iexts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        {
            /* zero-copy presentation (docs/NATIVE-VULKAN.md "Presentation"): the window's renderer
             * creates its surface on this instance, so it gets the window-system surface extensions
             * the loader has (names only: no platform header; $RG_VK_PRESENT=0 = read-back only) */
            const char *pe = getenv("RG_VK_PRESENT");
            if (!(pe && pe[0] == '0')) {
                uint32_t n = 0;
                vkEnumerateInstanceExtensionProperties(NULL, &n, NULL);
                std::vector<VkExtensionProperties> ip(n);
                vkEnumerateInstanceExtensionProperties(NULL, &n, ip.data());
                static const char *const surf[] = { "VK_KHR_surface", "VK_KHR_win32_surface", "VK_KHR_xlib_surface",
                                                    "VK_KHR_xcb_surface", "VK_KHR_wayland_surface" };
                bool khr_surface = false;
                int nplat = 0;
                for (const char *x : surf)
                    for (auto &e : ip)
                        if (!strcmp(e.extensionName, x)) {
                            iexts.push_back(x);
                            if (x == surf[0]) khr_surface = true;
                            else nplat++;
                            break;
                        }
                surf_ok = khr_surface && nplat > 0;
            }
        }
        VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
        app.pApplicationName = "rg-game";
        app.pEngineName = "rg native renderer";
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        ici.pApplicationInfo = &app;
        ici.enabledLayerCount = (uint32_t)layers.size();
        ici.ppEnabledLayerNames = layers.data();
        ici.enabledExtensionCount = (uint32_t)iexts.size();
        ici.ppEnabledExtensionNames = iexts.data();
        VkResult r;
        vkl::InstanceLink il = { NULL, vkGetInstanceProcAddr, NULL };
        vkl::InstanceCreateInfo lci[2] = {};
        VkValidationFeaturesEXT vfeat = { VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT };
        static const VkValidationFeatureEnableEXT vsync_val[] = { VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT };
        if (layer_gipa || !layers.empty()) {
            /* $RG_VK_VALIDATE_SYNC=1: synchronization validation too (hazards between commands) */
            const char *vs = getenv("RG_VK_VALIDATE_SYNC");
            if (vs && vs[0] == '1') {
                vfeat.enabledValidationFeatureCount = 1;
                vfeat.pEnabledValidationFeatures = vsync_val;
            }
            vfeat.pNext = ici.pNext;
            ici.pNext = &vfeat;
        }
        if (layer_gipa) {
            /* the layer in front of the loader (vkl above) */
            loader_gipa = vkGetInstanceProcAddr;
            lci[0].sType = lci[1].sType = VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO;
            lci[0].function = vkl::LINK_INFO;
            lci[0].u.link = &il;
            lci[0].pNext = &lci[1];
            lci[1].function = vkl::DATA_CALLBACK;
            lci[1].u.set_data = vkl::set_instance_data;
            lci[1].pNext = ici.pNext;
            ici.pNext = &lci[0];
            /* no handle wrapping: the window's renderer calls the driver with this backend's images
             * and semaphores directly (a wrapped handle there crashed in SDL's vkCreateImageView) */
            static const VkValidationFeatureDisableEXT nodis[] = { VK_VALIDATION_FEATURE_DISABLE_UNIQUE_HANDLES_EXT };
            vfeat.disabledValidationFeatureCount = 1;
            vfeat.pDisabledValidationFeatures = nodis;
            PFN_vkCreateInstance ci = (PFN_vkCreateInstance)layer_gipa(VK_NULL_HANDLE, "vkCreateInstance");
            r = ci ? ci(&ici, NULL, &inst) : VK_ERROR_INITIALIZATION_FAILED;
            if (r == VK_SUCCESS) vkGetInstanceProcAddr = layer_gipa;   /* volk loads the rest through the layer */
        } else {
            NR_FPU_KEEP("vkCreateInstance");   /* (gfxperf8) */
            r = vkCreateInstance(&ici, NULL, &inst);
        }
        if (r != VK_SUCCESS) {
            snprintf(err, cap, "vkCreateInstance failed (%d)", (int)r);
            return false;
        }
        volkLoadInstance(inst);
        if ((!layers.empty() || layer_gipa) && vkCreateDebugUtilsMessengerEXT) {
            VkDebugUtilsMessengerCreateInfoEXT dc = { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
            dc.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            dc.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                             VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            dc.pfnUserCallback = dbg_cb;
            vkCreateDebugUtilsMessengerEXT(inst, &dc, NULL, &dbg);
        }
        /* the device: $RG_VK_DEVICE=N, else the first discrete GPU, else the first with 1.3 */
        uint32_t npd = 0;
        { NR_FPU_KEEP("vkEnumeratePhysicalDevices"); vkEnumeratePhysicalDevices(inst, &npd, NULL); }   /* (gfxperf8; loads the ICD) */
        std::vector<VkPhysicalDevice> pds(npd);
        vkEnumeratePhysicalDevices(inst, &npd, pds.data());
        int pick = -1;
        const char *de = getenv("RG_VK_DEVICE");
        for (int pass = 0; pass < 3 && pick < 0; pass++)
            for (uint32_t i = 0; i < npd && pick < 0; i++) {
                VkPhysicalDeviceProperties p;
                vkGetPhysicalDeviceProperties(pds[i], &p);
                if (p.apiVersion < VK_API_VERSION_1_3) continue;
                if (pass == 0 && de && *de && atoi(de) == (int)i) pick = (int)i;
                if (pass == 1 && !(de && *de) && p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) pick = (int)i;
                if (pass == 2 && !(de && *de) && !cfg->warp) pick = (int)i;
                if (pass == 2 && cfg->warp && p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) pick = (int)i;
            }
        if (pick < 0) {
            snprintf(err, cap, "no Vulkan 1.3 device%s", cfg->warp ? " (CPU type for RG_GPU=warp)" : "");
            return false;
        }
        pd = pds[pick];
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(pd, &props);
        lim = props.limits;
        memcpy(pc_uuid, props.pipelineCacheUUID, VK_UUID_SIZE);   /* (gfxquick) */
        pc_vendor = props.vendorID;
        pc_device = props.deviceID;
        /* extensions */
        uint32_t nx = 0;
        vkEnumerateDeviceExtensionProperties(pd, NULL, &nx, NULL);
        std::vector<VkExtensionProperties> xp(nx);
        vkEnumerateDeviceExtensionProperties(pd, NULL, &nx, xp.data());
        auto has_ext = [&](const char *n) {
            for (auto &x : xp) if (!strcmp(x.extensionName, n)) return true;
            return false;
        };
        if (!has_ext(VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) {
            snprintf(err, cap, "%s: no VK_KHR_push_descriptor", props.deviceName);
            return false;
        }
        bool have_il = has_ext(VK_EXT_FRAGMENT_SHADER_INTERLOCK_EXTENSION_NAME);
        /* (gfxperf9) $RG_VK_CLR: local reads of the colour attachment */
        {
            const char *e = getenv("RG_VK_CLR");
            clr_bits = e ? atoi(e) : RG_VK_CLR_DEFAULT;
        }
        const bool have_lr = clr_bits && has_ext(VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME);
        VkPhysicalDeviceDynamicRenderingLocalReadFeaturesKHR flr = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_LOCAL_READ_FEATURES_KHR };
        bool have_dbc = has_ext(VK_EXT_DEPTH_BIAS_CONTROL_EXTENSION_NAME);
        /* graphics.raytracing (docs/RAYTRACING.md): asked for and the device has ray queries */
        const bool have_rt = cfg->raytracing > 0 && has_ext(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
                             has_ext(VK_KHR_RAY_QUERY_EXTENSION_NAME) && has_ext(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        VkPhysicalDeviceAccelerationStructureFeaturesKHR fas = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
        VkPhysicalDeviceRayQueryFeaturesKHR frq = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
        /* features */
        VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT fil = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT };
        VkPhysicalDeviceVulkan13Features f13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        VkPhysicalDeviceVulkan12Features f12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
        VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
        f2.pNext = &f12;
        f12.pNext = &f13;
        VkPhysicalDeviceDepthBiasControlFeaturesEXT fdb = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_BIAS_CONTROL_FEATURES_EXT };
        if (have_il) f13.pNext = &fil;
        if (have_dbc) { fdb.pNext = f13.pNext; f13.pNext = &fdb; }
        if (have_rt) { frq.pNext = f13.pNext; fas.pNext = &frq; f13.pNext = &fas; }
        if (have_lr) { flr.pNext = f13.pNext; f13.pNext = &flr; }   /* (gfxperf9) */
        vkGetPhysicalDeviceFeatures2(pd, &f2);
        if (!f13.dynamicRendering || !f13.shaderDemoteToHelperInvocation || !f2.features.dualSrcBlend || !f2.features.depthClamp) {
            snprintf(err, cap, "%s: missing a required feature (dynamicRendering %d, demote %d, dualSrcBlend %d, depthClamp %d)",
                     props.deviceName, f13.dynamicRendering, f13.shaderDemoteToHelperInvocation, f2.features.dualSrcBlend,
                     f2.features.depthClamp);
            return false;
        }
        rov_ok = !cfg->no_rov && have_il && fil.fragmentShaderPixelInterlock && f2.features.fragmentStoresAndAtomics;
        zrov_ok = rov_ok && !cfg->no_zrov;
        VkPhysicalDeviceFeatures2 en2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
        VkPhysicalDeviceVulkan13Features en13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        VkPhysicalDeviceVulkan12Features en12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
        VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT enil = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT };
        en2.pNext = &en13;
        en13.dynamicRendering = VK_TRUE;
        en13.shaderDemoteToHelperInvocation = VK_TRUE;
        en2.features.dualSrcBlend = VK_TRUE;
        en2.features.depthClamp = VK_TRUE;
        en2.features.fragmentStoresAndAtomics = f2.features.fragmentStoresAndAtomics;
        en2.features.fullDrawIndexUint32 = f2.features.fullDrawIndexUint32;
        /* graphics.anisotropic (optional: without it the setting keeps the bilinear sampler) */
        en2.features.samplerAnisotropy = f2.features.samplerAnisotropy;
        aniso_ok = f2.features.samplerAnisotropy != VK_FALSE;
        aniso_max = props.limits.maxSamplerAnisotropy;
        gs_ok = f2.features.geometryShader != VK_FALSE;
        en2.features.geometryShader = f2.features.geometryShader;
        std::vector<const char *> dx;
        dx.push_back(VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME);
        if (rov_ok) {
            en13.pNext = &enil;
            enil.fragmentShaderPixelInterlock = VK_TRUE;
            dx.push_back(VK_EXT_FRAGMENT_SHADER_INTERLOCK_EXTENSION_NAME);
        }
        VkPhysicalDeviceDynamicRenderingLocalReadFeaturesKHR enlr = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_LOCAL_READ_FEATURES_KHR };
        if (have_lr && rov_ok && flr.dynamicRenderingLocalRead) {
            /* (gfxperf9) $RG_VK_CLR: the ordered-view draws' colour as an input attachment */
            enlr.dynamicRenderingLocalRead = VK_TRUE;
            enlr.pNext = en13.pNext;
            en13.pNext = &enlr;
            dx.push_back(VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME);
            clr_ok = true;
        } else if (clr_bits) {
            fprintf(stderr, "rg vulkan: RG_VK_CLR=%d: %s; the ordered views as before\n", clr_bits,
                    !have_lr ? "no VK_KHR_dynamic_rendering_local_read" : !rov_ok ? "no ordered views" : "no dynamicRenderingLocalRead");
        }
        VkPhysicalDeviceDepthBiasControlFeaturesEXT endb = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_BIAS_CONTROL_FEATURES_EXT };
        {
            /* $RG_VK_ZROV_BIAS (measurement; docs/NATIVE-VULKAN.md "Depth bias"): the rasterizer bias
             * of ordered-depth mesh draws.  off (default): none (the shader's own 2 units only);
             * float: VK_EXT_depth_bias_control's float representation; d32 / d24 / d16: an unused
             * depth attachment of that format sets the representation */
            const char *zb = getenv("RG_VK_ZROV_BIAS");
            if (zrov_ok && zb && !strcmp(zb, "float") && have_dbc && fdb.depthBiasControl && fdb.floatRepresentation) {
                endb.depthBiasControl = VK_TRUE;
                endb.floatRepresentation = VK_TRUE;
                endb.pNext = en13.pNext;
                en13.pNext = &endb;
                dx.push_back(VK_EXT_DEPTH_BIAS_CONTROL_EXTENSION_NAME);
                zrov_brep = 1;
            } else if (zrov_ok && zb && (!strcmp(zb, "d32") || !strcmp(zb, "d24") || !strcmp(zb, "d16"))) {
                zrov_bias_att = 1;
                if (!strcmp(zb, "d24")) zbias_fmt = VK_FORMAT_D24_UNORM_S8_UINT;
                if (!strcmp(zb, "d16")) zbias_fmt = VK_FORMAT_D16_UNORM;
            }
        }
        /* queue: graphics + compute */
        uint32_t nq = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, NULL);
        std::vector<VkQueueFamilyProperties> qp(nq);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qp.data());
        qf = ~0u;
        for (uint32_t i = 0; i < nq && qf == ~0u; i++)
            if ((qp[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) == (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))
                qf = i;
        if (qf == ~0u) {
            snprintf(err, cap, "%s: no graphics+compute queue", props.deviceName);
            return false;
        }
        /* a presenter on this device (the window's SDL renderer, docs/NATIVE-VULKAN.md "Presentation")
         * takes queue 0 of the family and the backend queue 1: a queue is externally synchronised and
         * the two submit from different threads.  Also needs the swapchain extension and timeline
         * semaphores (the presenter waits for a frame on one). */
        pres_ok = surf_ok && has_ext(VK_KHR_SWAPCHAIN_EXTENSION_NAME) && qp[qf].queueCount >= 2 && f12.timelineSemaphore;
        if (pres_ok) {
            dx.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            en12.timelineSemaphore = VK_TRUE;
            en12.pNext = en2.pNext;
            en2.pNext = &en12;
            qi = 1;
        }
        /* ray tracing: acceleration structures + ray queries + buffer device addresses (only when
         * graphics.raytracing asks: the default device is unchanged) */
        VkPhysicalDeviceAccelerationStructureFeaturesKHR enas = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
        VkPhysicalDeviceRayQueryFeaturesKHR enrq = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
        if (cfg->raytracing > 0) {
            if (have_rt && fas.accelerationStructure && frq.rayQuery && f12.bufferDeviceAddress && f2.features.shaderInt64) {
                rt_on = true;
                rt_dbg = cfg->raytracing == 2;
                rt_ao = cfg->raytracing >= 3;   /* (graphics.raytracing "shadows + AO") */
                rt_refl = cfg->raytracing >= 4;   /* (rt5: "shadows + AO + reflections") */
                rt_gi = cfg->rt_gi >= 0 && cfg->rt_gi <= 2 ? cfg->rt_gi : 0;   /* (rtgi) graphics.rt_gi; $RG_RT_GI in rt_params */
                dx.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
                dx.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
                dx.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
                enas.accelerationStructure = VK_TRUE;
                enrq.rayQuery = VK_TRUE;
                en2.features.shaderInt64 = VK_TRUE;   /* RT2b: the candidate loop's 64-bit addresses */
                enas.pNext = &enrq;
                enrq.pNext = en2.pNext;
                en2.pNext = &enas;
                en12.bufferDeviceAddress = VK_TRUE;
                if (!pres_ok) { en12.pNext = en2.pNext; en2.pNext = &en12; }
            } else {
                /* name what is missing (linux64: a GTX 1080 has acceleration structures + RT pipelines, no ray queries) */
                const char *why = !has_ext(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) ? "no VK_KHR_acceleration_structure"
                                  : !has_ext(VK_KHR_RAY_QUERY_EXTENSION_NAME) ? "no VK_KHR_ray_query"
                                  : !has_ext(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) ? "no VK_KHR_deferred_host_operations"
                                  : "a ray-tracing feature is missing";
                fprintf(stderr, "rg gpu: ray tracing unavailable on %s (%d-bit driver: %s); off\n", props.deviceName,
                        (int)(sizeof(void *) * 8), why);
                /* (rt14q) and in the settings overlay: the 32-bit exe on a GPU whose 64-bit driver has it, or a GPU without it */
                char nt[160];
                if (sizeof(void *) == 4)
                    snprintf(nt, sizeof nt, "Ray tracing is off: it needs the 64-bit exe (play-x64; the 32-bit driver has none)");
                else
                    snprintf(nt, sizeof nt, "Ray tracing is off: %.60s has no Vulkan ray queries", props.deviceName);
                gpu_nr_backend_notice_set(nt);
            }
        }
        float prio[2] = { 1.0f, 1.0f };
        VkDeviceQueueCreateInfo qci = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
        qci.queueFamilyIndex = qf;
        qci.queueCount = pres_ok ? 2 : 1;
        qci.pQueuePriorities = prio;
        VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
        dci.pNext = &en2;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = (uint32_t)dx.size();
        dci.ppEnabledExtensionNames = dx.data();
        vkl::DeviceLink dl = { NULL, loader_gipa, NULL };
        vkl::DeviceCreateInfo ldi[2] = {};
        if (layer_gipa) {
            dl.gdpa = (PFN_vkGetDeviceProcAddr)loader_gipa(inst, "vkGetDeviceProcAddr");
            ldi[0].sType = ldi[1].sType = VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO;
            ldi[0].function = vkl::LINK_INFO;
            ldi[0].u.link = &dl;
            ldi[0].pNext = &ldi[1];
            ldi[1].function = vkl::DATA_CALLBACK;
            ldi[1].u.set_data = vkl::set_device_data;
            ldi[1].pNext = dci.pNext;
            dci.pNext = &ldi[0];
        }
        { NR_FPU_KEEP("vkCreateDevice"); r = vkCreateDevice(pd, &dci, NULL, &dev); }   /* (gfxperf8) */
        if (r != VK_SUCCESS) {
            snprintf(err, cap, "vkCreateDevice failed (%d)", (int)r);
            return false;
        }
        volkLoadDevice(dev);
        vkGetDeviceQueue(dev, qf, qi, &queue);
        if (pres_ok) {
            VkSemaphoreTypeCreateInfo sti = { VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO };
            sti.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
            VkSemaphoreCreateInfo sc = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
            sc.pNext = &sti;
            if (vkCreateSemaphore(dev, &sc, NULL, &tl) != VK_SUCCESS) { tl = VK_NULL_HANDLE; pres_ok = false; }
        }
        lag = cfg->readback_lag != 0;
        {
            /* GPU time per kind of work ($RG_GPU_PROFILE=1, as nr_d3d11.cpp): timestamp queries */
            const char *pe = getenv("RG_GPU_PROFILE");
            prof = pe && pe[0] == '1' && qp[qf].timestampValidBits > 0 && props.limits.timestampPeriod > 0.0f;
            const char *gt = getenv("RG_VK_GPUTIME");
            gput = gt && gt[0] == '1' && qp[qf].timestampValidBits > 0 && props.limits.timestampPeriod > 0.0f;
            ts_period_ns = props.limits.timestampPeriod;
        }
        snprintf(devname, sizeof devname, "Vulkan %s (API %u.%u.%u%s%s)", props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
                 VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion), rov_ok ? ", interlock" : "",
                 zrov_brep ? ", float bias" : zrov_bias_att ? ", bias attachment" : "");
        if (rt_on) {
            size_t dl = strlen(devname);
            snprintf(devname + dl, sizeof devname - dl, ", ray query%s%s%s", rt_dbg ? " debug" : "", rt_ao ? " + AO" : "", rt_refl ? " + reflections" : "");
            VkPhysicalDeviceAccelerationStructurePropertiesKHR asp = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR };
            VkPhysicalDeviceProperties2 p2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &asp };
            vkGetPhysicalDeviceProperties2(pd, &p2);
            rt_scratch_align = asp.minAccelerationStructureScratchOffsetAlignment ? asp.minAccelerationStructureScratchOffsetAlignment : 256;
        }
        {
            VmaVulkanFunctions vf = {};
            vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
            vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
            VmaAllocatorCreateInfo ai = {};
            ai.physicalDevice = pd;
            ai.device = dev;
            ai.instance = inst;
            ai.vulkanApiVersion = VK_API_VERSION_1_3;
#if defined(_WIN64)
            ai.pVulkanFunctions = &vf; static VkExternalMemoryHandleTypeFlags rg_xt[VK_MAX_MEMORY_TYPES]; if (rg_x64_vk_extmem()) { for (auto &t : rg_xt) t = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT; ai.pTypeExternalMemoryHandleTypes = rg_xt; }
#else
#line 788
            ai.pVulkanFunctions = &vf;
#endif
#line 789
            if (rt_on) ai.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
            VkResult vr;
            { NR_FPU_KEEP("vmaCreateAllocator"); vr = vmaCreateAllocator(&ai, &vma); }   /* (gfxperf8) */
            if (vr != VK_SUCCESS) {
                snprintf(err, cap, "vmaCreateAllocator failed");
                return false;
            }
        }
        {
            VkPipelineCacheCreateInfo pc = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
            /* (gfxquick) last run's cache data, when the file names this device and driver build */
            std::vector<uint8_t> pcd;
            const char *pe = getenv("RG_VK_PIPECACHE"), *pf = getenv("RG_VK_PIPECACHE_FILE");
            if (!(pe && pe[0] == '0') && pf && pf[0]) {
                pc_path = pf;
                pc_load(pcd);
                pc.initialDataSize = pcd.size();
                pc.pInitialData = pcd.empty() ? NULL : pcd.data();
            }
            if (vkCreatePipelineCache(dev, &pc, NULL, &pcache) != VK_SUCCESS) {
                pc.initialDataSize = 0;
                pc.pInitialData = NULL;
                pcache = VK_NULL_HANDLE;
                vkCreatePipelineCache(dev, &pc, NULL, &pcache);
                if (pc_state == 1) pc_state = 3;
            }
            pc_loaded = pc.initialDataSize;
            { const char *ke = getenv("RG_VK_PIPEKEY"); gp_last_ok = (ke && ke[0] == '0') ? -1 : 0; }
        }
        for (int i = 0; i < NSUB; i++) {
            VkCommandPoolCreateInfo pc = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
            pc.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
            pc.queueFamilyIndex = qf;
            if (vkCreateCommandPool(dev, &pc, NULL, &subs[i].pool) != VK_SUCCESS) { snprintf(err, cap, "command pool"); return false; }
            VkCommandBufferAllocateInfo ca = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
            ca.commandPool = subs[i].pool;
            ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ca.commandBufferCount = 1;
            if (vkAllocateCommandBuffers(dev, &ca, &subs[i].cb) != VK_SUCCESS) { snprintf(err, cap, "command buffer"); return false; }
            VkFenceCreateInfo fc = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
            if (vkCreateFence(dev, &fc, NULL, &subs[i].fence) != VK_SUCCESS) { snprintf(err, cap, "fence"); return false; }
            if (prof) {
                VkQueryPoolCreateInfo qc = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
                qc.queryType = VK_QUERY_TYPE_TIMESTAMP;
                qc.queryCount = PQ_MAX;
                if (vkCreateQueryPool(dev, &qc, NULL, &subs[i].qp) != VK_SUCCESS) prof = false;
            }
            if (gput) {
                VkQueryPoolCreateInfo qc = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
                qc.queryType = VK_QUERY_TYPE_TIMESTAMP;
                qc.queryCount = 2;
                if (vkCreateQueryPool(dev, &qc, NULL, &subs[i].gq) != VK_SUCCESS) gput = false;
            }
        }
#define CHK(x, what) do { if (!(x)) { snprintf(err, cap, "%s failed", what); return false; } } while (0)
        {
            const char *rm = getenv("RG_VK_RING_MB");
            VkDeviceSize mb = rm ? (VkDeviceSize)atoi(rm) : 96;
            if (mb < 16) mb = 16;
            CHK(buf_make(ring, mb << 20, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 1), "upload ring");
        }
        const VkBufferUsageFlags SB = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        CHK(buf_make(clut, sizeof(GpuClutCB), VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT |
                                                  VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 0), "clut buffer");
        CHK(buf_view(clut), "clut view");
        CHK(buf_make(clut_rb, sizeof(GpuClutCB), VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2), "clut read-back");
        CHK(buf_make(dummy_buf, 65536, SB | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT |
                                           VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT, 0), "dummy buffer");
        CHK(buf_view(dummy_buf), "dummy view");
        CHK(img_make(dummy_rgba, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                                                     VK_IMAGE_USAGE_TRANSFER_DST_BIT, true), "dummy image");
        CHK(img_make(dummy_r32f, 1, 1, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                                                 VK_IMAGE_USAGE_TRANSFER_DST_BIT, false), "dummy image");
        pre_op();
        vkCmdFillBuffer(cb(), dummy_buf.b, 0, VK_WHOLE_SIZE, 0);
        vkCmdFillBuffer(cb(), clut.b, 0, VK_WHOLE_SIZE, 0);
        clear_img(dummy_rgba.i, false);
        clear_img(dummy_r32f.i, false);
        post_op();
        {
            VkSamplerCreateInfo sc = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            sc.magFilter = sc.minFilter = VK_FILTER_LINEAR;
            sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sc.maxLod = VK_LOD_CLAMP_NONE;
            CHK(vkCreateSampler(dev, &sc, NULL, &smp_lin) == VK_SUCCESS, "sampler");
            for (int l = 0; l < 2; l++)
                for (int u = 0; u < 2; u++)
                    for (int v = 0; v < 2; v++) {
                        VkSamplerCreateInfo sn = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
                        sn.magFilter = sn.minFilter = l ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
                        sn.mipmapMode = l ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
                        sn.addressModeU = u ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                        sn.addressModeV = v ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                        sn.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                        sn.maxLod = 0.0f;
                        CHK(vkCreateSampler(dev, &sn, NULL, &smp_nr[l][u][v]) == VK_SUCCESS, "sampler");
                    }
            for (int a = 0; a < 4 && aniso_ok; a++)
                for (int u = 0; u < 2; u++)
                    for (int v = 0; v < 2; v++) {
                        VkSamplerCreateInfo sn = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
                        sn.magFilter = sn.minFilter = VK_FILTER_LINEAR;
                        sn.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
                        sn.addressModeU = u ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                        sn.addressModeV = v ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                        sn.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                        sn.maxLod = 0.0f;
                        sn.anisotropyEnable = VK_TRUE;
                        sn.maxAnisotropy = (float)(2u << a);
                        if (sn.maxAnisotropy > aniso_max) sn.maxAnisotropy = aniso_max;
                        CHK(vkCreateSampler(dev, &sn, NULL, &smp_nr_an[a][u][v]) == VK_SUCCESS, "sampler");
                    }
        }
#define SH(var, name, stage, entry) CHK(shader_make(var, g_spv_##name, sizeof g_spv_##name, stage, entry), #name)
        SH(sh_vs_quad, VS_quad, VK_SHADER_STAGE_VERTEX_BIT, "VS_quad");
        SH(sh_ps_copy_depth, PS_copy_depth, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_copy_depth");
        SH(sh_ps_copy_color, PS_copy_color, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_copy_color");
        SH(sh_ps_st_load_color, PS_store_load_color, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_load_color");
        SH(sh_ps_st_load_depth, PS_store_load_depth, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_load_depth");
        SH(sh_ps_st_load_depth_rt, PS_store_load_depth_rt, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_load_depth");
        SH(sh_ps_st_display, PS_store_display, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_display");
        SH(sh_cs_st_decode, CS_store_decode, VK_SHADER_STAGE_COMPUTE_BIT, "CS_decode");
        SH(sh_cs_st_pal, CS_store_pal, VK_SHADER_STAGE_COMPUTE_BIT, "CS_clut");
        SH(sh_cs_st_wb_color, CS_store_wb_color, VK_SHADER_STAGE_COMPUTE_BIT, "CS_store_wb_color");
        SH(sh_cs_st_wb_depth, CS_store_wb_depth, VK_SHADER_STAGE_COMPUTE_BIT, "CS_store_wb_depth");
        SH(sh_cs_st_copy, CS_store_copy, VK_SHADER_STAGE_COMPUTE_BIT, "CS_store_copy");
        SH(sh_cs_st_compose, CS_store_compose, VK_SHADER_STAGE_COMPUTE_BIT, "CS_store_compose");
        SH(sh_cs_st_read, CS_store_read, VK_SHADER_STAGE_COMPUTE_BIT, "CS_store_read");
        SH(sh_cs_st_scatter, CS_store_scatter, VK_SHADER_STAGE_COMPUTE_BIT, "CS_store_scatter");
        SH(sh_ps_resample, PS_resample, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_resample");
        SH(sh_ps_fxaa, PS_fxaa, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_fxaa");
        SH(sh_ps_sharpen, PS_sharpen, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_sharpen");
        SH(sh_ps_final, PS_final, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_final");
        SH(sh_vs_nr, VS_nr, VK_SHADER_STAGE_VERTEX_BIT, "VS_nr");
        SH(sh_vs_im, VS_im, VK_SHADER_STAGE_VERTEX_BIT, "VS_im");
        if (gs_ok) SH(sh_gs_nr, GS_nr, VK_SHADER_STAGE_GEOMETRY_BIT, "GS_nr");
        SH(sh_ps_nr, PS_nr, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
        if (zrov_ok) SH(sh_ps_nr_z, PS_nr_z, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
        if (rov_ok) SH(sh_ps_nr_c, PS_nr_c, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
        if (rov_ok && zrov_ok) SH(sh_ps_nr_cz, PS_nr_cz, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
        if (clr_ok) {   /* (gfxperf9) $RG_VK_CLR; a failure leaves it off */
            if (!shader_make(sh_ps_nr_cl, g_spv_PS_nr_cl, sizeof g_spv_PS_nr_cl, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr") ||
                (zrov_ok && !shader_make(sh_ps_nr_czl, g_spv_PS_nr_czl, sizeof g_spv_PS_nr_czl, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr"))) {
                fprintf(stderr, "rg vulkan: local-read shaders failed; RG_VK_CLR off\n");
                clr_ok = false;
            }
        }
#undef SH
        {   /* (vkdirect) a failure leaves the direct pipeline off (the mode stays exact) */
            const char *e = getenv("RG_VK_DIRECT");
            vkd = !e ? 1 : !strcmp(e, "legacy") ? 2 : atoi(e) != 0;
            if (vkd == 1 && !(shader_make(sh_ps_nr_zd, g_spv_PS_nr_zd, sizeof g_spv_PS_nr_zd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr") &&
                              shader_make(sh_ps_nr_d, g_spv_PS_nr_d, sizeof g_spv_PS_nr_d, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr") &&
                              shader_make(sh_ps_nr_dzd, g_spv_PS_nr_dzd, sizeof g_spv_PS_nr_dzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr"))) {
                fprintf(stderr, "rg vulkan: direct-pipeline shaders failed; graphics.pipeline stays exact\n");
                vkd = 0;
            }
        }
        {   /* (lane imclear) RG_NR_ZCULL / RG_NR_IMLEAN variants: made only when switched on; a failure leaves them off */
            const char *e = getenv("RG_NR_IMLEAN");
            imlean_vk = e ? atoi(e) : 1;   /* (perfint) default 1 */
            e = getenv("RG_NR_ZCULL");
            zcull_vk = e ? atoi(e) & 1 : 1;   /* (perfint) default 1 */
            if (zcull_vk && !(shader_make(sh_ps_nr_ze, g_spv_PS_nr_ze, sizeof g_spv_PS_nr_ze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr") &&
                              shader_make(sh_ps_nr_dze, g_spv_PS_nr_dze, sizeof g_spv_PS_nr_dze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr"))) {
                fprintf(stderr, "rg vulkan: RG_NR_ZCULL shaders failed; off\n");
                zcull_vk = 0;
            }
            if (imlean_vk) {
                bool ok = true;
                ok = ok && shader_make(sh_ps_nri[0][0], g_spv_PS_nri_n, sizeof g_spv_PS_nri_n, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[0][1], g_spv_PS_nri_nzd, sizeof g_spv_PS_nri_nzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[0][2], g_spv_PS_nri_nd, sizeof g_spv_PS_nri_nd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[0][3], g_spv_PS_nri_ndzd, sizeof g_spv_PS_nri_ndzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[0][4], g_spv_PS_nri_nze, sizeof g_spv_PS_nri_nze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[0][5], g_spv_PS_nri_ndze, sizeof g_spv_PS_nri_ndze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[1][0], g_spv_PS_nri_s, sizeof g_spv_PS_nri_s, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[1][1], g_spv_PS_nri_szd, sizeof g_spv_PS_nri_szd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[1][2], g_spv_PS_nri_sd, sizeof g_spv_PS_nri_sd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[1][3], g_spv_PS_nri_sdzd, sizeof g_spv_PS_nri_sdzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[1][4], g_spv_PS_nri_sze, sizeof g_spv_PS_nri_sze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[1][5], g_spv_PS_nri_sdze, sizeof g_spv_PS_nri_sdze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[2][0], g_spv_PS_nri_g, sizeof g_spv_PS_nri_g, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[2][1], g_spv_PS_nri_gzd, sizeof g_spv_PS_nri_gzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[2][2], g_spv_PS_nri_gd, sizeof g_spv_PS_nri_gd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[2][3], g_spv_PS_nri_gdzd, sizeof g_spv_PS_nri_gdzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[2][4], g_spv_PS_nri_gze, sizeof g_spv_PS_nri_gze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[2][5], g_spv_PS_nri_gdze, sizeof g_spv_PS_nri_gdze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[3][0], g_spv_PS_nri_t, sizeof g_spv_PS_nri_t, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[3][1], g_spv_PS_nri_tzd, sizeof g_spv_PS_nri_tzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[3][2], g_spv_PS_nri_td, sizeof g_spv_PS_nri_td, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[3][3], g_spv_PS_nri_tdzd, sizeof g_spv_PS_nri_tdzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[3][4], g_spv_PS_nri_tze, sizeof g_spv_PS_nri_tze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[3][5], g_spv_PS_nri_tdze, sizeof g_spv_PS_nri_tdze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[4][0], g_spv_PS_nri_b, sizeof g_spv_PS_nri_b, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[4][1], g_spv_PS_nri_bzd, sizeof g_spv_PS_nri_bzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[4][2], g_spv_PS_nri_bd, sizeof g_spv_PS_nri_bd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[4][3], g_spv_PS_nri_bdzd, sizeof g_spv_PS_nri_bdzd, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[4][4], g_spv_PS_nri_bze, sizeof g_spv_PS_nri_bze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                ok = ok && shader_make(sh_ps_nri[4][5], g_spv_PS_nri_bdze, sizeof g_spv_PS_nri_bdze, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
                if (!ok) { fprintf(stderr, "rg vulkan: RG_NR_IMLEAN shaders failed; off\n"); imlean_vk = 0; }
            }
        }
        if (rt_on) {
            /* the ray-query mesh pipeline (docs/RAYTRACING.md); a failure leaves ray tracing off */
            bool ok = shader_make(sh_vs_nr_rt, g_spv_VS_nr_rt, sizeof g_spv_VS_nr_rt, VK_SHADER_STAGE_VERTEX_BIT, "VS_nr") &&
                      shader_make(sh_ps_nr_rt, g_spv_PS_nr_rt, sizeof g_spv_PS_nr_rt, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
            if (ok && gs_ok) ok = shader_make(sh_gs_nr_rt, g_spv_GS_nr_rt, sizeof g_spv_GS_nr_rt, VK_SHADER_STAGE_GEOMETRY_BIT, "GS_nr");
            if (ok && zrov_ok) ok = shader_make(sh_ps_nr_zrt, g_spv_PS_nr_zrt, sizeof g_spv_PS_nr_zrt, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr");
            if (ok) { const char *e = getenv("RG_RT_ZPRE"); rt_zpre = e && *e ? atoi(e) : 0; }   /* (rtperf) */
            if (ok && rt_zpre && !shader_make(sh_ps_nr_rtez, g_spv_PS_nr_rtez, sizeof g_spv_PS_nr_rtez, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr")) rt_zpre = 0;
            if (ok && rt_zpre && !shader_make(sh_ps_nr_rtzp, g_spv_PS_nr_rtzp, sizeof g_spv_PS_nr_rtzp, VK_SHADER_STAGE_FRAGMENT_BIT, "PS_nr")) rt_zpre = 0;
            if (ok) ok = shader_make(sh_cs_rtgi, g_spv_CS_rtgi, sizeof g_spv_CS_rtgi, VK_SHADER_STAGE_COMPUTE_BIT, "CS_rtgi");
            if (ok) ok = shader_make(sh_cs_rtgif, g_spv_CS_rtgif, sizeof g_spv_CS_rtgif, VK_SHADER_STAGE_COMPUTE_BIT, "CS_rtgif");
            if (!ok) { fprintf(stderr, "rg gpu: ray-tracing shaders failed; ray tracing off\n"); rt_on = false; gpu_nr_backend_notice_set("Ray tracing is off: its shaders failed to load (see the log)"); }
            rt_params();
        }
#undef CHK
        emi.init(rt_on ? cfg->rt_emissive : 0);   /* (rt8) emissive surfaces: graphics.rt_emissive / $RG_EMI, census $RG_EMI_CENSUS (nr_emi.h) */
        {
            const char *zb = getenv("RG_NR_ZBIAS");
            nr_zbias = zb ? atoi(zb) : -2;
            const char *zv = getenv("RG_VK_ZROV_BIAS_UNITS");   /* measurement: the ordered-depth bias only */
            zrov_units = zv ? atoi(zv) : nr_zbias;
            const char *nn = getenv("RG_GPU_NO_NATIVE");
            nr_ok = !(nn && nn[0] == '1');
        }
        submit();
        return true;
    }

    ~VkBackend() override
    {
        destroying = true;
        {
            const char *e = getenv("RG_VK_STATS");
            if (e && e[0] == '1')
                fprintf(stderr, "rg vulkan: %llu submits, %llu fence waits, %llu ring wraps, %llu barriers (%llu -> draws, %llu -> image transfers, %llu -> decodes, %llu -> dispatches, %llu after CLUT uploads: narrowed), %llu rendering instances, "
                                "%llu draws, %llu dispatches, %zu pipelines\n",
                        (unsigned long long)st_n[ST_SUBMIT], (unsigned long long)st_n[ST_WAIT], (unsigned long long)st_n[ST_WRAP],
                        (unsigned long long)st_n[ST_BARRIER], (unsigned long long)st_n[ST_GFXBAR], (unsigned long long)st_n[ST_XBAR], (unsigned long long)st_n[ST_CBAR], (unsigned long long)st_n[ST_KBAR], (unsigned long long)st_n[ST_UBAR], (unsigned long long)st_n[ST_RP], (unsigned long long)st_n[ST_DRAW],
                        (unsigned long long)st_n[ST_DISPATCH], gpipes.size());
            /* (gfxquick) the cache file: written when this run compiled something the file did not hold */
            size_t pc_wrote = 0;
            if (dev && !pc_path.empty() && (pc_n - pc_hit != pc_n_saved || (pc_state != 1 && pc_n))) pc_wrote = pc_save();
            if (e && e[0] == '1')
                fprintf(stderr, "rg vulkan: graphics pipelines: %llu created in %.1f ms (%llu from the pipeline cache), %llu lookups (%llu last-key); "
                                "cache file %s: %zu bytes loaded, %zu written\n",
                        (unsigned long long)pc_n, pc_ms, (unsigned long long)pc_hit, (unsigned long long)pc_lookup, (unsigned long long)pc_short,
                        pc_path.empty() ? "off" : pc_state == 1 ? "loaded" : pc_state == 2 ? "absent" : "rejected", pc_loaded, pc_wrote);
            if (e && e[0] == '1') {
                std::vector<std::pair<uint64_t, int>> v;
                for (auto &k : st_break) v.push_back(std::make_pair(k.second, k.first));
                std::sort(v.rbegin(), v.rend());
                {
                    std::vector<std::pair<uint64_t, std::string>> gv;
                    for (auto &k : st_gbar) gv.push_back(std::make_pair(k.second, k.first));
                    std::sort(gv.rbegin(), gv.rend());
                    fprintf(stderr, "rg vulkan: global barriers by (writer line -> next operation line; -1 new command buffer, -2 CLUT uploads, 0 draws):");
                    for (size_t i = 0; i < gv.size() && i < 16; i++) fprintf(stderr, " [%s] %llu", gv[i].second.c_str(), (unsigned long long)gv[i].first);
                    fprintf(stderr, "%c", 10);
                }
                fprintf(stderr, "rg vulkan: dispatches by shader (count / with a barrier before, perf lane):");
                for (auto &k : st_disp) fprintf(stderr, " %s %llu/%llu", k.first.c_str(), (unsigned long long)k.second.first, (unsigned long long)k.second.second);
                fprintf(stderr, "%c", 10);
                fprintf(stderr, "rg vulkan: store puts (perf lane): %llu without a barrier, %llu with the store's own (RG_VK_PUTBAR %d)%c",
                        (unsigned long long)n_put_nobar, (unsigned long long)n_put_bar, putbar, 10);
                fprintf(stderr, "rg vulkan: fence waits by caller (line (-1 = submission slot reused): waits, CPU ms):");
                for (auto &k : st_wait) fprintf(stderr, " %d: %llu %.1f", k.first, (unsigned long long)k.second.first, k.second.second);
                fprintf(stderr, "\n");
                fprintf(stderr, "rg vulkan: rendering instances ended at (nr_vulkan.cpp line: count):");
                for (size_t i = 0; i < v.size() && i < 12; i++) fprintf(stderr, " %d: %llu", v[i].second, (unsigned long long)v[i].first);
                fprintf(stderr, "\n");
                fprintf(stderr, "rg vulkan: instances resumed on the same attachments after a break at (line: count):");
                for (auto &k : st_resume) if (k.second > 500) fprintf(stderr, " %d: %llu", k.first, (unsigned long long)k.second);
                fprintf(stderr, "\n");
                if (clr_ok)   /* (gfxperf9) */
                    fprintf(stderr, "rg vulkan: local-read draws (RG_VK_CLR=%d) %llu; in-instance barriers before them %llu (after another draw %llu, "
                                    "overlap with earlier local-read draws %llu, another mapping %llu), inside them (splits) %llu, "
                                    "before another draw (write after read) %llu\n",
                            clr_bits, (unsigned long long)clr_n[0], (unsigned long long)(clr_n[1] + clr_n[2] + clr_n[3]),
                            (unsigned long long)clr_n[1], (unsigned long long)clr_n[2], (unsigned long long)clr_n[3], (unsigned long long)clr_n[4],
                            (unsigned long long)clr_n[5]);
                fprintf(stderr, "rg vulkan: target copies: %llu as draws (%llu inside the open instance), %llu as transfers\n",
                        (unsigned long long)(n_cad[0] + n_cad[1]), (unsigned long long)n_cad[1], (unsigned long long)n_cad[2]);
                if (vkd)   /* (vkdirect) */
                    fprintf(stderr, "rg vulkan: direct pipeline (RG_VK_DIRECT=%d): %llu immediate draws (second draws %llu, drawn twice %llu), "
                                    "%llu other draws on a depth attachment; depth targets made attachments %llu, made ordered views %llu; "
                                    "depth sampled while attached %llu; draws without depth that kept the instance's depth attachment %llu\n",
                            vkd, (unsigned long long)n_vkd[0], (unsigned long long)n_vkd[1], (unsigned long long)n_vkd[2], (unsigned long long)n_vkd[5],
                            (unsigned long long)n_vkd[3], (unsigned long long)n_vkd[4], (unsigned long long)n_vkd[6], (unsigned long long)n_vkd[7]);
                fprintf(stderr, "rg vulkan: attachment switches: same target ordered view <-> attachment %llu, same target other depth %llu, "
                                "another target %llu (back to the one before %llu), other %llu\n",
                        (unsigned long long)st_sw[0], (unsigned long long)st_sw[1], (unsigned long long)st_sw[2],
                        (unsigned long long)st_sw[4], (unsigned long long)st_sw[3]);
                {
                    std::vector<std::pair<uint64_t, std::string>> pv;
                    for (auto &q : st_pp) pv.push_back(std::make_pair(q.second, q.first));
                    std::sort(pv.rbegin(), pv.rend());
                    fprintf(stderr, "rg vulkan: switches back to the target before (from -> to, v = ordered view):");
                    for (size_t i = 0; i < pv.size() && i < 10; i++) fprintf(stderr, " [%s] %llu", pv[i].second.c_str(), (unsigned long long)pv[i].first);
                    fprintf(stderr, "\n");
                }
            }
        }
        if (dev) {
            wait_all();
            vkDeviceWaitIdle(dev);
            if (prof) prof_print();
            if (gput && !gput_iv.empty()) {
                std::sort(gput_iv.begin(), gput_iv.end());
                double busy = 0;
                uint64_t a = gput_iv[0].first, b = gput_iv[0].second;
                for (const auto &iv : gput_iv) {
                    if (iv.first > b) { busy += (double)(b - a); a = iv.first; b = iv.second; }
                    else if (iv.second > b) b = iv.second;
                }
                busy += (double)(b - a);
                fprintf(stderr, "gfxperf: vulkan GPU busy %.1f ms over %zu submissions (RG_VK_GPUTIME)\n", busy * (double)ts_period_ns * 1e-6,
                        gput_iv.size());
            }
            for (int i = 0; i < 2; i++) img_free(ps[i].img);
            for (Retired &r : ps_retired) img_free(r.img);
            for (int i = 0; i < 2; i++) buf_free(lagq[i].b);
            if (tl) vkDestroySemaphore(dev, tl, NULL);
            for (int i = 0; i < NSUB; i++)
                if (subs[i].qp) vkDestroyQueryPool(dev, subs[i].qp, NULL);
            for (int i = 0; i < NSUB; i++)
                if (subs[i].gq) vkDestroyQueryPool(dev, subs[i].gq, NULL);
            for (size_t i = 0; i < targets.size(); i++) free_target(targets[i]);
            for (Target &t : rt_pool) free_target(t);
            for (int i = 0; i < NSUB; i++) run_dels(subs[i]);
            for (auto &e : nr_mesh) { buf_free(e.second.vb); buf_free(e.second.ib); rt_as_free(e.second.blas); }
            rt_as_free(rt_tlas);
            buf_free(rt_scratch); buf_free(rt_ibuf); buf_free(rt_mbuf);
            for (auto &e : rt_alpha) { buf_free(e.second.b); buf_free(e.second.rb); }
            buf_free(rt_stat); buf_free(rt_statrb);
            rt_as_free(rt_ptlas); buf_free(rt_pibuf); buf_free(rt_pmbuf);
            rt_as_free(rt_ctlas); rt_as_free(rt_pctlas); buf_free(rt_cibuf); buf_free(rt_pcibuf); buf_free(rt_cdummy);
            for (auto &e : rt_dyn) { rt_as_free(e.second.blas); buf_free(e.second.vb); }
            if (rt_statrb.map && rst.frames) {   /* (rtalpha) the guard's last copy (the device is idle here) */
                buf_inval(rt_statrb);
                memcpy(rt_bad, rt_statrb.map + RT_STAT_BAD, sizeof rt_bad);
                rt_bad_reads++;
            }
            rt_print_stats();
            emi_exit();   /* (rt8) */
            rt_hist_free();
            for (auto &e : pre) { buf_free(e.second.vb); buf_free(e.second.ib); buf_free(e.second.st); }
            for (NrTex &t : nr_tex) img_free(t.img);
            for (auto &e : nr_rep) img_free(e.second.img);
            for (int i = 0; i < 24; i++) {
                VkSampler &sm = i < 8 ? smp_rep[i >> 2][(i >> 1) & 1][i & 1] : smp_rep_an[(i - 8) >> 2][((i - 8) >> 1) & 1][(i - 8) & 1];
                if (sm) vkDestroySampler(dev, sm, NULL);
            }
            for (auto &e : zbias_img) img_free(e.second);
            img_free(disp);
            for (int i = 0; i < 3; i++) img_free(post[i]);
            img_free(dummy_rgba);
            img_free(dummy_r32f);
            buf_free(ring); buf_free(st); buf_free(st_out); buf_free(st_rb); buf_free(clut); buf_free(clut_rb); buf_free(dummy_buf); buf_free(out_rb);
            buf_free(zconv); img_free(zsamp);   /* (vkdirect) */
            for (int k = 0; k < SNAP_SLOTS; k++) buf_free(snapb[k]);
            for (auto &e : gpipes) vkDestroyPipeline(dev, e.second, NULL);
            for (auto &e : progs) {
                if (e.second->comp) vkDestroyPipeline(dev, e.second->comp, NULL);
                vkDestroyPipelineLayout(dev, e.second->pl, NULL);
                vkDestroyDescriptorSetLayout(dev, e.second->dsl, NULL);
                delete e.second;
            }
            for (auto *m : { &progs_gs, &progs_gs_rt })
                for (auto &e : *m) {
                    vkDestroyPipelineLayout(dev, e.second->pl, NULL);
                    vkDestroyDescriptorSetLayout(dev, e.second->dsl, NULL);
                    delete e.second;
                }
            if (zcull_vk > 0 || imlean_vk > 0)   /* (lane imclear) */
                fprintf(stderr, "rg vulkan: immediates without a depth output (RG_NR_ZCULL) %llu; lean variants (RG_NR_IMLEAN) notex %llu, "
                                    "sample %llu, gslin %llu, nattap/subph %llu, box %llu\n", (unsigned long long)n_zcull_vk,
                            (unsigned long long)n_imlean_vk[0], (unsigned long long)n_imlean_vk[1], (unsigned long long)n_imlean_vk[2],
                            (unsigned long long)n_imlean_vk[3], (unsigned long long)n_imlean_vk[4]);
            Shader *all[] = { &sh_vs_quad, &sh_ps_copy_depth, &sh_ps_resample, &sh_ps_fxaa, &sh_ps_sharpen, &sh_ps_final, &sh_vs_nr,
                              &sh_vs_im, &sh_ps_nr, &sh_ps_nr_z, &sh_ps_nr_c, &sh_ps_nr_cz, &sh_gs_nr,
                              &sh_vs_nr_rt, &sh_gs_nr_rt, &sh_ps_nr_rt, &sh_ps_nr_zrt, &sh_ps_nr_rtez, &sh_ps_nr_rtzp, &sh_cs_rtgi, &sh_cs_rtgif, &sh_ps_nr_cl, &sh_ps_nr_czl,
                              &sh_ps_nr_zd, &sh_ps_nr_d, &sh_ps_nr_dzd, &sh_ps_nr_ze, &sh_ps_nr_dze, &sh_ps_copy_color, &sh_ps_st_load_color, &sh_ps_st_load_depth, &sh_ps_st_load_depth_rt, &sh_ps_st_display, &sh_cs_st_decode, &sh_cs_st_pal, &sh_cs_st_wb_color, &sh_cs_st_wb_depth, &sh_cs_st_copy, &sh_cs_st_compose, &sh_cs_st_read, &sh_cs_st_scatter };
            for (Shader *s : all) if (s->m) vkDestroyShaderModule(dev, s->m, NULL);
            for (int i = 0; i < 5 * 6; i++) if (sh_ps_nri[i / 6][i % 6].m) vkDestroyShaderModule(dev, sh_ps_nri[i / 6][i % 6].m, NULL);   /* (lane imclear) */
            if (smp_lin) vkDestroySampler(dev, smp_lin, NULL);
            for (int i = 0; i < 8; i++) if (smp_nr[i >> 2][(i >> 1) & 1][i & 1]) vkDestroySampler(dev, smp_nr[i >> 2][(i >> 1) & 1][i & 1], NULL);
            for (int i = 0; i < 16; i++) if (smp_nr_an[i >> 2][(i >> 1) & 1][i & 1]) vkDestroySampler(dev, smp_nr_an[i >> 2][(i >> 1) & 1][i & 1], NULL);
            for (int i = 0; i < NSUB; i++) {
                if (subs[i].fence) vkDestroyFence(dev, subs[i].fence, NULL);
                if (subs[i].pool) vkDestroyCommandPool(dev, subs[i].pool, NULL);
            }
            if (pcache) vkDestroyPipelineCache(dev, pcache, NULL);
            if (vma) vmaDestroyAllocator(vma);
            vkDestroyDevice(dev, NULL);
        }
        if (dbg) vkDestroyDebugUtilsMessengerEXT(inst, dbg, NULL);
        if (inst) vkDestroyInstance(inst, NULL);
    }

    const char *name() const override { return devname; }
    bool exact() const override { return false; }
    bool rov() const override { return rov_ok; }
    bool zrov() const override { return zrov_ok; }
    /* (vkdirect) (rtcheck 2026-11-27) with ray tracing on, graphics.pipeline = direct runs exact: direct keeps depth in a
     * D32 attachment, so the ray-traced receivers (PS_nr_rt, no ordered depth) also run for fragments the depth test drops
     * afterwards, and those write the pixel's shadow / AO / GI history (INSECT 2x: the board -34 levels, a halftone of the
     * occluded floor's shadows; battle, interiors).  Exact = the ordered depth view: PS_nr_zrt tests before it writes.
     * $RG_RT_DIRECT=1 keeps direct (measurement only) */
    bool nr_direct_ok() const override
    {
        if (vkd == 0) return false;
        if (rt_on && zrov_ok) {
            const char *e = getenv("RG_RT_DIRECT");
            if (!(e && e[0] == '1')) {
                static bool said = false;
                if (!said) fprintf(stderr, "rg gpu: ray tracing on: graphics.pipeline = direct runs as exact (the ray-traced receivers need the ordered depth)\n");
                said = true;
                return false;
            }
        }
        return true;
    }

    /* ======================================================== memory helpers */
    /* host: 0 device-local, 1 host-visible write (ring, staging), 2 host read-back */
    bool buf_make(Buf &b, VkDeviceSize size, VkBufferUsageFlags usage, int host)
    {
        VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = size;
#if defined(_WIN64)
        bi.usage = usage; static thread_local VkExternalMemoryBufferCreateInfo rg_xb; if (rg_x64_vk_extmem()) { rg_xb = { VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, NULL, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT }; bi.pNext = &rg_xb; }
#else
#line 1010
        bi.usage = usage;
#endif
#line 1011
        VmaAllocationCreateInfo ai = {};
        ai.usage = VMA_MEMORY_USAGE_AUTO;
        if (host == 1) ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        if (host == 2) ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        if (host) ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        VmaAllocationInfo inf = {};
        VkResult vr;
        { NR_FPU_KEEP("vmaCreateBuffer"); vr = vmaCreateBuffer(vma, &bi, &ai, &b.b, &b.a, &inf); }   /* (gfxperf8) */
        if (vr != VK_SUCCESS) { b = Buf(); return false; }
        b.map = (uint8_t *)inf.pMappedData;
        b.size = size;
        return true;
    }
    bool buf_view(Buf &b)
    {
        VkBufferViewCreateInfo vi = { VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO };
        vi.buffer = b.b;
        vi.format = VK_FORMAT_R32_UINT;
        vi.range = VK_WHOLE_SIZE;
        NR_FPU_KEEP("vkCreateBufferView");   /* (gfxperf8) */
        return vkCreateBufferView(dev, &vi, NULL, &b.view) == VK_SUCCESS;
    }
    void buf_free(Buf &b)
    {
        if (b.view) vkDestroyBufferView(dev, b.view, NULL);
        if (b.b) vmaDestroyBuffer(vma, b.b, b.a);
        b = Buf();
    }
    void buf_defer(Buf &b)
    {
        if (!b.b) return;
        Del d;
        d.b = b.b; d.a = b.a; d.bv = b.view;
        defer(d);
        b = Buf();
    }
    /* invalidate a read-back buffer's range (no-op on coherent memory) */
    void buf_inval(Buf &b) { vmaInvalidateAllocation(vma, b.a, 0, VK_WHOLE_SIZE); }

    VkImageView view_make(VkImage i, VkFormat f, VkImageAspectFlags asp)
    {
        VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = i;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = f;
        vi.subresourceRange.aspectMask = asp;
        vi.subresourceRange.levelCount = mk_levels;
        vi.subresourceRange.layerCount = 1;
        VkImageView v = VK_NULL_HANDLE;
        NR_FPU_KEEP("vkCreateImageView");   /* (gfxperf8) */
        if (vkCreateImageView(dev, &vi, NULL, &v) != VK_SUCCESS) return VK_NULL_HANDLE;
        return v;
    }
    uint32_t mk_levels = 1;   /* (image_raw / view_make: mip levels of the next image; HD replacements only) */
    /* image in GENERAL (the transition recorded now); r32: an R32_UINT storage view of an RGBA8 image */
    bool image_raw(VkImage *img, VmaAllocation *al, int w, int h, VkFormat f, VkImageUsageFlags usage, bool mutable_r32)
    {
        VkImageCreateInfo ii = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        VkImageFormatListCreateInfo fl = { VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO };
        VkFormat fmts[2] = { f, VK_FORMAT_R32_UINT };
        if (mutable_r32) {
            ii.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
            fl.viewFormatCount = 2;
            fl.pViewFormats = fmts;
            ii.pNext = &fl;
        }
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = f;
        ii.extent = { (uint32_t)w, (uint32_t)h, 1 };
        ii.mipLevels = mk_levels;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
#if defined(_WIN64)
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; static thread_local VkExternalMemoryImageCreateInfo rg_xi; if (rg_x64_vk_extmem()) { rg_xi = { VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, ii.pNext, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT }; ii.pNext = &rg_xi; }
#else
#line 1080
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
#endif
#line 1081
        VmaAllocationCreateInfo ai = {};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VkResult vr;
        { NR_FPU_KEEP("vmaCreateImage"); vr = vmaCreateImage(vma, &ii, &ai, img, al, NULL); }   /* (gfxperf8) */
        if (vr != VK_SUCCESS) { *img = VK_NULL_HANDLE; *al = NULL; return false; }
        pre_op();
        VkImageMemoryBarrier b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = *img;
        b.subresourceRange.aspectMask = f == VK_FORMAT_D24_UNORM_S8_UINT ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT
                                        : (f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D16_UNORM) ? VK_IMAGE_ASPECT_DEPTH_BIT
                                                                                                  : VK_IMAGE_ASPECT_COLOR_BIT;
        b.subresourceRange.levelCount = mk_levels;
        b.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        return true;
    }
    bool img_make(Img &m, int w, int h, VkFormat f, VkImageUsageFlags usage, bool mutable_r32)
    {
        m = Img();
        if (!image_raw(&m.i, &m.a, w, h, f, usage, mutable_r32)) return false;
        m.fmt = f; m.w = w; m.h = h;
        m.v = view_make(m.i, f, VK_IMAGE_ASPECT_COLOR_BIT);
        if (mutable_r32) m.uv = view_make(m.i, VK_FORMAT_R32_UINT, VK_IMAGE_ASPECT_COLOR_BIT);
        else if (usage & VK_IMAGE_USAGE_STORAGE_BIT) m.uv = m.v;
        return m.v != VK_NULL_HANDLE;
    }
    VkFormat zbias_fmt = VK_FORMAT_D32_SFLOAT;
    bool img_make_depth(Img &m, int w, int h)
    {
        m = Img();
        if (!image_raw(&m.i, &m.a, w, h, zbias_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, false)) return false;
        m.fmt = zbias_fmt; m.w = w; m.h = h;
        m.v = view_make(m.i, m.fmt, VK_IMAGE_ASPECT_DEPTH_BIT);
        return m.v != VK_NULL_HANDLE;
    }
    void img_free(Img &m)
    {
        if (m.uv && m.uv != m.v) vkDestroyImageView(dev, m.uv, NULL);
        if (m.v) vkDestroyImageView(dev, m.v, NULL);
        if (m.i) vmaDestroyImage(vma, m.i, m.a);
        m = Img();
    }
    void img_defer(Img &m)
    {
        if (!m.i) return;
        Del d;
        d.i = m.i; d.a = m.a; d.v[0] = m.v; d.v[1] = m.uv != m.v ? m.uv : VK_NULL_HANDLE;
        defer(d);
        m = Img();
    }
    void clear_img(VkImage i, bool depth)
    {
        VkImageSubresourceRange r = {};
        r.levelCount = 1;
        r.layerCount = 1;
        if (depth) {
            r.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            VkClearDepthStencilValue z = { 0.0f, 0 };
            vkCmdClearDepthStencilImage(cb(), i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &r);
        } else {
            r.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            VkClearColorValue c = {};
            vkCmdClearColorImage(cb(), i, VK_IMAGE_LAYOUT_GENERAL, &c, 1, &r);
        }
    }

    bool shader_make(Shader &s, const unsigned char *code, size_t size, VkShaderStageFlagBits stage, const char *entry)
    {
        std::vector<uint32_t> w((size + 3) / 4);
        memcpy(w.data(), code, size);
        if (!spv_reflect(w.data(), w.size(), s.binds, s.inputs)) return false;
        {
            const char *nc = getenv("RG_VK_NO_COHERENT");   /* control: DXC's SPIR-V as it is */
            if (stage == VK_SHADER_STAGE_FRAGMENT_BIT && !(nc && nc[0] == '1')) spv_coherent_images(w);
        }
        VkShaderModuleCreateInfo mi = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
        mi.codeSize = w.size() * 4;
        mi.pCode = w.data();
        VkResult smr;
        { FpuKeep fk("vkCreateShaderModule"); smr = vkCreateShaderModule(dev, &mi, NULL, &s.m); }
        if (smr != VK_SUCCESS) return false;
        s.stage = stage;
        s.entry = entry;
        return true;
    }

    /* ======================================================== submissions */
    void run_dels(Sub &s)
    {
        for (Del &d : s.dels) {
            if (d.as) vkDestroyAccelerationStructureKHR(dev, d.as, NULL);
            for (int k = 0; k < 3; k++) if (d.v[k]) vkDestroyImageView(dev, d.v[k], NULL);
            if (d.bv) vkDestroyBufferView(dev, d.bv, NULL);
            if (d.i) vmaDestroyImage(vma, d.i, d.a);
            if (d.b) vmaDestroyBuffer(vma, d.b, d.a);
        }
        s.dels.clear();
    }
    /* (gfxperf4, RG_VK_STATS=1) CPU ms blocked in fence waits per caller line (wait_site: set by
     * wait_serial / cb; the exit line "fence waits by caller") */
    int wait_site = 0;
    std::map<int, std::pair<uint64_t, double>> st_wait;
    void sub_wait(Sub &s)
    {
        if (!s.busy) return;
        st_n[ST_WAIT]++;
        if (st_on < 0) { const char *e = getenv("RG_VK_STATS"); st_on = e && e[0] == '1'; }
        if (st_on) {
            auto t0 = std::chrono::steady_clock::now();
            vkWaitForFences(dev, 1, &s.fence, VK_TRUE, UINT64_MAX);
            std::pair<uint64_t, double> &w = st_wait[wait_site];
            w.first++;
            w.second += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        } else
        { DL_MX0; vkWaitForFences(dev, 1, &s.fence, VK_TRUE, UINT64_MAX); DL_MX1("vkWaitForFences"); }
        vkResetFences(dev, 1, &s.fence);
        s.busy = false;
        run_dels(s);
        if (prof) prof_collect(s);
        if (gput && s.gq) {
            uint64_t t[2];
            if (vkGetQueryPoolResults(dev, s.gq, 0, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && t[1] >= t[0])
                gput_iv.push_back(std::make_pair(t[0], t[1]));
        }
    }
    VkCommandBuffer cb()
    {
        Sub &s = subs[ci];
        if (!recording) {
            wait_site = -1;   /* (a submission slot reused: the GPU NSUB submissions behind) */
            sub_wait(s);
            vkResetCommandPool(dev, s.pool, 0);
            VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vkBeginCommandBuffer(s.cb, &bi);
            recording = true;
            s.serial = serial_next;
            if (prof && s.qp) {
                vkCmdResetQueryPool(s.cb, s.qp, 0, PQ_MAX);
                s.qn = 0;
                s.ev.clear();
            }
            if (gput && s.gq) {
                vkCmdResetQueryPool(s.cb, s.gq, 0, 2);
                vkCmdWriteTimestamp(s.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, s.gq, 0);
            }
            bound_pipe = VK_NULL_HANDLE;
            dirty = true;   /* the previous submission's writes: ordered by the barrier below */
            dirty_other = true;
            other_site = -1;   /* (RG_VK_STATS: a new command buffer) */
        }
        return s.cb;
    }
    void defer(const Del &d)
    {
        cb();
        subs[ci].dels.push_back(d);
    }
    void submit()
    {
        if (!recording) return;
        end_rp();
        Sub &s = subs[ci];
        VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
        vkCmdPipelineBarrier(s.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             0, 1, &mb, 0, NULL, 0, NULL);
        if (gput && s.gq) vkCmdWriteTimestamp(s.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s.gq, 1);
        vkEndCommandBuffer(s.cb);
        VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
        si.commandBufferCount = 1;
        si.pCommandBuffers = &s.cb;
        VkTimelineSemaphoreSubmitInfo tsi = { VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO };
        uint64_t tv = s.serial;
        if (tl) {
            /* the presenter's acquire waits for the serial of the submission that wrote its frame */
            tsi.signalSemaphoreValueCount = 1;
            tsi.pSignalSemaphoreValues = &tv;
            si.pNext = &tsi;
            si.signalSemaphoreCount = 1;
            si.pSignalSemaphores = &tl;
        }
        st_n[ST_SUBMIT]++;
        DL_MX0;
        VkResult r = vkQueueSubmit(queue, 1, &si, s.fence);
        DL_MX1("vkQueueSubmit");
        if (r != VK_SUCCESS) {
            static int once;
            if (!once++) fprintf(stderr, "rg vulkan: vkQueueSubmit failed (%d)\n", (int)r);
        }
        s.busy = r == VK_SUCCESS;
        recording = false;
        serial_next++;
        ci = (ci + 1) % NSUB;
        dirty = false;
    }
    /* wait for the work recorded up to serial (submitting it if it is still recording) */
    void wait_serial(uint64_t serial, int site = __builtin_LINE())
    {
        if (recording && subs[ci].serial <= serial) submit();
        wait_site = site;
        for (int i = 0; i < NSUB; i++)
            if (subs[i].busy && subs[i].serial <= serial) sub_wait(subs[i]);
    }
    void wait_all(int site = __builtin_LINE())
    {
        submit();
        wait_site = site;
        for (int k = 1; k <= NSUB; k++) sub_wait(subs[(ci + k) % NSUB]);   /* oldest first */
    }

    /* ---- GPU profile ($RG_GPU_PROFILE=1; categories and output as nr_d3d11.cpp) ----
     * pts() writes a timestamp into the recording submission (bottom of pipe: the work recorded
     * before it has completed) and returns (serial << 32 | index); an event whose two stamps fell
     * into different submissions is dropped. */
    uint64_t pts()
    {
        if (!prof) return ~0ull;
        VkCommandBuffer c = cb();
        Sub &s = subs[ci];
        if (!s.qp || s.qn >= PQ_MAX) return ~0ull;
        vkCmdWriteTimestamp(c, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s.qp, s.qn);
        return (s.serial << 32) | s.qn++;
    }
    void pev_add(int cat, uint64_t q0, double px)
    {
        uint64_t q1 = pts();
        if (q0 == ~0ull || q1 == ~0ull || (q0 >> 32) != (q1 >> 32)) return;
        subs[ci].ev.push_back(PEv{ cat, (uint32_t)q0, (uint32_t)q1, px, pf_frame });
    }
    void prof_collect(Sub &s)
    {
        if (!s.qn) return;
        std::vector<uint64_t> t(s.qn);
        if (vkGetQueryPoolResults(dev, s.qp, 0, s.qn, t.size() * 8, t.data(), 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            for (const PEv &e : s.ev)
                if (t[e.q1] >= t[e.q0]) {
                    p_ms[e.cat] += (double)(t[e.q1] - t[e.q0]) * (double)ts_period_ns * 1e-6;
                    if (e.fr && e.cat < PC_N) {   /* (rtperf) per game frame */
                        const double ms = (double)(t[e.q1] - t[e.q0]) * (double)ts_period_ns * 1e-6;
                        PfAcc &a = pf_acc[e.fr];
                        a.tot += ms;
                        if (e.cat == PC_RT || e.cat == PC_RTR || e.cat == PC_RTGI || e.cat == PC_RTF) a.rt += ms;
                    }
                    p_n[e.cat]++;
                    p_px[e.cat] += e.px;
                }
        s.qn = 0;
        s.ev.clear();
    }
    void prof_print()
    {
        double tot = 0;
        for (int c = 0; c < PC_N; c++) tot += p_ms[c];
        fprintf(stderr, "gpu profile (GPU ms; draws by rov/direct/decoded/exact/textured):\n");
        for (int c = 0; c < PC_NSUB; c++) {
            if (!p_n[c]) continue;
            char nm[64];
            if (c < 32)
                snprintf(nm, sizeof nm, "draw%s%s%s%s%s", c & 1 ? " rov" : "", c & 2 ? " direct" : "", c & 4 ? " decoded" : "",
                         c & 8 ? " exact" : "", c & 16 ? " tex" : " flat");
            else
                snprintf(nm, sizeof nm, "%s", c == PC_DECODE ? "decode" : c == PC_WB ? "write-back" : c == PC_LOAD ? "load"
                                              : c == PC_DISPLAY ? "display+copy" : c == PC_NR ? "native model draws" : c == PC_RT ? "ray tracing: BLAS + TLAS builds"
                                              : c == PC_RTR ? "ray tracing: receiver draws" : c == PC_STPUT ? "store put (scatter)"
                                              : c == PC_STRD ? "store read (early copies)"
                                              : c == PC_RTGI ? "ray tracing: GI half-res pass" : c == PC_RTF ? "ray tracing: GI a-trous filter"   /* (rtperf) */
                                              : c == PC_RTB ? "  (of builds: map BLAS)" : c == PC_RTD ? "  (of builds: characters)"
                                              : c == PC_RTT ? "  (of builds: TLAS)" : "snapshot / target copy");
            fprintf(stderr, "  %-36s %8llu calls %10.1f ms %5.1f%% %8.3f ms/call %10.1f Mpx\n", nm, (unsigned long long)p_n[c], p_ms[c],
                    tot > 0 ? 100.0 * p_ms[c] / tot : 0.0, p_ms[c] / (double)p_n[c], p_px[c] / 1e6);
        }
        fprintf(stderr, "  total %.1f ms\n", tot);
        if (pf_acc.size() > 2) {   /* (rtperf) per game frame: median / p90 (the first and last frame left out) */
            std::vector<double> a, b;
            for (auto it = std::next(pf_acc.begin()); it != std::prev(pf_acc.end()); ++it) { a.push_back(it->second.tot); b.push_back(it->second.rt); }
            std::sort(a.begin(), a.end());
            std::sort(b.begin(), b.end());
            const size_t n = a.size();
            fprintf(stderr, "  per frame (%zu): GPU median %.3f p90 %.3f ms; ray tracing median %.3f p90 %.3f ms\n", n, a[n / 2],
                    a[n * 9 / 10], b[n / 2], b[n * 9 / 10]);
            const char *fe = getenv("RG_PROF_FRAMES");   /* (rtperf) the series: record frame, GPU ms, ray-tracing ms (tools/rt/rt_prof.py) */
            FILE *ff = fe && *fe ? fopen(fe, "w") : NULL;
            if (ff) {
                for (auto &kv : pf_acc) fprintf(ff, "%u\t%.4f\t%.4f\n", kv.first, kv.second.tot, kv.second.rt);
                fclose(ff);
            }
        }
    }
    void disp_end(double px)
    {
        if (disp_q0 != ~0ull) pev_add(PC_DISPLAY, disp_q0, px);
        disp_q0 = ~0ull;
    }

    /* host-visible ring: n bytes at an offset aligned to al (b, off, host pointer p; p NULL: out of
     * memory).  A request larger than a quarter of the ring gets its own staging buffer, freed
     * with the current submission. */
    struct RA { VkBuffer b; VkDeviceSize off; uint8_t *p; };
    RA ring_alloc(VkDeviceSize n, VkDeviceSize al)
    {
        if (n > ring.size / 4) {
            Buf t;
            if (!buf_make(t, n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 1))
                return RA{ VK_NULL_HANDLE, 0, NULL };
            RA r = { t.b, 0, t.map };
            buf_defer(t);
            return r;
        }
        if (al < 16) al = 16;
        VkDeviceSize off = (ring_head + al - 1) & ~(al - 1);
        if (off + n > ring.size) {
            /* wrap: every earlier user of the ring must be done (the current recording too) */
            st_n[ST_WRAP]++;
            wait_all();
            off = 0;
        }
        ring_head = off + n;
        return RA{ ring.b, off, ring.map + off };
    }
    RA ring_put(const void *src, VkDeviceSize n, VkDeviceSize al)
    {
        RA r = ring_alloc(n, al);
        if (r.p) memcpy(r.p, src, (size_t)n);
        return r;
    }

    /* ---- synchronisation ---- */
    /* (gfxperf) $RG_VK_MEAS_BARSKIP=bits, MEASUREMENT ONLY (races: a wrong picture): skip the
     * barriers of begin_rp (1) / of every other operation (2) to bound what they cost; (perf lane) by kind: 4 dispatches
     * (kind 5), 8 decodes (4), 16 transfers (3, 6), 32 store_put's own (store_bar), 64 the global ones asked as kind 2 */
    int meas_barskip = -1;
    /* kind: 1 = draws next (begin_rp), 2 = any operation, 3 = a transfer into / out of images only,
     * 4 = a compute dispatch writing an image only (a texture decode), 5 = any other compute dispatch
     * (gfxperf4, $RG_VK_CBAR; 2 with it off), 6 = a transfer reading / writing buffers (gfxperf6,
     * $RG_VK_CBAR bit 8: the local-memory snapshot copy and the transfer batch's copies; 2 with it off) */
    void barrier(int kind = 2)
    {
        if (!dirty) return;
        if (meas_barskip < 0) { const char *e = getenv("RG_VK_MEAS_BARSKIP"); meas_barskip = e ? atoi(e) : 0; }
        if ((meas_barskip & (kind == 1 ? 1 : 2)) || ((meas_barskip & 4) && kind == 5) || ((meas_barskip & 8) && kind == 4) ||
            ((meas_barskip & 16) && (kind == 3 || kind == 6)) || ((meas_barskip & 64) && kind == 2)) { dirty = dirty_other = dirty_gfx = dirty_ximg = dirty_cimg = dirty_cbuf = dirty_xbuf = false; return; }
        st_n[ST_BARRIER]++;
        if (gfxbar < 0) { const char *e = getenv("RG_VK_GFXBAR"); gfxbar = e ? atoi(e) : 7; }
        /* (gfxperf4, docs/NATIVE-RENDER.md "GPU throughput 4") $RG_VK_CBAR: a compute dispatch next
         * (kind 5; 4 = a decode) after only draws / image transfers / dispatches: their stages and
         * writes before the compute stage's reads and writes.  Draws or an image transfer next after
         * a dispatch that may have written buffers: the global barrier, as before */
        if (kind == 5 && (!(cbar_bits() & 1) || !gfxbar)) kind = 2;
        /* (gfxperf6, docs/NATIVE-RENDER.md "GPU throughput 5") $RG_VK_CBAR bit 8: a buffer transfer
         * next (kind 6) after only draws / image transfers / dispatches / buffer copies: their stages
         * and writes before the transfer's reads and writes (any resource: a memory barrier) */
        if (kind == 6 && (!(cbar_bits() & 8) || !gfxbar)) kind = 2;
        if (!dirty_other && ((kind == 1 && (gfxbar & 1) && !dirty_cbuf && !dirty_xbuf) || (kind == 3 && (gfxbar & 2) && !dirty_cbuf && !dirty_xbuf) ||
                             (kind == 4 && (gfxbar & 4)) || kind == 5 || kind == 6)) {
            /* (gfxperf, docs/NATIVE-RENDER.md "GPU throughput 2") only draws and image transfers
             * (copies, clears) since the last barrier: their stages and writes before the next
             * operation's.  Draws next: their fragment work and attachment access (the vertex and
             * geometry stages read only vertex buffers and constants, which neither writes, so
             * the next draws' vertex work need not wait); an image transfer next: the transfer */
            st_n[kind == 1 ? ST_GFXBAR : kind == 3 || kind == 6 ? ST_XBAR : kind == 4 ? ST_CBAR : ST_KBAR]++;
            const VkPipelineStageFlags fs = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            VkPipelineStageFlags src = (dirty_gfx ? fs : 0u) | (dirty_ximg || dirty_xbuf ? VK_PIPELINE_STAGE_TRANSFER_BIT : 0u) |
                                       (dirty_cimg || dirty_cbuf ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : 0u);
            VkMemoryBarrier gb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            gb.srcAccessMask = (dirty_gfx ? VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : 0u) |
                               (dirty_ximg || dirty_xbuf ? VK_ACCESS_TRANSFER_WRITE_BIT : 0u) | (dirty_cimg || dirty_cbuf ? VK_ACCESS_SHADER_WRITE_BIT : 0u);
            VkPipelineStageFlags dst = kind == 1 ? fs : kind == 3 || kind == 6 ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            gb.dstAccessMask = kind == 1 ? VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                                           VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                           VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | (clr_ok ? VK_ACCESS_INPUT_ATTACHMENT_READ_BIT : 0u)   /* (gfxperf9) */
                                         : kind == 3 || kind == 6 ? VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT
                                                     : VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            if (!src) src = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            vkCmdPipelineBarrier(cb(), src, dst, 0, 1, &gb, 0, NULL, 0, NULL);
            if (dst & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT) st_pend &= ~stp_of(src);   /* (perf lane) */
            dirty = dirty_gfx = dirty_ximg = dirty_cimg = dirty_cbuf = dirty_xbuf = false;
            return;
        }
        if (st_on < 0) { const char *e = getenv("RG_VK_STATS"); st_on = e && e[0] == '1'; }
        if (st_on > 0) {
            /* (gfxperf4, RG_VK_STATS) global barriers by (what wrote "other" since the last
             * barrier: line, -1 a new command buffer, -2 CLUT uploads; the next operation: line,
             * 0 draws, -2 CLUT uploads) */
            char k[48];
            snprintf(k, sizeof k, "%d%s -> %d", dirty_other ? other_site : 0, dirty_other ? "" : "(none)", kind == 1 ? 0 : bar_site);
            st_gbar[k]++;
        }
        VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        dirty = dirty_other = dirty_gfx = dirty_ximg = dirty_cimg = dirty_cbuf = dirty_xbuf = false;
        st_pend = 0;   /* (perf lane) */
    }
    /* (perf lane, out/emurt/lanes/perf/REPORT.md source B) the store's own hazard tracking for its uploads (store_put's
     * CS_store_scatter): st_pend = the pipeline stages that read or wrote the store buffer and are not yet ordered
     * before the compute stage by a barrier (set by push() when the store is bound, by the transfers that touch it;
     * cleared by every barrier above whose destination includes compute, for its source stages).  A scatter waits
     * for those stages only (none: no barrier at all) instead of taking barrier(5) after every draw since the last
     * barrier: the scatter writes only the store and reads only its upload ring (host-written before the submission),
     * so its hazards are the store's earlier readers and writers.  Its writes are then dirty as any dispatch's
     * (post_op_cbuf): the next reader of the store takes its barrier as before.  $RG_VK_PUTBAR=0: barrier(5), as before */
    enum { STP_GFX = 1, STP_COMP = 2, STP_XFER = 4 };
    uint32_t st_pend = 0;
    bool st_bound = false;
    int putbar = -1;
    uint64_t n_put_nobar = 0, n_put_bar = 0;
    static uint32_t stp_of(VkPipelineStageFlags f)
    {
        uint32_t r = 0;
        if (f & VK_PIPELINE_STAGE_ALL_COMMANDS_BIT) return STP_GFX | STP_COMP | STP_XFER;
        /* (graphics: the store is accessed only in the vertex / fragment shader stages; a source scope with the
         * fragment stage orders the earlier vertex work too, as it logically precedes it) */
        if (f & (VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT)) r |= STP_GFX;
        if (f & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT) r |= STP_COMP;
        if (f & VK_PIPELINE_STAGE_TRANSFER_BIT) r |= STP_XFER;
        return r;
    }
    void store_bar()
    {
        if (meas_barskip < 0) { const char *e = getenv("RG_VK_MEAS_BARSKIP"); meas_barskip = e ? atoi(e) : 0; }
        if (!st_pend || (meas_barskip & 32)) { n_put_nobar++; return; }   /* ($RG_VK_MEAS_BARSKIP bit 32: measurement only) */
        n_put_bar++;
        st_n[ST_BARRIER]++;
        st_n[ST_KBAR]++;
        VkPipelineStageFlags src = 0;
        VkMemoryBarrier b = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        /* (the store is read and written by graphics only in the fragment stage: rt_load_ / compose's PS_store_*) */
        if (st_pend & STP_GFX) { src |= VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; b.srcAccessMask |= VK_ACCESS_SHADER_WRITE_BIT; }
        if (st_pend & STP_COMP) { src |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT; b.srcAccessMask |= VK_ACCESS_SHADER_WRITE_BIT; }
        if (st_pend & STP_XFER) { src |= VK_PIPELINE_STAGE_TRANSFER_BIT; b.srcAccessMask |= VK_ACCESS_TRANSFER_WRITE_BIT; }
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cb(), src, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0, NULL, 0, NULL);
        st_pend = 0;
    }
    int other_site = 0, bar_site = 0;
    std::map<std::string, std::pair<uint64_t, uint64_t>> st_disp;   /* (perf lane, RG_VK_STATS) dispatches by shader: count, barrier before */
    void disp_count(const char *name, bool bar)
    {
        if (st_on < 0) { const char *e = getenv("RG_VK_STATS"); st_on = e && e[0] == '1'; }
        if (st_on > 0) { std::pair<uint64_t, uint64_t> &k = st_disp[name]; k.first++; k.second += bar; }
    }
    std::map<std::string, uint64_t> st_gbar;
    void pre_op_at(int line, int next = 2)   /* next: barrier()'s kind of the operation that follows */
    {
        cb();
        rp_break(line);
        end_rp();
        bar_site = line;
        barrier(next);
        clut_flush();
    }
    /* CLUT uploads (set_clut / set_clut_part) wait here until the next operation outside a
     * rendering instance: vkCmdUpdateBuffer cannot run inside one, and native draws do not read
     * the CLUT buffer (decodes, CLUT loads and reads do, all through pre_op), so a CLUT change
     * between draws no longer ends the instance (docs/NATIVE-RENDER.md "Throughput") */
    struct ClutUp { uint32_t off, n; uint32_t w[256]; };
    std::vector<ClutUp> clut_pend;
    void clut_flush()
    {
        if (clut_pend.empty()) return;
        const bool ub_narrow = (cbar_bits() & 2) && gfxbar && !dirty;
        if (ub_narrow) {
            /* (gfxperf4, $RG_VK_CBAR bit 2) the CLUT buffer's earlier readers (compute, transfers) done
             * before the uploads overwrite it, whatever the barrier before was narrowed to */
            st_n[ST_BARRIER]++;
            VkMemoryBarrier wb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            wb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            wb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 1, &wb, 0, NULL, 0, NULL);
        }
        for (const ClutUp &u : clut_pend) vkCmdUpdateBuffer(cb(), clut.b, u.off * 4u, u.n * 4u, u.w);
        clut_pend.clear();
        if (ub_narrow) {
            /* (gfxperf4, $RG_VK_CBAR bit 2) nothing else written since pre_op's barrier: only the
             * uploads, before the CLUT buffer's readers and writers (decodes and CLUT loads in
             * compute, read-backs and further uploads as transfers; no draw binds it) */
            st_n[ST_BARRIER]++;
            st_n[ST_UBAR]++;
            VkMemoryBarrier ub = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            ub.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            ub.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 1, &ub, 0, NULL, 0, NULL);
            return;
        }
        dirty = true;
        dirty_other = true;
        other_site = -2;   /* (RG_VK_STATS: CLUT uploads) */
        bar_site = -2;
        barrier();
    }
    void post_op(int site = __builtin_LINE()) { dirty = true; dirty_other = true; other_site = site; }
    void post_op_img() { dirty = true; dirty_ximg = true; }   /* (after a transfer that wrote images only) */
    void post_op_cimg() { dirty = true; dirty_cimg = true; }  /* (after a dispatch that wrote images only) */
    void post_op_cbuf() { dirty = true; dirty_cbuf = true; }  /* (gfxperf4: after any other dispatch, $RG_VK_CBAR) */

    void end_rp()
    {
        if (!in_rp) return;
        vkCmdEndRendering(subs[ci].cb);
        in_rp = false;
    }
    /* a rendering instance on these attachments (kept across draws with the same ones) */
    void begin_rp(VkImageView c, VkImageView d, int w, int h, int noatt)
    {
        cb();
        if (in_rp && rp.c == c && rp.d == d && rp.w == w && rp.h == h && rp.noatt == noatt) return;
        if (st_on < 0) { const char *e = getenv("RG_VK_STATS"); st_on = e && e[0] == '1'; }
        if (in_rp && st_on) {
            int cls = rp_next_ct < 0 || rp_ct < 0 ? 3 : rp_next_ct != rp_ct ? 2 : rp_next_crov != rp_crov ? 0 : 1;
            st_sw[cls]++;
            if (cls == 2 && rp_next_ct == rp_ct_prev) {
                st_sw[4]++;
                const Target &ta = targets[rp_ct], &tb = targets[rp_next_ct];
                char k[96];
                snprintf(k, sizeof k, "%dx%d%s%s -> %dx%d%s%s", ta.w, ta.h, ta.depth ? "z" : "", rp_crov ? "v" : "", tb.w, tb.h,
                         tb.depth ? "z" : "", rp_next_crov ? "v" : "");
                st_pp[k]++;
            }
        }
        if (st_on && !in_rp && rp_brk_line >= 0 && rp.c == c && rp.d == d && rp.w == w && rp.h == h && rp.noatt == noatt) st_resume[rp_brk_line]++;
        rp_brk_line = -1;
        if (rp_next_ct != rp_ct) rp_ct_prev = rp_ct;
        rp_ct = rp_next_ct;
        rp_crov = rp_next_crov;
        rp_next_ct = -1;
        rp_break(0);
        end_rp();
        barrier(1);
        VkRenderingAttachmentInfo ca = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        ca.imageView = c;
        ca.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingAttachmentInfo da = ca;
        da.imageView = d;
        VkRenderingInfo ri = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea.extent = { (uint32_t)w, (uint32_t)h };
        ri.layerCount = 1;
        ri.colorAttachmentCount = c ? 1 : 0;
        ri.pColorAttachments = c ? &ca : NULL;
        ri.pDepthAttachment = d ? &da : NULL;
        vkCmdBeginRendering(subs[ci].cb, &ri);
        clr_dirty = clr_war = false;   /* (gfxperf9) earlier writes: barrier(1) above */
        clr_box.clear();
        st_n[ST_RP]++;
        in_rp = true;
        rp.c = c; rp.d = d; rp.w = w; rp.h = h; rp.noatt = noatt;
        dirty = true;
        dirty_gfx = true;
    }

    /* ======================================================== programs and pipelines */
    /* VS_nr + GS_nr + pixel shader b (a mesh with the VU clipper) */
    Prog *prog_gs(const Shader *b)
    {
        auto it = progs_gs.find(b);
        if (it != progs_gs.end()) return it->second;
        Prog *p = prog(&sh_vs_nr, b, &sh_gs_nr);
        progs_gs[b] = p;
        return p;
    }
    Prog *prog_gs_rt(const Shader *b)   /* VS_nr_rt + GS_nr_rt + b (ray tracing) */
    {
        auto it = progs_gs_rt.find(b);
        if (it != progs_gs_rt.end()) return it->second;
        Prog *p = prog(&sh_vs_nr_rt, b, &sh_gs_nr_rt);
        progs_gs_rt[b] = p;
        return p;
    }
    Prog *prog(const Shader *a, const Shader *b, const Shader *g = NULL)
    {
        if (!g) {
            auto it = progs.find(std::make_pair(a, b));
            if (it != progs.end()) return it->second;
        }
        Prog *p = new Prog();
        if (a->stage == VK_SHADER_STAGE_COMPUTE_BIT) p->cs = a;
        else { p->vs = a; p->ps = b; p->gs = g; }
        const Shader *ss[3] = { a, b, g };
        for (const Shader *s : ss) {
            if (!s) continue;
            for (const Bind &bd : s->binds) {
                bool have = false;
                for (Bind &e : p->binds) if (e.binding == bd.binding) have = true;
                if (!have) p->binds.push_back(bd);
            }
        }
        std::vector<VkDescriptorSetLayoutBinding> lb;
        VkShaderStageFlags st = p->cs ? VK_SHADER_STAGE_COMPUTE_BIT : VK_SHADER_STAGE_ALL_GRAPHICS;
        for (const Bind &bd : p->binds) {
            VkDescriptorSetLayoutBinding x = {};
            x.binding = bd.binding;
            x.descriptorType = bd.type;
            x.descriptorCount = 1;
            x.stageFlags = st;
            if (bd.type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT) x.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;   /* (gfxperf9) */
            lb.push_back(x);
        }
        VkDescriptorSetLayoutCreateInfo dl = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
        dl.bindingCount = (uint32_t)lb.size();
        dl.pBindings = lb.data();
        vkCreateDescriptorSetLayout(dev, &dl, NULL, &p->dsl);
        VkPipelineLayoutCreateInfo pl = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &p->dsl;
        vkCreatePipelineLayout(dev, &pl, NULL, &p->pl);
        if (p->cs) {
            VkComputePipelineCreateInfo ci_ = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
            ci_.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            ci_.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            ci_.stage.module = a->m;
            ci_.stage.pName = a->entry;
            ci_.layout = p->pl;
            DL_MX0;
            {
                FpuKeep fk("vkCreateComputePipelines");
                if (vkCreateComputePipelines(dev, pcache, 1, &ci_, NULL, &p->comp) != VK_SUCCESS) p->comp = VK_NULL_HANDLE;
            }
            DL_MX1("vkCreateComputePipelines");
        }
        if (!g) progs[std::make_pair(a, b)] = p;
        return p;
    }

    VkPipeline gpipe(const GKey &k)
    {
        pc_lookup++;
        if (gp_last_ok > 0 && memcmp(&k, &gp_last_key, sizeof k) == 0) { pc_short++; return gp_last; }
        auto it = gpipes.find(k);
        if (it != gpipes.end()) {
            if (gp_last_ok >= 0) { gp_last_key = k; gp_last = it->second; gp_last_ok = 1; }
            return it->second;
        }
        const Prog *p = k.p;
        VkPipelineShaderStageCreateInfo st[3] = {};
        const int nst = p->gs ? 3 : 2;
        for (int i = 0; i < nst; i++) {
            const Shader *s = i == 0 ? p->vs : i == 1 ? p->ps : p->gs;
            st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            st[i].stage = s->stage;
            st[i].module = s->m;
            st[i].pName = s->entry;
        }
        VkVertexInputBindingDescription vb = {};
        VkVertexInputAttributeDescription va[6] = {};
        uint32_t nva = 0;
        auto attr = [&](const char *sem, VkFormat f, uint32_t off) {
            uint32_t loc = p->vs->input_loc(sem);
            if (loc == ~0u) return;
            va[nva].location = loc;
            va[nva].binding = 0;
            va[nva].format = f;
            va[nva].offset = off;
            nva++;
        };
        if (k.vin == 1) {
            vb.stride = 28;
            attr("POSITION", VK_FORMAT_R16G16B16A16_SINT, 0);
            attr("NORMAL", VK_FORMAT_R8G8B8A8_SINT, 8);
            attr("TEXCOORD0", VK_FORMAT_R16G16_SINT, 12);
            attr("COLOR", VK_FORMAT_R8G8B8A8_UINT, 16);
            attr("BLENDINDICES", VK_FORMAT_R8G8B8A8_UINT, 20);
            attr("BLENDWEIGHT", VK_FORMAT_R8G8B8A8_UINT, 24);
        } else if (k.vin == 2) {
            vb.stride = (uint32_t)sizeof(GpuImVtx);
            attr("POSITION", VK_FORMAT_R32G32_SFLOAT, 0);
            attr("BLENDINDICES", VK_FORMAT_R32_UINT, 8);
            attr("COLOR", VK_FORMAT_R8G8B8A8_UINT, 12);
            attr("TEXCOORD0", VK_FORMAT_R32G32B32_SFLOAT, 16);
            attr("TEXCOORD1", VK_FORMAT_R32_UINT, 28);
        }
        VkPipelineVertexInputStateCreateInfo vi = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        if (k.vin) {
            vi.vertexBindingDescriptionCount = 1;
            vi.pVertexBindingDescriptions = &vb;
            vi.vertexAttributeDescriptionCount = nva;
            vi.pVertexAttributeDescriptions = va;
        }
        VkPipelineInputAssemblyStateCreateInfo ia = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        vp.viewportCount = 1;
        vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.depthClampEnable = k.clamp ? VK_TRUE : VK_FALSE;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = k.cull == 1 ? VK_CULL_MODE_FRONT_BIT : k.cull == 2 ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_CLOCKWISE;   /* D3D FrontCounterClockwise = FALSE (the image is not flipped) */
        rs.depthBiasEnable = k.bias ? VK_TRUE : VK_FALSE;
        rs.depthBiasConstantFactor = (float)k.bias;
        VkDepthBiasRepresentationInfoEXT brep = { VK_STRUCTURE_TYPE_DEPTH_BIAS_REPRESENTATION_INFO_EXT };
        if (k.bias && k.brep) {
            brep.depthBiasRepresentation = VK_DEPTH_BIAS_REPRESENTATION_FLOAT_EXT;
            rs.pNext = &brep;
        }
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        ds.depthTestEnable = k.zt ? VK_TRUE : VK_FALSE;
        ds.depthWriteEnable = k.zw ? VK_TRUE : VK_FALSE;
        ds.depthCompareOp = (VkCompareOp)k.zf;
        VkPipelineColorBlendAttachmentState ba = {};
        ba.blendEnable = k.blend ? VK_TRUE : VK_FALSE;
        ba.srcColorBlendFactor = (VkBlendFactor)k.sb;
        ba.dstColorBlendFactor = (VkBlendFactor)k.db;
        ba.colorBlendOp = (VkBlendOp)k.op;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        ba.alphaBlendOp = VK_BLEND_OP_ADD;
        ba.colorWriteMask = k.cmask & 15u;   /* 1 R 2 G 4 B 8 A, as D3D */
        VkPipelineColorBlendStateCreateInfo cbs = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cbs.attachmentCount = k.cf != VK_FORMAT_UNDEFINED ? 1 : 0;
        cbs.pAttachments = &ba;
        VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkFormat cf = (VkFormat)k.cf;
        VkPipelineRenderingCreateInfo ri = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        ri.colorAttachmentCount = k.cf != VK_FORMAT_UNDEFINED ? 1 : 0;
        ri.pColorAttachmentFormats = &cf;
        ri.depthAttachmentFormat = (VkFormat)k.df;
        VkGraphicsPipelineCreateInfo gi = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        gi.pNext = &ri;
        gi.stageCount = (uint32_t)nst;
        gi.pStages = st;
        gi.pVertexInputState = &vi;
        gi.pInputAssemblyState = &ia;
        gi.pViewportState = &vp;
        gi.pRasterizationState = &rs;
        gi.pMultisampleState = &ms;
        gi.pDepthStencilState = &ds;
        gi.pColorBlendState = &cbs;
        gi.pDynamicState = &dy;
        gi.layout = p->pl;
        /* (gfxquick) creation feedback: did the pipeline cache already hold it */
        VkPipelineCreationFeedback fb = {}, fbs[3] = {};
        VkPipelineCreationFeedbackCreateInfo fbi = { VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO };
        fbi.pPipelineCreationFeedback = &fb;
        fbi.pipelineStageCreationFeedbackCount = (uint32_t)nst;
        fbi.pPipelineStageCreationFeedbacks = fbs;
        ri.pNext = &fbi;
        VkPipeline pp = VK_NULL_HANDLE;
        DL_MX0;
        const auto pc_t0 = std::chrono::steady_clock::now();
        {
            FpuKeep fk("vkCreateGraphicsPipelines");
            if (vkCreateGraphicsPipelines(dev, pcache, 1, &gi, NULL, &pp) != VK_SUCCESS) pp = VK_NULL_HANDLE;
        }
        DL_MX1("vkCreateGraphicsPipelines");
        pc_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pc_t0).count();
        pc_n++;
        if ((fb.flags & VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT) && (fb.flags & VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT)) pc_hit++;
        gpipes[k] = pp;
        if (gp_last_ok >= 0) { gp_last_key = k; gp_last = pp; gp_last_ok = 1; }
        return pp;
    }
    static GKey key0(const Prog *p)
    {
        GKey k;
        memset(&k, 0, sizeof k);
        k.p = p;
        k.cmask = 15;
        k.zf = VK_COMPARE_OP_ALWAYS;
        return k;
    }

    /* ---- slots (D3D registers) ---- */
    void slots_clear() { memset(slots, 0, sizeof slots); st_bound = false; }
    void set_buf(int b, VkBuffer buf, VkDeviceSize off, VkDeviceSize range)
    {
        Slot &s = slots[b]; s.buf = buf; s.off = off; s.range = range;
        if (buf && buf == st.b) st_bound = true;   /* (perf lane) the store bound: push() records the stage */
    }
    void set_ubo(int reg, const void *data, VkDeviceSize n)
    {
        RA r = ring_put(data, n, lim.minUniformBufferOffsetAlignment);
        set_buf(B_CB + reg, r.b, r.off, n);
    }
    void set_tbuf(int b, VkBufferView v) { slots[b].bv = v; }
    void set_img(int b, VkImageView v) { slots[b].iv = v; }
    void set_smp(int reg, VkSampler s) { slots[B_S + reg].smp = s; }

    void push(const Prog *p, VkPipelineBindPoint bp)
    {
        if (st_bound) st_pend |= bp == VK_PIPELINE_BIND_POINT_COMPUTE ? STP_COMP : STP_GFX;   /* (perf lane) */
        VkWriteDescriptorSet w[B_N];
        VkDescriptorBufferInfo bi[B_N];
        VkDescriptorImageInfo ii[B_N];
        VkBufferView bv[B_N];
        VkWriteDescriptorSetAccelerationStructureKHR wa[B_N];
        VkAccelerationStructureKHR asv[B_N];
        uint32_t n = 0;
        for (const Bind &b : p->binds) {
            const Slot &s = slots[b.binding];
            VkWriteDescriptorSet &x = w[n];
            memset(&x, 0, sizeof x);
            x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            x.dstBinding = b.binding;
            x.descriptorCount = 1;
            x.descriptorType = b.type;
            switch (b.type) {
            case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                bi[n].buffer = s.buf ? s.buf : dummy_buf.b;
                bi[n].offset = s.buf ? s.off : 0;
                bi[n].range = s.buf ? s.range : VK_WHOLE_SIZE;
                x.pBufferInfo = &bi[n];
                break;
            case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
            case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
                bv[n] = s.bv ? s.bv : dummy_buf.view;
                x.pTexelBufferView = &bv[n];
                break;
            case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
                ii[n].sampler = VK_NULL_HANDLE;
                ii[n].imageView = s.iv ? s.iv : dummy_rgba.v;
                ii[n].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
                x.pImageInfo = &ii[n];
                break;
            case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
                ii[n].sampler = VK_NULL_HANDLE;
                ii[n].imageView = s.iv ? s.iv : (b.fmt == 3 ? dummy_r32f.v : dummy_rgba.uv);
                ii[n].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
                x.pImageInfo = &ii[n];
                break;
            case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:   /* (gfxperf9) the instance's colour attachment */
                if (!s.iv) continue;
                ii[n].sampler = VK_NULL_HANDLE;
                ii[n].imageView = s.iv;
                ii[n].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
                x.pImageInfo = &ii[n];
                break;
            case VK_DESCRIPTOR_TYPE_SAMPLER:
                ii[n].sampler = s.smp ? s.smp : smp_lin;
                ii[n].imageView = VK_NULL_HANDLE;
                x.pImageInfo = &ii[n];
                break;
            case VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR:
                asv[n] = s.as ? s.as : rt_tlas.as;
                if (!asv[n]) continue;
                memset(&wa[n], 0, sizeof wa[n]);
                wa[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
                wa[n].accelerationStructureCount = 1;
                wa[n].pAccelerationStructures = &asv[n];
                x.pNext = &wa[n];
                break;
            default:
                continue;
            }
            n++;
        }
        if (n) vkCmdPushDescriptorSetKHR(subs[ci].cb, bp, p->pl, 0, n, w);
    }

    void dispatch(const Shader &cs, uint32_t gx, uint32_t gy, uint32_t gz, bool img_only = false)
    {
        Prog *p = prog(&cs, NULL);
        if (!p->comp) return;
        cbar_bits();
        const uint64_t nb0 = st_n[ST_BARRIER];
        pre_op_at(__LINE__, img_only ? 4 : 5);
        disp_count(cs.entry, st_n[ST_BARRIER] != nb0);   /* (perf lane) */
        VkCommandBuffer c = cb();
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, p->comp);
        bound_pipe = VK_NULL_HANDLE;
        push(p, VK_PIPELINE_BIND_POINT_COMPUTE);
        vkCmdDispatch(c, gx, gy, gz);
        st_n[ST_DISPATCH]++;
        if (img_only) post_op_cimg();
        else if (cbar & 1) post_op_cbuf();
        else post_op();
    }

    void set_vp_sc(int vw, int vh, int x0, int y0, int x1, int y1, int tw, int th)
    {
        VkViewport v = { 0.0f, 0.0f, (float)vw, (float)vh, 0.0f, 1.0f };
        vkCmdSetViewport(subs[ci].cb, 0, 1, &v);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > tw) x1 = tw;
        if (y1 > th) y1 = th;
        if (x1 < x0) x1 = x0;
        if (y1 < y0) y1 = y0;
        VkRect2D r = { { x0, y0 }, { (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) } };
        vkCmdSetScissor(subs[ci].cb, 0, 1, &r);
    }
    /* (gfxperf9, $RG_VK_CLR) the by-region barrier inside a rendering instance: earlier draws' colour attachment
     * writes before later input-attachment reads and attachment accesses, earlier reads before later writes */
    void clr_bar(int why)
    {
        VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_INPUT_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        const VkPipelineStageFlags fs = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        vkCmdPipelineBarrier(subs[ci].cb, fs, fs, VK_DEPENDENCY_BY_REGION_BIT, 1, &mb, 0, NULL, 0, NULL);
        clr_n[why]++;
    }
    void clr_barrier(int why)   /* (gfxperf9) ... before the next draw: nothing pending after it */
    {
        clr_bar(why);
        clr_dirty = clr_war = false;
        clr_box.clear();
    }
    /* (gfxperf9) any other draw recorded into the current instance (after its begin_rp): it may write the attachment */
    void clr_other()
    {
        if (clr_war && !(clr_bits & 2)) clr_barrier(5);
        clr_war = false;
        clr_box.clear();
        clr_dirty = true;
    }
    /* (gfxperf9) the units of an immediate draw (as nr_d3d11.cpp im_disjoint: the two triangles of a sprite = one
     * unit) as boxes in GS window units: clr_ubox (x0 x1 y0 y1 kind: 1 triangle, 2 sprite, 10 + n a corner
     * triangle missing corner n) and clr_ufirst (first vertex) */
    void clr_units(const GpuImVtx *v, uint32_t n)
    {
        clr_ubox.clear();
        clr_ufirst.clear();
        const uint32_t nt = n / 3;
        for (uint32_t t = 0; t < nt; t++) {
            const GpuImVtx *p = v + t * 3;
            float x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
            for (int j = 1; j < 3; j++) {
                x0 = p[j].x < x0 ? p[j].x : x0; x1 = p[j].x > x1 ? p[j].x : x1;
                y0 = p[j].y < y0 ? p[j].y : y0; y1 = p[j].y > y1 ? p[j].y : y1;
            }
            int seen = 0, miss = -1;
            for (int j = 0; j < 3; j++) {
                bool cx = p[j].x == x0 || p[j].x == x1, cy = p[j].y == y0 || p[j].y == y1;
                if (!cx || !cy) { seen = -1; break; }
                seen |= 1 << ((p[j].x == x1 ? 1 : 0) | (p[j].y == y1 ? 2 : 0));
            }
            if (seen > 0 && x1 > x0 && y1 > y0 && __builtin_popcount((unsigned)seen) == 3)
                for (int c = 0; c < 4; c++) if (!(seen & (1 << c))) miss = c;
            size_t k = clr_ubox.size();
            if (k && miss >= 0 && clr_ubox[k - 1] == (float)(10 + (miss ^ 3)) && clr_ubox[k - 5] == x0 && clr_ubox[k - 4] == x1 &&
                clr_ubox[k - 3] == y0 && clr_ubox[k - 2] == y1 && clr_ufirst.back() + 3 == t * 3) {
                clr_ubox[k - 1] = 2.0f;   /* the other half of a sprite (the opposite corner missing) */
                continue;
            }
            clr_ubox.push_back(x0); clr_ubox.push_back(x1); clr_ubox.push_back(y0); clr_ubox.push_back(y1);
            clr_ubox.push_back(miss >= 0 ? (float)(10 + miss) : 1.0f);
            clr_ufirst.push_back(t * 3);
        }
    }
    /* (gfxperf9) can units A and B (5 floats each) share a pixel centre?  Sprites may touch (the right / bottom
     * edge is exclusive), anything else needs a gap */
    static bool clr_meet(const float *A, const float *B)
    {
        if (A[4] == 2.0f && B[4] == 2.0f) return !(A[1] <= B[0] || B[1] <= A[0] || A[3] <= B[2] || B[3] <= A[2]);
        return !(A[1] < B[0] || B[1] < A[0] || A[3] < B[2] || B[3] < A[2]);
    }
    /* (gfxperf9) plan a local-read draw (after its begin_rp): the barrier before it, clr_split inside it */
    void clr_plan(const GpuNrDraw &g)
    {
        clr_n[0]++;
        const float mp[6] = { g.cb[11][0], g.cb[11][1], g.cb[11][2], g.cb[11][3], (float)g.vp_w, (float)g.vp_h };
        if (clr_dirty) clr_barrier(1);
        else if (!clr_box.empty() && memcmp(mp, clr_map, sizeof mp)) clr_barrier(3);
        memcpy(clr_map, mp, sizeof mp);
        clr_units(g.im, g.nim);
        for (size_t u = 0; u < clr_ufirst.size(); u++) {
            const float *U = &clr_ubox[u * 5];
            bool hit = clr_box.size() >= 5 * 512;   /* (bounded work: at most 512 units between barriers) */
            for (size_t b = 0; b < clr_box.size() && !hit; b += 5) hit = clr_meet(U, &clr_box[b]);
            if (hit) {
                if (u == 0) clr_barrier(2);                   /* before the draw */
                else { clr_split.push_back(clr_ufirst[u]); clr_box.clear(); }   /* inside it (clr_draw) */
            }
            clr_box.insert(clr_box.end(), U, U + 5);
        }
        clr_dirty = false;
        clr_war = true;
    }
    /* (gfxperf9) vertices [a, b) of an immediate draw: vkCmdDraw(c, b - a, 1, a, 0), with a barrier before each
     * local-read split inside */
    void clr_draw(VkCommandBuffer c, uint32_t a, uint32_t b)
    {
        for (uint32_t s : clr_split) {
            if (s <= a || s >= b) continue;
            vkCmdDraw(c, s - a, 1, a, 0);
            clr_bar(4);
            a = s;
        }
        vkCmdDraw(c, b - a, 1, a, 0);
    }

    /* a full-screen triangle (VS_quad) with the slots set; c / d: attachments of w x h */
    bool quad(const GKey &k, VkImageView c, VkImageView d, int w, int h, int vw, int vh, int x0, int y0, int x1, int y1)
    {
        if (x1 <= x0 || y1 <= y0) return true;
        VkPipeline pp = gpipe(k);
        if (!pp) return false;
        begin_rp(c, d, w, h, 0);
        if (clr_ok) clr_other();   /* (gfxperf9) */
        VkCommandBuffer c_ = subs[ci].cb;
        if (pp != bound_pipe) { vkCmdBindPipeline(c_, VK_PIPELINE_BIND_POINT_GRAPHICS, pp); bound_pipe = pp; }
        push(k.p, VK_PIPELINE_BIND_POINT_GRAPHICS);
        set_vp_sc(vw, vh, x0, y0, x1, y1, w, h);
        vkCmdDraw(c_, 3, 1, 0, 0);
        return true;
    }

    /* ======================================================== mirror */

    /* ======================================================== (gsm stage B) the store */
    bool store_grow(uint32_t cap) override
    {
        Buf n;
        if (!buf_make(n, cap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 0))
            return false;
        pre_op();
        if (st.b) {
            VkBufferCopy c = { 0, 0, st.size };
            vkCmdCopyBuffer(cb(), st.b, n.b, 1, &c);
            VkDeviceSize rest = cap - st.size;
            if (rest) vkCmdFillBuffer(cb(), n.b, st.size, rest, 0);
        } else vkCmdFillBuffer(cb(), n.b, 0, VK_WHOLE_SIZE, 0);
        post_op();
        st_pend |= STP_XFER;   /* (perf lane) */
        if (st.b) buf_defer(st);
        st = n;
        if (getenv("RG_GSM_STORE_LOG")) fprintf(stderr, "gsm store: buffer %u bytes\n", cap);
        return true;
    }
    std::vector<uint32_t> st_dv;   /* (gsm stage C) the scatter's descriptors */
    void store_put(const uint32_t *runs, uint32_t nruns, const uint8_t *blob, uint32_t nblob) override
    {
        if (!st.b || !nruns) return;
        uint64_t q = tr_prof_on ? tr_prof_now() : 0;
        /* (gsm stage C) the ranges (word-aligned) as one CS_store_scatter dispatch, as D3D11's: descriptors (dst, len,
         * src, first word), neighbours in both the store and the blob merged */
        st_dv.clear();
        uint32_t words = 0;
        for (uint32_t i = 0; i < nruns; i++) {
            const uint32_t dst = runs[3 * i], len = (runs[3 * i + 1] + 3u) & ~3u, src = runs[3 * i + 2];
            const size_t n = st_dv.size();
            if (n && st_dv[n - 4] + st_dv[n - 3] == dst && st_dv[n - 2] + st_dv[n - 3] == src) st_dv[n - 3] += len;
            else { st_dv.push_back(dst); st_dv.push_back(len); st_dv.push_back(src); st_dv.push_back(words); }
            words += len / 4u;
        }
        const uint32_t nd = (uint32_t)(st_dv.size() / 4u);
        if (tr_prof_on) { tr_prof_add(TRP_PUT_DESC, q, nd); q = tr_prof_now(); }
        VkDeviceSize al = lim.minStorageBufferOffsetAlignment;
        if (al < 16) al = 16;
        const uint32_t nb = (nblob + 15u) & ~15u;
        RA ra = ring_alloc(nb, al);
        if (!ra.p) return;
        memcpy(ra.p, blob, nblob);
        if (nb > nblob) memset(ra.p + nblob, 0, nb - nblob);
        RA rd = ring_put(st_dv.data(), (VkDeviceSize)nd * 16u, al);
        if (!rd.p) return;
        if (tr_prof_on) { tr_prof_add(TRP_PUT_COPY, q, nblob); q = tr_prof_now(); }
        slots_clear();
        uint32_t uu[8][4] = {};
        uu[0][0] = nd; uu[0][1] = words;
        set_ubo(0, uu, sizeof uu);
        set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);
        set_buf(B_T + 13, ra.b, ra.off, nb);
        set_buf(B_T + 14, rd.b, rd.off, (VkDeviceSize)nd * 16u);
        const uint32_t g = (words + 63u) / 64u;
        if (putbar < 0) { const char *e = getenv("RG_VK_PUTBAR"); putbar = !(e && e[0] == '0'); }
        Prog *pp = putbar ? prog(&sh_cs_st_scatter, NULL) : NULL;
        if (pp && pp->comp) {
            /* (perf lane) the store's own barrier (store_bar), outside a rendering instance; pending CLUT uploads
             * stay pending (the scatter does not read the CLUT buffer; their readers flush them in pre_op) */
            cb();
            rp_break(__LINE__);
            end_rp();
            const uint64_t pq0 = prof ? pts() : ~0ull;
            const uint64_t nb0 = st_n[ST_BARRIER];
            store_bar();
            disp_count("CS_store_scatter(own barrier)", st_n[ST_BARRIER] != nb0);
            VkCommandBuffer c = cb();
            vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, pp->comp);
            bound_pipe = VK_NULL_HANDLE;
            push(pp, VK_PIPELINE_BIND_POINT_COMPUTE);
            vkCmdDispatch(c, g < 16384u ? g : 16384u, (g + 16383u) / 16384u, 1);
            st_n[ST_DISPATCH]++;
            if (cbar_bits() & 1) post_op_cbuf();
            else post_op();
            if (prof) pev_add(PC_STPUT, pq0, (double)words);
        } else dispatch(sh_cs_st_scatter, g < 16384u ? g : 16384u, (g + 16383u) / 16384u, 1);
        if (tr_prof_on) tr_prof_add(TRP_PUT_DISPATCH, q, words);
        n_st_put += nd;
        n_st_put_bytes += nblob;
    }
    bool store_wb(int id, uint32_t bp, uint32_t bw, int psm, const GpuRect &r, uint32_t off, const uint32_t *prev) override
    {
        if (!st.b || id < 0 || (size_t)id >= targets.size()) return false;
        Target &t = targets[id];
        slots_clear();
        uint32_t u[8][4] = {};
        u[0][0] = bp; u[0][1] = bw; u[0][2] = (uint32_t)psm; u[0][3] = (uint32_t)scale;
        u[1][0] = (uint32_t)r.x0; u[1][1] = (uint32_t)r.y0;
        u[1][2] = (uint32_t)(r.x1 - r.x0); u[1][3] = (uint32_t)(r.y1 - r.y0);
        u[2][0] = off;
        if (prev) { u[3][0] = prev[0]; u[3][1] = prev[1]; u[3][2] = prev[2]; u[3][3] = prev[3]; }   /* (perf lane) */
        set_ubo(0, u, sizeof u);
        set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);
        const uint64_t pq0 = prof ? pts() : ~0ull;   /* (perf lane) */
        if (t.depth) {
            set_img(B_T + 1, t.view);
            dispatch(sh_cs_st_wb_depth, (uint32_t)(r.x1 - r.x0 + 7) / 8, (uint32_t)(r.y1 - r.y0 + 7) / 8, 1);
        } else {
            set_img(B_T + 0, t.view);
            dispatch(sh_cs_st_wb_color, (uint32_t)(r.x1 - r.x0 + 7) / 8, (uint32_t)(r.y1 - r.y0 + 7) / 8, 1);
        }
        if (prof) pev_add(PC_WB, pq0, (double)(r.x1 - r.x0) * (r.y1 - r.y0));
        return true;
    }
    bool store_copy(const uint32_t u[3][4], uint32_t off) override
    {
        if (!st.b) return false;
        slots_clear();
        uint32_t uu[8][4] = {};
        memcpy(uu, u, 3 * 16);
        uu[3][0] = off;
        set_ubo(0, uu, sizeof uu);
        set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);
        dispatch(sh_cs_st_copy, (u[1][1] + 7) / 8, (u[1][2] + 7) / 8, 1);
        return true;
    }
    void store_compose(uint32_t block, uint32_t off) override
    {
        if (!st.b) return;
        slots_clear();
        uint32_t uu[8][4] = {};
        uu[0][0] = block; uu[0][1] = off;
        set_ubo(0, uu, sizeof uu);
        set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);
        dispatch(sh_cs_st_compose, 1, 1, 1);
    }
    bool st_read_gpu(uint32_t w0, uint32_t nw, uint32_t at)
    {
        if (!st_out.b && !buf_make(st_out, ST_OUT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0)) return false;
        slots_clear();
        uint32_t uu[8][4] = {};
        uu[0][0] = w0; uu[0][1] = nw; uu[0][2] = at;
        set_ubo(0, uu, sizeof uu);
        set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);
        set_buf(B_U + 7, st_out.b, 0, VK_WHOLE_SIZE);
        const uint32_t g = (nw + 63u) / 64u;
        dispatch(sh_cs_st_read, g < 16384u ? g : 16384u, (g + 16383u) / 16384u, 1);
        return true;
    }
    /* (perf lane) runs cs (srcOffset: store byte, dstOffset: byte in dst, size: bytes; all word-aligned) of the store
     * into dst, a host-read buffer (snap_copy): see there.  The uniforms go into the ring before the barrier and
     * the binds (a ring wrap submits) */
    std::vector<RA> rd_ubo;
    bool st_read_runs(Buf &dst, const std::vector<VkBufferCopy> &cs)
    {
        Prog *p = prog(&sh_cs_st_read, NULL);
        if (!p->comp) return false;
        rd_ubo.clear();
        for (const VkBufferCopy &c : cs) {
            uint32_t uu[8][4] = {};
            uu[0][0] = (uint32_t)c.srcOffset / 4u; uu[0][1] = (uint32_t)c.size / 4u; uu[0][2] = (uint32_t)c.dstOffset;
            RA r = ring_put(uu, sizeof uu, lim.minUniformBufferOffsetAlignment);
            if (!r.p) return false;
            rd_ubo.push_back(r);
        }
        cbar_bits();
        const uint64_t pq0 = prof ? pts() : ~0ull;
        const uint64_t nb0 = st_n[ST_BARRIER];
        pre_op_at(__LINE__, 5);
        disp_count("CS_store_read(snapshot)", st_n[ST_BARRIER] != nb0);
        VkCommandBuffer c = cb();
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, p->comp);
        bound_pipe = VK_NULL_HANDLE;
        for (size_t i = 0; i < cs.size(); i++) {
            slots_clear();
            set_buf(B_CB + 0, rd_ubo[i].b, rd_ubo[i].off, 8u * 16u);
            set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);
            set_buf(B_U + 7, dst.b, 0, VK_WHOLE_SIZE);
            push(p, VK_PIPELINE_BIND_POINT_COMPUTE);
            const uint32_t g = ((uint32_t)cs[i].size / 4u + 63u) / 64u;
            vkCmdDispatch(c, g < 16384u ? g : 16384u, (g + 16383u) / 16384u, 1);
            st_n[ST_DISPATCH]++;
        }
        post_op_cimg();
        if (prof) pev_add(PC_STRD, pq0, (double)cs.size());
        return true;
    }
    bool store_get(uint32_t off, uint32_t len, uint8_t *out) override
    {
        if (!st.b || (uint64_t)off + len > st.size) return false;
        if (!st_rb.b && !buf_make(st_rb, ST_OUT, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2)) return false;
        while (len) {
            const uint32_t n = len < (uint32_t)ST_OUT ? len : (uint32_t)ST_OUT;
            VkBufferCopy c = { off, 0, n };
            pre_op();
            vkCmdCopyBuffer(cb(), st.b, st_rb.b, 1, &c);
            post_op();
            st_pend |= STP_XFER;   /* (perf lane) */
            wait_serial(subs[ci].serial);
            buf_inval(st_rb);
            memcpy(out, st_rb.map, n);
            out += n; off += n; len -= n;
        }
        return true;
    }
    bool store_read(uint32_t w0, uint32_t nw, uint32_t *out) override
    {
        if (!st.b) return false;
        spre();
        if (!st_rb.b && !buf_make(st_rb, ST_OUT, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2)) return false;
        while (nw) {
            const uint32_t n = nw < ST_OUT / 4u ? nw : ST_OUT / 4u;
            if (!st_read_gpu(w0, n, 0)) return false;
            VkBufferCopy c = { 0, 0, (VkDeviceSize)n * 4u };
            pre_op();
            vkCmdCopyBuffer(cb(), st_out.b, st_rb.b, 1, &c);
            post_op();
            wait_serial(subs[ci].serial);
            buf_inval(st_rb);
            memcpy(out, st_rb.map, (size_t)n * 4u);
            out += n; w0 += n; nw -= n;
        }
        return true;
    }



    /* ======================================================== targets */
    bool mk_noclear = false;
    /* (vkdirect) the layout of a new depth target: a D32 attachment without ordered views and in direct
     * mode, else the ordered view's R32_SFLOAT image; mk_dsv 0 / 1: this one (a copy of a target) */
    int mk_dsv = -1;
    bool zwant() const { return mk_dsv >= 0 ? mk_dsv != 0 : (!zrov_ok || vkd_now); }
    bool make_target(Target &t, int depth, int w, int h)
    {
        for (size_t i = 0; i < rt_pool.size(); i++) {
            Target &p = rt_pool[i];
            if (p.depth != depth || p.w != w || p.h != h) continue;
            if (depth && (p.dsv != 0) != zwant()) continue;   /* (vkdirect) */
            t = p;
            rt_pool_bytes -= rt_bytes(p);
            rt_pool.erase(rt_pool.begin() + (long)i);
            t.used = 1;
            n_rt_pool_hits++;
            if (mk_noclear) return true;   /* (rt_clone: overwritten whole at once) */
            if (meas_noclear < 0) { const char *e = getenv("RG_VK_MEAS_NOCLEAR"); meas_noclear = e ? atoi(e) : 0; }
            if (meas_noclear) return true;   /* (gfxperf2, MEASUREMENT ONLY: a reused target keeps its old pixels) */
            pre_op_at(__LINE__, 3);
            clear_img(t.img, t.dsv != 0);
            post_op_img();
            return true;
        }
        t = Target();
        t.used = 1; t.depth = depth; t.w = w; t.h = h; t.sc = scale;
        int W = w * scale, H = h * scale;
        const VkImageUsageFlags XF = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (depth && !zwant()) {
            /* the D32 values (z / 2^32) in an R32_SFLOAT colour image: rendered by loads, tested and
             * written by native draws through a storage view (nr_d3d11.cpp's zrov targets) */
            t.fmt = VK_FORMAT_R32_SFLOAT;
            if (!image_raw(&t.img, &t.al, W, H, t.fmt, XF | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT, false))
                return false;
            t.view = view_make(t.img, t.fmt, VK_IMAGE_ASPECT_COLOR_BIT);
            t.uv = t.view;
        } else if (depth) {
            t.fmt = VK_FORMAT_D32_SFLOAT;
            t.dsv = 1;
            if (!image_raw(&t.img, &t.al, W, H, t.fmt, XF | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, false)) return false;
            t.view = view_make(t.img, t.fmt, VK_IMAGE_ASPECT_DEPTH_BIT);
        } else {
            t.fmt = VK_FORMAT_R8G8B8A8_UNORM;
            if (!image_raw(&t.img, &t.al, W, H, t.fmt, XF | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (rov_ok ? VK_IMAGE_USAGE_STORAGE_BIT : 0u) |
                                                         (clr_ok ? VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT : 0u),   /* (gfxperf9) */
                           rov_ok))
                return false;
            t.view = view_make(t.img, t.fmt, VK_IMAGE_ASPECT_COLOR_BIT);
            if (rov_ok) t.uv = view_make(t.img, VK_FORMAT_R32_UINT, VK_IMAGE_ASPECT_COLOR_BIT);
        }
        if (!t.view) return false;
        clear_img(t.img, t.dsv != 0);
        post_op();
        return true;
    }

    void free_target(Target &t)
    {
        if (t.uv && t.uv != t.view) vkDestroyImageView(dev, t.uv, NULL);
        if (t.view) vkDestroyImageView(dev, t.view, NULL);
        if (t.img) vmaDestroyImage(vma, t.img, t.al);
        if (t.snap_view) vkDestroyImageView(dev, t.snap_view, NULL);
        if (t.snap) vmaDestroyImage(vma, t.snap, t.snap_al);
        t = Target();
    }
    void defer_target(Target &t)
    {
        Del d;
        d.i = t.img; d.a = t.al; d.v[0] = t.view; d.v[1] = t.uv != t.view ? t.uv : VK_NULL_HANDLE;
        if (d.i) defer(d);
        if (t.snap) {
            Del e;
            e.i = t.snap; e.a = t.snap_al; e.v[0] = t.snap_view;
            defer(e);
        }
        t = Target();
    }

    int rt_create(int depth, int w, int h) override
    {
        size_t i = 0;
        while (i < targets.size() && targets[i].used) i++;
        if (i == targets.size()) targets.push_back(Target());
        Target t;
        if (!make_target(t, depth, w, h)) { defer_target(t); return -1; }
        targets[i] = t;
        return (int)i;
    }

    void rt_clear(int id) override
    {
        if (id < 0 || (size_t)id >= targets.size() || !targets[id].used) return;
        pre_op_at(__LINE__, 3);
        clear_img(targets[id].img, targets[id].dsv != 0);
        post_op_img();
    }

    void rt_pool_free()
    {
        for (Target &t : rt_pool) defer_target(t);
        rt_pool.clear();
        rt_pool_bytes = 0;
    }
    void rt_destroy(int id) override
    {
        if (id < 0 || (size_t)id >= targets.size() || !targets[id].used) return;
        if (in_rp && (rp.c == targets[id].view || rp.d == targets[id].view)) end_rp();
        if (rt_pool_on < 0) { const char *e = getenv("RG_GPU_RT_POOL"); rt_pool_on = !(e && e[0] == '0'); }
#if defined(_WIN64)
        if (rg_x64_va_tight(0) && !rt_pool.empty()) rt_pool_free(); if (rt_pool_on && targets[id].img && !destroying && !rg_x64_va_tight(0)) {
#else
#line 1857
        if (rt_pool_on && targets[id].img && !destroying) {
#endif
#line 1858
            if (rt_pool_cap < 0) { const char *e = getenv("RG_GPU_RT_POOL_MB"); rt_pool_cap = (e ? atoll(e) : 512) << 20; }
            /* (lane alistex) a target made before a change of the internal resolution is not kept (nr_d3d11.cpp
             * rt_destroy); $RG_GPU_RT_POOL_ANYSCALE=1: kept anyway (1128a) */
            static int anyscale = -1;
            if (anyscale < 0) { const char *e = getenv("RG_GPU_RT_POOL_ANYSCALE"); anyscale = e && e[0] == '1'; }
            if (!anyscale && targets[id].sc != scale) {
                defer_target(targets[id]);
                targets[id] = Target();
                return;
            }
            int64_t add = rt_bytes(targets[id]);
            while (!rt_pool.empty() && (rt_pool_bytes + add > rt_pool_cap || rt_pool.size() >= 256)) {
                rt_pool_bytes -= rt_bytes(rt_pool.front());
                defer_target(rt_pool.front());
                rt_pool.erase(rt_pool.begin());
            }
            rt_pool_bytes += add;
            rt_pool.push_back(targets[id]);
            targets[id] = Target();
            return;
        }
        defer_target(targets[id]);
    }

    void copy_img(VkImage dst, int dx, int dy, VkImage src, int sx, int sy, int w, int h, bool depth, int site = __builtin_LINE())
    {
        if (w <= 0 || h <= 0) return;
        pre_op_at(site, 3);
        VkImageCopy c = {};
        c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
        c.srcOffset = { sx, sy, 0 };
        c.dstOffset = { dx, dy, 0 };
        c.extent = { (uint32_t)w, (uint32_t)h, 1 };
        vkCmdCopyImage(cb(), src, VK_IMAGE_LAYOUT_GENERAL, dst, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        post_op_img();
    }

    void rt_resize(int id, int w, int h) override
    {
        Target &o = targets[id];
        Target n;
        mk_dsv = o.depth ? o.dsv : -1;   /* (vkdirect) the layout it has */
        const bool mk = make_target(n, o.depth, w, h);
        mk_dsv = -1;
        if (!mk) { defer_target(n); return; }
        int cw = (o.w < w ? o.w : w) * scale, ch = (o.h < h ? o.h : h) * scale;
        copy_img(n.img, 0, 0, o.img, 0, 0, cw, ch, o.dsv != 0);
        if (in_rp && (rp.c == o.view || rp.d == o.view)) end_rp();
        defer_target(o);
        targets[id] = n;
    }

    /* (vkdirect) depth target t in the layout a draw needs: dsv = a D32 attachment (fixed-function test
     * and write: graphics.pipeline = direct), else the R32_SFLOAT image of the ordered depth view.  The
     * values move through a buffer (Vulkan copies no depth aspect to a colour aspect).  Only when the mode
     * changes: the setting, or a state $RG_NR_DIRECT_KEEP leaves to the ordered views */
    bool zlay(Target &t, bool dsv)
    {
        if (!t.depth || (t.dsv != 0) == dsv) return true;
        if (!dsv && !zrov_ok) return true;
        Target n;
        mk_noclear = true;
        mk_dsv = dsv ? 1 : 0;
        const bool ok = make_target(n, 1, t.w, t.h);
        mk_noclear = false;
        mk_dsv = -1;
        if (!ok) { defer_target(n); return false; }
        const int W = t.w * scale, H = t.h * scale;
        const VkDeviceSize need = (VkDeviceSize)W * H * 4;
        if (zconv.size < need) {
            buf_defer(zconv);
            if (!buf_make(zconv, need, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 0)) { defer_target(n); return false; }
        }
        pre_op();
        VkBufferImageCopy c = {};
        c.imageSubresource.aspectMask = t.dsv ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        c.imageSubresource.layerCount = 1;
        c.imageExtent = { (uint32_t)W, (uint32_t)H, 1 };
        vkCmdCopyImageToBuffer(cb(), t.img, VK_IMAGE_LAYOUT_GENERAL, zconv.b, 1, &c);
        VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        c.imageSubresource.aspectMask = n.dsv ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        vkCmdCopyBufferToImage(cb(), zconv.b, n.img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        post_op();
        defer_target(t);
        t = n;
        n_vkd[dsv ? 3 : 4]++;
        return true;
    }

    void rt_load(int id, uint32_t bp, uint32_t bw, int psm, const GpuRect &r) override
    {
        uint64_t q0 = prof ? pts() : ~0ull;
        rt_load_(id, bp, bw, psm, r);
        if (prof) pev_add(PC_LOAD, q0, (double)(r.x1 - r.x0) * (r.y1 - r.y0));
    }
    void rt_load_(int id, uint32_t bp, uint32_t bw, int psm, const GpuRect &r)
    {
        spre();
        Target &t = targets[id];
        slots_clear();
        uint32_t u[8][4] = {};
        u[0][0] = bp; u[0][1] = bw; u[0][2] = (uint32_t)psm; u[0][3] = (uint32_t)scale;
        set_ubo(0, u, sizeof u);
        set_buf(B_T + 12, st.b, 0, VK_WHOLE_SIZE);   /* (gsm stage B) through the store */
        int W = t.w * scale, H = t.h * scale;
        if (t.depth && !t.dsv) {
            GKey k = key0(prog(&sh_vs_quad, &sh_ps_st_load_depth_rt));
            k.cf = t.fmt;
            k.clamp = 1;
            quad(k, t.view, VK_NULL_HANDLE, W, H, W, H, r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale);
        } else if (t.depth) {
            GKey k = key0(prog(&sh_vs_quad, &sh_ps_st_load_depth));
            k.df = t.fmt;
            k.zt = 1; k.zw = 1; k.zf = VK_COMPARE_OP_ALWAYS;
            k.clamp = 1;
            quad(k, VK_NULL_HANDLE, t.view, W, H, W, H, r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale);
        } else {
            GKey k = key0(prog(&sh_vs_quad, &sh_ps_st_load_color));
            k.cf = t.fmt;
            k.clamp = 1;
            quad(k, t.view, VK_NULL_HANDLE, W, H, W, H, r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale);
        }
    }



    /* (emufinal tex) a colour copy as a draw (PS_copy_color): no transfer, so the rendering instance on the destination
     * stays open (its depth attachment kept, depth test / write off); same formats only (the bytes as they are) */
    uint64_t n_cad[3] = {};   /* draws that opened an instance, draws inside the open one, transfers */
    VkFormat view_fmt(VkImageView v) const
    {
        for (const Target &t : targets) if (t.used && t.view == v) return t.fmt;
        return VK_FORMAT_UNDEFINED;
    }
    bool copy_draw_ok(const Target &d, const Target &s)
    {
        return !d.depth && !s.depth && d.fmt == s.fmt && sh_ps_copy_color.m;
    }
    bool copy_draw(Target &d, int dx, int dy, const Target &s, const GpuRect &sr)
    {
        const int W = d.w * scale, H = d.h * scale;
        VkImageView zv = VK_NULL_HANDLE;
        VkFormat zf = VK_FORMAT_UNDEFINED;
        if (in_rp && rp.c == d.view && rp.w == W && rp.h == H && !rp.noatt && rp.d) {
            zf = view_fmt(rp.d);
            if (zf != VK_FORMAT_UNDEFINED) zv = rp.d;
        }
        const bool kept = in_rp && rp.c == d.view && rp.d == zv && rp.w == W && rp.h == H && !rp.noatt;
        GKey k = key0(prog(&sh_vs_quad, &sh_ps_copy_color));
        k.cf = d.fmt;
        k.df = zf;
        k.clamp = 1;
        slots_clear();
        uint32_t u[8][4] = {};
        u[0][0] = (uint32_t)((sr.x0 - dx) * scale);
        u[0][1] = (uint32_t)((sr.y0 - dy) * scale);
        set_ubo(0, u, sizeof u);
        set_img(B_T + 4, s.view);
        if (!quad(k, d.view, zv, W, H, W, H, dx * scale, dy * scale, (dx + sr.x1 - sr.x0) * scale, (dy + sr.y1 - sr.y0) * scale))
            return false;
        n_cad[kept ? 1 : 0]++;
        return true;
    }

    bool rt_copy(int dst, int dx, int dy, int src, const GpuRect &sr) override
    {
        if (dst == src || dst < 0 || src < 0 || (size_t)dst >= targets.size() || (size_t)src >= targets.size() ||
            !targets[dst].used || !targets[src].used)
            return false;
        Target &d = targets[dst], &s = targets[src];
        if (d.depth != s.depth || (d.depth && !zrov_ok)) return false;
        if (sr.x0 < 0 || sr.y0 < 0 || sr.x1 > s.w || sr.y1 > s.h || sr.x1 <= sr.x0 || sr.y1 <= sr.y0 || dx < 0 ||
            dy < 0 || dx + (sr.x1 - sr.x0) > d.w || dy + (sr.y1 - sr.y0) > d.h)
            return false;
        if (d.depth && d.dsv != s.dsv && !zlay(d, s.dsv != 0)) return false;   /* (vkdirect) one layout: depth attachments copy rects too */
        uint64_t q0 = prof ? pts() : ~0ull;   /* (fimage2 p9) */
        if (copy_draw_ok(d, s) && copy_draw(d, dx, dy, s, sr)) {
            if (prof) pev_add(PC_SNAP, q0, (double)(sr.x1 - sr.x0) * (sr.y1 - sr.y0));
            return true;
        }
        n_cad[2]++;
        copy_img(d.img, dx * scale, dy * scale, s.img, sr.x0 * scale, sr.y0 * scale, (sr.x1 - sr.x0) * scale, (sr.y1 - sr.y0) * scale,
                 s.dsv != 0);
        if (prof) pev_add(PC_SNAP, q0, (double)(sr.x1 - sr.x0) * (sr.y1 - sr.y0));
        return true;
    }

    /* (fimage2) colour copies into one target, destinations disjoint: one pre-op (pass end + barrier) for all */
    uint64_t n_copy_batch = 0, n_copy_batched = 0;
    bool rt_copy_batch(int dst, int n, const int *src, const GpuRect *sr, const int *dx, const int *dy) override
    {
        if (n <= 0) return true;
        if (dst < 0 || (size_t)dst >= targets.size() || !targets[dst].used || targets[dst].depth) return GpuBackend::rt_copy_batch(dst, n, src, sr, dx, dy);
        Target &d = targets[dst];
        for (int i = 0; i < n; i++) {
            const int s = src[i];
            if (s == dst || s < 0 || (size_t)s >= targets.size() || !targets[s].used || targets[s].depth) return GpuBackend::rt_copy_batch(dst, n, src, sr, dx, dy);
            const Target &t = targets[s];
            const GpuRect &r = sr[i];
            if (r.x0 < 0 || r.y0 < 0 || r.x1 > t.w || r.y1 > t.h || r.x1 <= r.x0 || r.y1 <= r.y0 || dx[i] < 0 || dy[i] < 0 ||
                dx[i] + (r.x1 - r.x0) > d.w || dy[i] + (r.y1 - r.y0) > d.h)
                return false;
        }
        bool all_draw = true;
        for (int i = 0; i < n && all_draw; i++) all_draw = copy_draw_ok(d, targets[src[i]]);
        if (all_draw) {   /* (emufinal tex) as draws, inside the destination's instance */
            uint64_t q1 = prof ? pts() : ~0ull;
            double npx1 = 0;
            for (int i = 0; i < n; i++) {
                npx1 += (double)(sr[i].x1 - sr[i].x0) * (sr[i].y1 - sr[i].y0);
                if (!copy_draw(d, dx[i], dy[i], targets[src[i]], sr[i])) return false;
            }
            if (prof) pev_add(PC_SNAP, q1, npx1);
            n_copy_batch++;
            n_copy_batched += (uint64_t)n;
            return true;
        }
        return GpuBackend::rt_copy_batch(dst, n, src, sr, dx, dy);   /* (emufinal tex) per copy: rt_copy */
    }

    /* (fimage) texels -> colour target (gpu_internal.h rt_load_px): the RGBA8 UNORM target's bytes are PS_load_color's
     * c / 255, so the texels go in as they are, each over its scale x scale sub-samples, by a buffer -> image copy */
    std::vector<uint32_t> px_tmp;
    uint64_t n_load_px = 0;
    bool rt_load_px(int id, const GpuRect &r, const uint32_t *px) override
    {
        if (id < 0 || (size_t)id >= targets.size()) return false;
        Target &t = targets[id];
        if (!t.used || t.depth || t.fmt != VK_FORMAT_R8G8B8A8_UNORM || r.x0 < 0 || r.y0 < 0 || r.x1 > t.w || r.y1 > t.h ||
            r.x1 <= r.x0 || r.y1 <= r.y0)
            return false;
        const int w = r.x1 - r.x0, h = r.y1 - r.y0, s = scale;
        const uint32_t *src = px;
        if (s > 1) {
            px_tmp.resize((size_t)w * s * (size_t)h * s);
            /* (bprewarm) each source row widened once, then copied s - 1 times: the same pixels as the per-pixel
             * x / s, y / s loop it replaces (~8 ms of GS-worker time for a whole-frame load at scale 2) */
            const size_t ws = (size_t)w * (size_t)s;
            for (int y = 0; y < h; y++) {
                uint32_t *row = px_tmp.data() + (size_t)y * (size_t)s * ws;
                const uint32_t *sp = px + (size_t)y * (size_t)w;
                for (int x = 0; x < w; x++)
                    for (int k = 0; k < s; k++) row[(size_t)x * (size_t)s + (size_t)k] = sp[x];
                for (int k = 1; k < s; k++) memcpy(row + (size_t)k * ws, row, ws * 4u);
            }
            src = px_tmp.data();
        }
        uint64_t q0 = prof ? pts() : ~0ull;
        RA ra = ring_put(src, (VkDeviceSize)w * s * (VkDeviceSize)h * s * 4u, 16);
        if (!ra.p) return false;
        pre_op_at(__LINE__, 3);
        VkBufferImageCopy c = {};
        c.bufferOffset = ra.off;
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.imageSubresource.layerCount = 1;
        c.imageOffset = { r.x0 * s, r.y0 * s, 0 };
        c.imageExtent = { (uint32_t)(w * s), (uint32_t)(h * s), 1 };
        vkCmdCopyBufferToImage(cb(), ra.b, t.img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        post_op_img();
        n_load_px++;
        if (prof) pev_add(PC_LOAD, q0, (double)w * h);
        return true;
    }

    /* image rect -> packed RGBA8 rows (waits) */
    int read_img(VkImage img, int x, int y, int W, int H, uint32_t *out)
    {
        VkDeviceSize need = (VkDeviceSize)W * H * 4;
        if (out_rb.size < need) {
            buf_defer(out_rb);
            if (!buf_make(out_rb, need, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2)) return -1;
        }
        pre_op();
        VkBufferImageCopy c = {};
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.imageSubresource.layerCount = 1;
        c.imageOffset = { x, y, 0 };
        c.imageExtent = { (uint32_t)W, (uint32_t)H, 1 };
        vkCmdCopyImageToBuffer(cb(), img, VK_IMAGE_LAYOUT_GENERAL, out_rb.b, 1, &c);
        post_op();
        wait_serial(subs[ci].serial);
        buf_inval(out_rb);
        memcpy(out, out_rb.map, (size_t)need);
        return 0;
    }

    int rt_read(int id, const GpuRect &r, uint32_t *out) override
    {
        if (id < 0 || (size_t)id >= targets.size() || !targets[id].used || targets[id].depth) return -1;
        int W = (r.x1 - r.x0) * scale, H = (r.y1 - r.y0) * scale;
        if (W <= 0 || H <= 0) return -1;
        return read_img(targets[id].img, r.x0 * scale, r.y0 * scale, W, H, out);
    }

    /* ======================================================== CLUT, transfers */
    void set_clut(const GpuClutCB &c) override
    {
        static_assert(sizeof(GpuClutCB) == 256 * 4, "GpuClutCB: 256 words");
        if (!clut_lazy) {
            pre_op();
            vkCmdUpdateBuffer(cb(), clut.b, 0, sizeof c, &c);
            post_op();
            return;
        }
        clut_pend.clear();   /* a whole CLUT replaces every update still waiting */
        ClutUp u;
        u.off = 0;
        u.n = 256;
        memcpy(u.w, &c, sizeof c);
        clut_pend.push_back(u);
    }
    /* $RG_VK_CLUT_LAZY=0: CLUT uploads end the rendering instance at once (the old path) */
    const bool clut_lazy = !(getenv("RG_VK_CLUT_LAZY") && getenv("RG_VK_CLUT_LAZY")[0] == '0');
    void set_clut_part(const GpuClutCB &c, const uint8_t *own) override
    {
        const uint32_t *w = &c.c[0][0];
        bool any = false;
        for (uint32_t i = 0; i < 256;) {
            if (own[i]) { i++; continue; }
            uint32_t e = i;
            while (e < 256 && !own[e]) e++;
            if (!clut_lazy) {
                if (!any) { pre_op(); any = true; }
                vkCmdUpdateBuffer(cb(), clut.b, i * 4u, (e - i) * 4u, w + i);
            } else {
                ClutUp u;
                u.off = i;
                u.n = e - i;
                memcpy(u.w, w + i, (e - i) * 4u);
                clut_pend.push_back(u);
            }
            i = e;
        }
        if (any) post_op();
    }
    bool clut_load_gpu(const uint32_t u[3][4]) override
    {
        spre();
        slots_clear();
        uint32_t uu[8][4] = {};
        memcpy(uu, u, 3 * 16);
        set_ubo(0, uu, sizeof uu);
        set_tbuf(B_U + 1, clut.view);
        set_buf(B_U + 6, st.b, 0, VK_WHOLE_SIZE);   /* (gsm stage B) through the store */
        dispatch(sh_cs_st_pal, 4, 1, 1);
        return true;
    }
    bool clut_read(GpuClutCB *out) override
    {
        pre_op();
        VkBufferCopy c = { 0, 0, sizeof(GpuClutCB) };
        vkCmdCopyBuffer(cb(), clut.b, clut_rb.b, 1, &c);
        post_op();
        wait_serial(subs[ci].serial);
        buf_inval(clut_rb);
        memcpy(out, clut_rb.map, sizeof *out);
        return true;
    }


    /* ======================================================== native draws */
    bool nr_ok = false;
    int nr_zbias = -2, zrov_units = -2;
    struct RtAS { VkAccelerationStructureKHR as = VK_NULL_HANDLE; Buf buf; VkDeviceAddress addr = 0; };
    struct NrMeshBuf { Buf vb, ib, st; uint32_t nidx = 0; uint64_t used = 0; uint32_t vbytes = 0;
                       RtAS blas; int blas_state = 0; /* ray tracing: 0 none, 1 built, -1 refused */
                       int amin = -1; /* ray tracing: the smallest vertex alpha (nr_vtx.a), -1 not yet known */ };
    std::unordered_map<uint32_t, NrMeshBuf> nr_mesh;
    uint64_t nr_clock = 0;
    struct NrTex { uint32_t key[8]; GpuRect rect; int valid; int tw, th; uint64_t used; uint64_t h; Img img;
                   uint64_t rtgen; /* ray tracing: a number per decode (the alpha copy's key, rt_alpha) */
                   nremi::Tex *etex; /* (rt8) its content record (nr_emi.h), NULL until its texels are known */ };
    /* HD texture replacements (GpuNrDraw.rep, docs/TEXTURES.md; nr_d3d11.cpp nr_rep_get): one image
     * with its mip chain per NrRepImg id, least recently used evicted past $RG_TEXREP_GPU_MB */
    std::unordered_map<uint64_t, NrTex> nr_rep;
    size_t nr_rep_bytes = 0, nr_rep_budget = 0;
    VkSampler smp_rep[2][2][2] = {}, smp_rep_an[4][2][2] = {};
    NrTex *nr_rep_last = NULL;   /* (the draw samples it with the mip samplers) */
    /* staged uploads (nr_d3d11.cpp): at most nr_texrep_upload_budget() bytes per frame through the
     * ring, rows of the mip levels in order; drawn once every level is up.  id -> next (level, row) */
    std::unordered_map<uint64_t, std::pair<int, int>> nr_rep_prog;
    size_t rep_up_bytes = 0;   /* uploaded this frame */
    double rep_up_ms = 0;
    uint32_t rep_frame = 0;    /* (nr_texrep_frame: the field the counts are for) */
    void rep_frame_end()
    {
        if (rep_up_bytes) nr_texrep_upload(rep_up_ms, rep_up_bytes);
        rep_up_bytes = 0;
        rep_up_ms = 0;
    }
    void nr_rep_clear() override
    {
        for (auto &kv : nr_rep) img_defer(kv.second.img);
        nr_rep.clear();
        nr_rep_prog.clear();
        nr_rep_bytes = 0;
        nr_rep_last = NULL;
    }
    NrTex *nr_rep_get(const NrRepImg *im)
    {
        if (!nr_texrep_valid(im)) return NULL;   /* (a freed one: replayed draw after release / eviction) */
        if (nr_texrep_frame() != rep_frame) { rep_frame_end(); rep_frame = nr_texrep_frame(); }   /* (a new field: a new budget) */
        auto it = nr_rep.find(im->id);
        if (it == nr_rep.end()) {
            if (!im->px || im->levels < 1) return NULL;
            if (!nr_rep_budget) {
                const char *mb = getenv("RG_TEXREP_GPU_MB");
                nr_rep_budget = (size_t)(mb ? atol(mb) : (sizeof(void *) >= 8 ? 2048 : 512)) << 20;
            }
            while (nr_rep_bytes + im->bytes > nr_rep_budget && !nr_rep.empty()) {
                auto o = nr_rep.begin();
                for (auto j = nr_rep.begin(); j != nr_rep.end(); ++j) if (j->second.used < o->second.used) o = j;
                img_defer(o->second.img);
                nr_rep_bytes -= (size_t)o->second.h;
                nr_rep_prog.erase(o->first);
                nr_rep.erase(o);
            }
            size_t ub = nr_texrep_upload_budget();
            if (ub && rep_up_bytes >= ub) return NULL;   /* (this frame's uploads are done: the next frame) */
            auto t0 = std::chrono::steady_clock::now();
            NrTex t;
            memset(t.key, 0, sizeof t.key);
            t.rect = GpuRect{ 0, 0, im->w, im->h };
            t.valid = 1; t.tw = im->w; t.th = im->h; t.used = 0; t.h = im->bytes;
            t.etex = NULL;   /* (rt8's content record: none for a replacement; was left uninitialised) */
            t.img = Img();
            mk_levels = (uint32_t)im->levels;
            bool ok = img_make(t.img, im->w, im->h, VK_FORMAT_R8G8B8A8_UNORM,
                               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (rt_on ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0), false);
            mk_levels = 1;
            if (!ok) { img_free(t.img); return NULL; }
            if (!ub) {   /* (whole: the hdtex behaviour) */
                RA ra = ring_put(im->px, im->bytes, 16);
                if (!ra.p) { img_free(t.img); return NULL; }
                pre_op();
                VkBufferImageCopy c[NR_REP_MAX_LEVELS] = {};
                for (int l = 0; l < im->levels; l++) {
                    c[l].bufferOffset = ra.off + (VkDeviceSize)im->off[l] * 4u;
                    c[l].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                    c[l].imageSubresource.mipLevel = (uint32_t)l;
                    c[l].imageSubresource.layerCount = 1;
                    c[l].imageExtent = { (uint32_t)im->lw[l], (uint32_t)im->lh[l], 1 };
                }
                vkCmdCopyBufferToImage(cb(), ra.b, t.img.i, VK_IMAGE_LAYOUT_GENERAL, (uint32_t)im->levels, c);
                post_op();
                rep_up_bytes += im->bytes;
            } else {
                nr_rep_prog[im->id] = std::make_pair(0, 0);
            }
            rep_up_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            t.rtgen = ++rt_tex_gen;
            nr_rep_bytes += im->bytes;
            it = nr_rep.emplace(im->id, t).first;
            if (!smp_rep[0][0][0]) {
                for (int i = 0; i < 24; i++) {
                    bool an = i >= 8;
                    int j = an ? i - 8 : i;
                    VkSamplerCreateInfo sn = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
                    bool l = an || (j >> 2);
                    sn.magFilter = sn.minFilter = l ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
                    sn.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
                    sn.addressModeU = ((j >> 1) & 1) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                    sn.addressModeV = (j & 1) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                    sn.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                    sn.maxLod = VK_LOD_CLAMP_NONE;
                    if (an) {
                        if (!aniso_ok) continue;
                        sn.anisotropyEnable = VK_TRUE;
                        sn.maxAnisotropy = (float)(2u << (j >> 2));
                        if (sn.maxAnisotropy > aniso_max) sn.maxAnisotropy = aniso_max;
                    }
                    VkSampler &dst = an ? smp_rep_an[j >> 2][(j >> 1) & 1][j & 1] : smp_rep[j >> 2][(j >> 1) & 1][j & 1];
                    NR_FPU_KEEP("vkCreateSampler");   /* (gfxperf8) */
                    if (vkCreateSampler(dev, &sn, NULL, &dst) != VK_SUCCESS) dst = VK_NULL_HANDLE;
                }
            }
        }
        auto pg = nr_rep_prog.find(im->id);
        if (pg != nr_rep_prog.end()) {
            size_t ub = nr_texrep_upload_budget();
            if (ub && rep_up_bytes >= ub) return NULL;
            auto t0 = std::chrono::steady_clock::now();
            int &lvl = pg->second.first, &row = pg->second.second;
            /* this frame's rows: one ring piece, one copy region per level touched */
            size_t left = ub ? ub - rep_up_bytes : (size_t)-1, total = 0;
            int l0 = lvl, r0 = row;
            {
                int l = lvl, r = row;
                while (l < im->levels && total < left) {
                    size_t rb = (size_t)im->lw[l] * 4u;
                    int rows = im->lh[l] - r;
                    if ((size_t)rows * rb > left - total) rows = (int)((left - total) / rb) > 0 ? (int)((left - total) / rb) : 1;
                    total += (size_t)rows * rb;
                    r += rows;
                    if (r >= im->lh[l]) { l++; r = 0; }
                }
                lvl = l;
                row = r;
            }
            RA ra = ring_alloc(total, 16);
            if (!ra.p) { lvl = l0; row = r0; return NULL; }
            VkBufferImageCopy c[NR_REP_MAX_LEVELS + 1] = {};
            int nc = 0;
            {
                int l = l0, r = r0;
                size_t at = 0;
                while (at < total && l < im->levels && nc <= NR_REP_MAX_LEVELS) {
                    size_t rb = (size_t)im->lw[l] * 4u;
                    int rows = im->lh[l] - r;
                    if ((size_t)rows * rb > total - at) rows = (int)((total - at) / rb);
                    memcpy(ra.p + at, im->px + im->off[l] + (size_t)r * im->lw[l], (size_t)rows * rb);
                    VkBufferImageCopy &cc = c[nc++];
                    cc.bufferOffset = ra.off + at;
                    cc.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                    cc.imageSubresource.mipLevel = (uint32_t)l;
                    cc.imageSubresource.layerCount = 1;
                    cc.imageOffset = { 0, r, 0 };
                    cc.imageExtent = { (uint32_t)im->lw[l], (uint32_t)rows, 1 };
                    at += (size_t)rows * rb;
                    r += rows;
                    if (r >= im->lh[l]) { l++; r = 0; }
                }
            }
            pre_op();
            vkCmdCopyBufferToImage(cb(), ra.b, it->second.img.i, VK_IMAGE_LAYOUT_GENERAL, (uint32_t)nc, c);
            post_op();
            rep_up_bytes += total;
            rep_up_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (lvl < im->levels) return NULL;   /* (the decoded texture until every level is up) */
            nr_rep_prog.erase(pg);
            it->second.rtgen = ++rt_tex_gen;   /* (complete: a new number for the ray-tracing copies) */
        }
        it->second.used = ++nr_clock;
        nr_rep_last = &it->second;
        return &it->second;
    }
    enum { NR_TEX_MAX = 4096 };
    std::vector<NrTex> nr_tex;
    std::unordered_map<uint64_t, uint32_t> nr_map;
    size_t nr_tex_bytes = 0, nr_tex_budget = 0;
    static uint64_t nr_hash(const uint32_t *key, const GpuRect &rc)
    {
        uint64_t h = 1469598103934665603ull;
        const uint8_t *p = (const uint8_t *)key;
        for (int i = 0; i < 32; i++) { h ^= p[i]; h *= 1099511628211ull; }
        p = (const uint8_t *)&rc;
        for (size_t i = 0; i < sizeof rc; i++) { h ^= p[i]; h *= 1099511628211ull; }
        return h;
    }
    NrTex *nr_find(const uint32_t *key, const GpuRect &rc, uint64_t h)
    {
        auto it = nr_map.find(h);
        if (it == nr_map.end()) return NULL;
        NrTex &e = nr_tex[it->second];
        if (e.valid && !memcmp(e.key, key, sizeof e.key) && !memcmp(&e.rect, &rc, sizeof rc)) return &e;
        return NULL;
    }

    /* pre-warmed meshes (another thread): device buffers + a filled staging buffer, copied by
     * the render thread at the lookup that takes them */
    std::mutex pre_mx;
    std::vector<std::pair<uint32_t, NrMeshBuf>> pre;
    std::atomic<int> pre_n{0};
    bool mesh_bufs(NrMeshBuf &b, const gpu_nr_mesh &m)
    {
        uint32_t vbytes = m.nvtx * 28, ibytes = m.nidx * 4;
        /* ray tracing: the mesh buffers are also the BLAS build input (docs/RAYTRACING.md) */
        const VkBufferUsageFlags rtu = rt_on ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                                   VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0;
        if (!buf_make(b.vb, vbytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | rtu, 0)) return false;
        if (!buf_make(b.ib, ibytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | rtu, 0)) { buf_free(b.vb); return false; }
        b.nidx = m.nidx;
        b.vbytes = vbytes;
        return true;
    }
    void nr_mesh_prewarm(const gpu_nr_mesh &m) override
    {
        if (!m.nvtx || !m.nidx || m.stride != 28) return;
        NrMeshBuf b;
        if (!mesh_bufs(b, m)) return;
        uint32_t vbytes = m.nvtx * 28, ibytes = m.nidx * 4;
        if (!buf_make(b.st, (VkDeviceSize)vbytes + ibytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 1)) {
            buf_free(b.vb); buf_free(b.ib);
            return;
        }
        memcpy(b.st.map, m.vtx, vbytes);
        memcpy(b.st.map + vbytes, m.idx, ibytes);
        vmaFlushAllocation(vma, b.st.a, 0, VK_WHOLE_SIZE);
        std::lock_guard<std::mutex> lk(pre_mx);
        pre.push_back(std::make_pair(m.id, b));
        pre_n.store((int)pre.size());
    }
    void mesh_upload(NrMeshBuf &b, VkBuffer src, VkDeviceSize off, uint32_t ibytes)
    {
        pre_op();
        VkBufferCopy cv = { off, 0, b.vbytes };
        VkBufferCopy ci_ = { off + b.vbytes, 0, ibytes };
        vkCmdCopyBuffer(cb(), src, b.vb.b, 1, &cv);
        vkCmdCopyBuffer(cb(), src, b.ib.b, 1, &ci_);
        post_op();
    }
    NrMeshBuf *nr_mesh_get(const gpu_nr_mesh &m)
    {
        nr_clock++;
        auto it = nr_mesh.find(m.id);
        if (it != nr_mesh.end()) { it->second.used = nr_clock; return &it->second; }
        if (pre_n.load()) {
            std::vector<std::pair<uint32_t, NrMeshBuf>> got;
            {
                std::lock_guard<std::mutex> lk(pre_mx);
                got.swap(pre);
                pre_n.store(0);
            }
            NrMeshBuf *hit = NULL;
            for (auto &e : got) {
                auto o = nr_mesh.find(e.first);
                if (o != nr_mesh.end()) {
                    buf_free(e.second.vb); buf_free(e.second.ib); buf_free(e.second.st);
                    continue;
                }
                mesh_upload(e.second, e.second.st.b, 0, e.second.nidx * 4);
                buf_defer(e.second.st);
                e.second.used = nr_clock;
                NrMeshBuf &nb = (nr_mesh[e.first] = e.second);
                n_nr_mesh_pre++;
                n_nr_mesh_live++; n_nr_mesh_live_bytes += (uint64_t)nb.vbytes + nb.nidx * 4;   /* (cut3d4) */
                if (e.first == m.id) hit = &nb;
            }
            if (hit) return hit;
        }
        if (!m.nvtx || !m.nidx || m.stride != 28) return NULL;
        if (nr_mesh.size() >= 8192) {
            std::vector<std::pair<uint64_t, uint32_t>> u;
            for (auto &e : nr_mesh) u.push_back(std::make_pair(e.second.used, e.first));
            std::sort(u.begin(), u.end());
            for (size_t i = 0; i < u.size() / 8; i++) {
                NrMeshBuf &b = nr_mesh[u[i].second];
                n_nr_mesh_live--; n_nr_mesh_live_bytes -= (uint64_t)b.vbytes + b.nidx * 4;   /* (cut3d4) */
                buf_defer(b.vb); buf_defer(b.ib);
                if (b.blas.as) { rt_as_defer(b.blas); rt_tlas_stale = true; }   /* the TLAS may name it: unused until rebuilt */
                nr_mesh.erase(u[i].second);
            }
        }
        NrMeshBuf b;
        if (!mesh_bufs(b, m)) return NULL;
        uint32_t ibytes = m.nidx * 4;
        RA ra = ring_alloc((VkDeviceSize)b.vbytes + ibytes, 16);
        if (!ra.p) { buf_free(b.vb); buf_free(b.ib); return NULL; }
        memcpy(ra.p, m.vtx, b.vbytes);
        memcpy(ra.p + b.vbytes, m.idx, ibytes);
        mesh_upload(b, ra.b, ra.off, ibytes);
        b.used = nr_clock;
        n_nr_mesh++;
        n_nr_mesh_live++; n_nr_mesh_live_bytes += (uint64_t)b.vbytes + ibytes;   /* (cut3d4) */
        return &(nr_mesh[m.id] = b);
    }
    /* (cut3d4) the owner freed mesh id (nr_scene.c mesh GC, past every recorded frame that drew it):
     * its buffers are released as the LRU eviction above releases them (deferred past the frames in
     * flight; a BLAS the TLAS may name: unused until rebuilt); a pre-warmed copy not taken yet goes too */
    void nr_mesh_release(uint32_t id) override
    {
        if (pre_n.load()) {
            std::lock_guard<std::mutex> lk(pre_mx);
            for (size_t i = 0; i < pre.size();) {
                if (pre[i].first != id) { i++; continue; }
                buf_free(pre[i].second.vb); buf_free(pre[i].second.ib); buf_free(pre[i].second.st);
                pre.erase(pre.begin() + i);
                n_nr_mesh_rel++;
            }
            pre_n.store((int)pre.size());
        }
        auto it = nr_mesh.find(id);
        if (it == nr_mesh.end()) return;
        NrMeshBuf &b = it->second;
        n_nr_mesh_live--; n_nr_mesh_live_bytes -= (uint64_t)b.vbytes + b.nidx * 4;
        buf_defer(b.vb); buf_defer(b.ib);
        if (b.blas.as) { rt_as_defer(b.blas); rt_tlas_stale = true; }
        nr_mesh.erase(it);
        n_nr_mesh_rel++;
    }

    bool nr_tex_cached(const uint32_t *key, const GpuRect &rc) override { return nr_find(key, rc, nr_hash(key, rc)) != NULL; }

    int rt_clone(int src) override
    {
        if (src < 0 || (size_t)src >= targets.size() || !targets[src].used) return -1;
        int depth = targets[src].depth, w = targets[src].w, h = targets[src].h;
        mk_noclear = true;
        mk_dsv = depth ? targets[src].dsv : -1;   /* (vkdirect) the source's layout */
        int id = rt_create(depth, w, h);
        mk_noclear = false;
        mk_dsv = -1;
        if (id < 0) return -1;
        copy_img(targets[id].img, 0, 0, targets[src].img, 0, 0, w * scale, h * scale, targets[src].dsv != 0);
        return id;
    }
    int rt_clone_rect(int src, const GpuRect &r) override
    {
        if (src < 0 || (size_t)src >= targets.size() || !targets[src].used) return -1;
        int depth = targets[src].depth, sw = targets[src].w, sh = targets[src].h;
        if (r.x0 < 0 || r.y0 < 0 || r.x1 > sw || r.y1 > sh || r.x1 <= r.x0 || r.y1 <= r.y0) return -1;
        mk_noclear = true;
        mk_dsv = depth ? targets[src].dsv : -1;   /* (vkdirect) */
        int id = rt_create(depth, r.x1 - r.x0, r.y1 - r.y0);
        mk_noclear = false;
        mk_dsv = -1;
        if (id < 0) return -1;
        copy_img(targets[id].img, 0, 0, targets[src].img, r.x0 * scale, r.y0 * scale, (r.x1 - r.x0) * scale, (r.y1 - r.y0) * scale,
                 targets[src].dsv != 0);
        return id;
    }
    bool rt_put(int dst, int src) override
    {
        if (dst == src || dst < 0 || src < 0 || (size_t)dst >= targets.size() || (size_t)src >= targets.size() ||
            !targets[dst].used || !targets[src].used)
            return false;
        Target &d = targets[dst];
        const Target &s = targets[src];
        if (d.depth != s.depth || d.w != s.w || d.h != s.h) return false;
        if (d.depth && d.dsv != s.dsv && !zlay(d, s.dsv != 0)) return false;   /* (vkdirect) */
        copy_img(d.img, 0, 0, s.img, 0, 0, s.w * scale, s.h * scale, s.dsv != 0);
        return true;
    }

    /* ======================================================== (rt8) emissive surfaces (nr_emi.h) */
    nremi::Emi emi;
    struct EmiRb { NrTex *t; uint64_t h; Buf b; uint64_t serial; int w, hh; };
    std::vector<EmiRb> emi_rb;   /* texel readbacks in flight */
    uint64_t emi_n_rb = 0, emi_n_cpu = 0;
    /* a decoded texture's texels to the module: the core's CPU decode now, else a readback of the
     * decoded image (the census waits for it; otherwise it is taken when done, emi_poll) */
    void emi_capture(NrTex *e, const uint32_t *cpu)
    {
        if (cpu) { emi_n_cpu++; emi_set(e, cpu); return; }
        EmiRb r;
        r.t = e; r.h = e->h; r.w = e->tw; r.hh = e->th;
        if (emi_rb.size() >= 256 || !buf_make(r.b, (VkDeviceSize)r.w * r.hh * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2)) return;
        pre_op();
        VkBufferImageCopy c = {};
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.imageSubresource.layerCount = 1;
        c.imageExtent = { (uint32_t)r.w, (uint32_t)r.hh, 1 };
        vkCmdCopyImageToBuffer(cb(), e->img.i, VK_IMAGE_LAYOUT_GENERAL, r.b.b, 1, &c);
        post_op();
        r.serial = subs[ci].serial;
        emi_n_rb++;
        if (emi.census) {
            wait_serial(r.serial);
            emi_take(r);
            return;
        }
        emi_rb.push_back(r);
    }
    void emi_take(EmiRb &r)
    {
        buf_inval(r.b);
        if (r.t->valid && r.t->h == r.h && r.t->tw == r.w && r.t->th == r.hh) emi_set(r.t, (const uint32_t *)r.b.map);
        buf_defer(r.b);
    }
    void emi_poll()
    {
        for (size_t i = 0; i < emi_rb.size();) {
            if (!rt_serial_done(emi_rb[i].serial)) { i++; continue; }
            emi_take(emi_rb[i]);
            emi_rb[i] = emi_rb.back();
            emi_rb.pop_back();
        }
    }
    void emi_set(NrTex *e, const uint32_t *px)
    {
        e->etex = emi.texels(px, e->tw, e->th);
        {
            /* (rt9) the original's row travels to its HD replacement by the texture's name (nr_emi.h "HD packs") */
            char nm[64];
            if (e->etex && nr_texrep_on() && nr_texrep_key_name(e->key, nm, sizeof nm)) emi.learn_name(e->etex, nm);
        }
        static std::vector<uint32_t> ov;
        if (e->etex && emi.overlay_px(*e->etex, px, ov)) {
            /* the debug overlay: the tagged texture's emitting texels magenta, in the cached copy */
            RA ra = ring_put(ov.data(), ov.size() * 4, 16);
            if (!ra.p) return;
            pre_op();
            VkBufferImageCopy c = {};
            c.bufferOffset = ra.off;
            c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            c.imageSubresource.layerCount = 1;
            c.imageExtent = { (uint32_t)e->tw, (uint32_t)e->th, 1 };
            vkCmdCopyBufferToImage(cb(), ra.b, e->img.i, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
            post_op();
        }
    }
    /* a draw: the census row; with emissive lighting a tagged draw's lights (nr_emi.h) */
    float emi_w2s[4][4] = {}, emi_cam[3] = {};
    bool emi_cam_ok = false;
    uint64_t emi_cam_frame = ~0ull;
    void emi_draw(const GpuNrDraw &g, const gpu_nr_draw *d, NrTex *tx)
    {
        if (!emi_rb.empty()) emi_poll();
        uint32_t var = 0;
        memcpy(&var, &g.cb[22][0], 4);
        /* the frame's camera: world -> GS screen of its first mesh draw with rows (as rt_vp_take) */
        if (!g.im && d && d->rt_ok == GPU_NR_RT_MAGIC && emi_cam_frame != emi.frame && !(var & (nremi::V_ZSCALE | nremi::V_SKIN)) &&
            g.rt_w >= 512) {
            if (nremi::w2s_of(d->cb, d->rt, emi_w2s)) {
                memcpy(emi_cam, d->rt[7], sizeof emi_cam);
                emi_cam_ok = true;
                emi_cam_frame = emi.frame;
            }
        }
        /* (rt8) a newer game frame: the lights collected so far (the frame before) become the list */
        if (emi.mode && rt_on && !g.im && d && d->rt_ok == GPU_NR_RT_MAGIC && d->rt_frame &&
            (!emi_lframe || (int32_t)(d->rt_frame - emi_lframe) > 0)) {
            if (emi_lframe) emi_upload();
            emi_lframe = d->rt_frame;
        }
        if (emi.census && !g.im && d && d->rt_ok == GPU_NR_RT_MAGIC && d->rt_frame) emi.frame = d->rt_frame;   /* (census frames: game frames) */
        /* (rt9) an HD replacement: its record by name / its _e map (nr_emi.h rep_tex) */
        if (g.rep && tx && tx == nr_rep_last && emi.mode && g.tme && g.tex_rt < 0) tx->etex = emi.rep_tex(g.rep);
        if (!g.tme || g.tex_rt >= 0 || !tx || !tx->etex) return;
        const nremi::Tex *t = tx->etex;
        if (emi.mode && rt_on && t->row && g.rt_w >= 512 && !rt_pass_on && !rt_prepass) {
            if (!g.im && d && d->rt_ok == GPU_NR_RT_MAGIC && d->rt_frame && g.depth_rt >= 0)
                emi.mesh_draw(*t, g.cb, d->rt, var, d->mesh.vtx, d->mesh.nvtx, d->mesh.idx, d->mesh.nidx, d->mesh.id, g.clamp_u != 0,
                              g.clamp_v != 0, emi_lframe);
            else if (g.im && emi_cam_ok)
                emi.im_draw(*t, (const uint32_t *)g.im, g.nim, emi_w2s, 1.0f);
        }
        float wp[3];
        const float *wpp = NULL;
        if (g.im && emi.census && emi_cam_ok && g.nim) {
            float x = 0, y = 0;
            double z = 0;
            for (uint32_t i = 0; i < g.nim; i++) { x += g.im[i].x; y += g.im[i].y; z += g.im[i].z; }
            if (emi.unproject(emi_w2s, x / g.nim, y / g.nim, (float)(z / g.nim), wp)) wpp = wp;
        }
        if (emi.census)
            emi.census_draw(t, g.im != NULL, g.depth_rt >= 0 && g.zfunc >= GZ_GEQUAL, g.abe, g.alpha_abcd, g.zwrite, var, g.cb, d ? d->mesh.vtx : NULL,
                            g.im ? g.nim : (d ? d->mesh.nvtx : 0), d ? d->mesh.id : 0, d ? d->mesh.nidx : 0, (const float *)g.im, wpp);
    }
    /* (rt8) the light list: device buffer (device address, transfer dst), written in the command
     * stream (vkCmdUpdateBuffer outside a rendering instance), so draws before see the old list */
    Buf emi_lbuf;
    VkDeviceAddress emi_laddr = 0;
    uint32_t emi_ln = 0, emi_lframe = 0;
    bool emi_self = false, emi_dbg = false;
    int emi_max = -1;
    /* (rt9) the lights whose reach meets a draw's world box (bit i = light i of the list in force); all
     * of them for posed characters (their bones move the vertices) or with $RG_EMI_CULL=0.  The mesh's
     * object-space box is kept per mesh id (raw int16 positions; x the draw's position scale) */
    std::vector<nremi::Light> emi_lcpu;   /* the list in force (emi_upload) */
    std::unordered_map<uint32_t, std::array<int16_t, 6>> emi_mbox;
    int emi_cull = -1, emi_quad = -1;
    uint64_t emi_st[3] = {};   /* draws with lights: masks built, lights kept, lights culled */
    uint64_t emi_mask(const gpu_nr_draw *d)
    {
        const uint64_t all = emi_ln >= 64 ? ~0ull : ((1ull << emi_ln) - 1ull);
        if (emi_cull < 0) { const char *e = getenv("RG_EMI_CULL"); emi_cull = !(e && e[0] == '0'); }
        if (!emi_cull || rt_rchr || d->nbones_rows || !d->mesh.vtx || d->mesh.stride != 28 || !d->mesh.nvtx ||
            emi_lcpu.size() != emi_ln) return all;
        auto it = emi_mbox.find(d->mesh.id);
        if (it == emi_mbox.end()) {
            std::array<int16_t, 6> b = { { 32767, 32767, 32767, -32768, -32768, -32768 } };
            const int16_t *v = (const int16_t *)d->mesh.vtx;
            for (uint32_t i = 0; i < d->mesh.nvtx; i++)
                for (int k = 0; k < 3; k++) { b[k] = std::min(b[k], v[14 * i + k]); b[3 + k] = std::max(b[3 + k], v[14 * i + k]); }
            if (emi_mbox.size() > 65536) emi_mbox.clear();
            it = emi_mbox.emplace(d->mesh.id, b).first;
        }
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (int c = 0; c < 8; c++) {
            float p[3];
            for (int k = 0; k < 3; k++) p[k] = it->second[(c >> k) & 1 ? 3 + k : k] / 32768.0f * d->cb[4][k];
            for (int k = 0; k < 3; k++) {
                const float w = d->rt[0][k] * p[0] + d->rt[1][k] * p[1] + d->rt[2][k] * p[2] + d->rt[3][k];
                lo[k] = std::min(lo[k], w); hi[k] = std::max(hi[k], w);
            }
        }
        if (!(hi[0] >= lo[0] && hi[1] >= lo[1] && hi[2] >= lo[2])) return all;
        uint64_t m = 0;
        for (uint32_t i = 0; i < emi_ln && i < 64; i++) {
            const nremi::Light &L = emi_lcpu[i];
            float d2 = 0.0f;
            for (int k = 0; k < 3; k++) {
                const float e = L.p[k] < lo[k] ? lo[k] - L.p[k] : L.p[k] > hi[k] ? L.p[k] - hi[k] : 0.0f;
                d2 += e * e;
            }
            if (d2 < L.range * L.range) m |= 1ull << i;
        }
        emi_st[0]++;
        emi_st[1] += (uint64_t)__builtin_popcountll(m);
        emi_st[2] += (uint64_t)emi_ln - (uint64_t)__builtin_popcountll(m);
        return m;
    }
    void emi_upload()
    {
        if (emi_max < 0) {
            const char *e = getenv("RG_EMI_MAX");
            emi_max = e && *e ? atoi(e) : 48;
            if (emi_max > 256) emi_max = 256;
            emi_dbg = rt_dbg || ((e = getenv("RG_EMI_DBG")) && e[0] == '1');
        }
        std::vector<nremi::Light> &L = emi.frame_lights(emi_lframe, emi_cam);
        std::sort(L.begin(), L.end(), [](const nremi::Light &a, const nremi::Light &b) { return a.imp > b.imp; });
        if ((int)L.size() > emi_max) L.resize((size_t)emi_max);
        emi.n_light_frames++;
        emi.n_lights += L.size();
        emi_lcpu = L;   /* (rt9: emi_mask's copy) */
        if (L.empty()) { emi_ln = 0; return; }
        if (!emi_lbuf.b) {
            if (!buf_make(emi_lbuf, 256 * 32, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 0)) { emi.mode = 0; emi_ln = 0; return; }
            emi_laddr = rt_addr(emi_lbuf.b);
        }
        float w[256 * 8];
        for (size_t i = 0; i < L.size(); i++) {
            float *q = w + 8 * i;
            q[0] = L[i].p[0]; q[1] = L[i].p[1]; q[2] = L[i].p[2]; q[3] = L[i].r;
            q[4] = L[i].c[0]; q[5] = L[i].c[1]; q[6] = L[i].c[2]; q[7] = L[i].range;
        }
        pre_op();
        vkCmdUpdateBuffer(cb(), emi_lbuf.b, 0, (VkDeviceSize)L.size() * 32, w);
        rt_barrier();
        post_op();
        emi_ln = (uint32_t)L.size();
    }
    void emi_exit()
    {
        if (!emi.any()) return;
        buf_free(emi_lbuf);
        for (EmiRb &r : emi_rb) buf_free(r.b);
        emi_rb.clear();
        emi.census_write();
        fprintf(stderr, "rg emi: mode %d%s%s, %llu textures (%llu tagged; %llu read back, %llu CPU-decoded), %llu tagged draws, "
                        "%llu lights over %llu frames (%llu mesh clusters, %llu sprite lights, %llu too dim); HD replacements %llu (%llu emit, %llu by an _e map; %llu rows by name from originals); light culling %d (%llu draws, %.1f lights kept, %.1f culled a draw), quad %d\n",
                emi.mode, emi.overlay ? " + overlay" : "", emi.census ? " + census" : "", (unsigned long long)emi.n_tex,
                (unsigned long long)emi.n_tagged, (unsigned long long)emi_n_rb, (unsigned long long)emi_n_cpu,
                (unsigned long long)emi.n_draw_tagged, (unsigned long long)emi.n_lights, (unsigned long long)emi.n_light_frames,
                (unsigned long long)emi.n_mesh_clu, (unsigned long long)emi.n_im_lights, (unsigned long long)emi.n_dropped,
                (unsigned long long)emi.n_rep, (unsigned long long)emi.n_rep_tagged, (unsigned long long)emi.n_rep_emap, (unsigned long long)emi.n_bridge,
                emi_cull, (unsigned long long)emi_st[0], emi_st[0] ? (double)emi_st[1] / emi_st[0] : 0.0, emi_st[0] ? (double)emi_st[2] / emi_st[0] : 0.0, emi_quad);
    }

    NrTex *nr_tex_get(const GpuNrDraw &g)
    {
        if (g.rep) {
            if (NrTex *t = nr_rep_get(g.rep)) return t;   /* (else the decoded texture) */
        }
        const GpuRect &rc = g.dec_rect;
        nr_clock++;
        uint64_t hk = nr_hash(g.dec_key, rc);
        if (NrTex *f = nr_find(g.dec_key, rc, hk)) {
            f->used = nr_clock;
            return f;
        }
        if (g.tex_cached_only) return NULL;
        int w = rc.x1 - rc.x0, h = rc.y1 - rc.y0;
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return NULL;
        NrTex *e = NULL;
        if (!nr_tex_budget) {
            const char *mb = getenv("RG_NR_TEXCACHE_MB");
            nr_tex_budget = (size_t)(mb ? atol(mb) : 384) << 20;
            if (nr_tex_budget < (8u << 20)) nr_tex_budget = 8u << 20;
            nr_tex.reserve(NR_TEX_MAX);
        }
        size_t need = (size_t)w * h * 4;
#if defined(_WIN64)
        if (nr_tex.size() < NR_TEX_MAX && nr_tex_bytes + need <= nr_tex_budget && (nr_tex.empty() || !rg_x64_va_tight(need))) {
#else
#line 2355
        if (nr_tex.size() < NR_TEX_MAX && nr_tex_bytes + need <= nr_tex_budget) {
#endif
#line 2356
            nr_tex.push_back(NrTex());
            e = &nr_tex.back();
            memset(e->key, 0, sizeof e->key);
            e->rect = GpuRect{ 0, 0, 0, 0 };
            e->valid = 0; e->tw = e->th = 0; e->used = 0; e->h = 0;
            e->img = Img();
            e->rtgen = 0;
        } else {
            NrTex *any = NULL, *same = NULL;
            for (NrTex &c : nr_tex) {
                if (c.tw == w && c.th == h && (!same || c.used < same->used)) same = &c;
                if (!any || c.used < any->used) any = &c;
            }
            e = (same && (nr_clock - same->used) * 4 >= (nr_clock - any->used) * 3) ? same : any;
            if (e->valid) nr_map.erase(e->h);
            if (e->tw != w || e->th != h) {
                if (e->img.i) nr_tex_bytes -= (size_t)e->tw * e->th * 4;
                img_defer(e->img);
                e->tw = e->th = 0;
            } else if (e->img.i) {
                /* reused in place: earlier draws sampling it must be done before the new texels land */
                end_rp();
            }
        }
        if (!e->img.i) {
            if (!img_make(e->img, w, h, VK_FORMAT_R8G8B8A8_UNORM,
                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                              (rt_on ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0), true)) {   /* RT2b: rt_alpha copies it */
                img_free(e->img);
                e->valid = 0;
                return NULL;
            }
            e->tw = w; e->th = h;
            nr_tex_bytes += need;
        }
        if (e->valid) nr_map.erase(e->h);
        e->valid = 0;
        e->h = hk;
        nr_map[hk] = (uint32_t)(e - nr_tex.data());
        if (g.dec_rgba) {
            RA ra = ring_put(g.dec_rgba, need, 16);
            if (!ra.p) return NULL;
            pre_op_at(__LINE__, 3);   /* (from the host-written ring: an image transfer) */
            VkBufferImageCopy c = {};
            c.bufferOffset = ra.off;
            c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            c.imageSubresource.layerCount = 1;
            c.imageExtent = { (uint32_t)w, (uint32_t)h, 1 };
            vkCmdCopyBufferToImage(cb(), ra.b, e->img.i, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
            post_op_img();
        } else {
            GpuDrawCB c = g.dec_cb;
            c.d[3][3] = 0;
            c.d[10][2] = (uint32_t)rc.x0 | ((uint32_t)rc.y0 << 16);
            c.d[10][3] = (uint32_t)rc.x1 | ((uint32_t)rc.y1 << 16);
            spre();   /* (gsm stage B) through the store */
            slots_clear();
            set_ubo(0, &c, sizeof c);
            set_buf(B_T + 12, st.b, 0, VK_WHOLE_SIZE);
            set_tbuf(B_T + 5, clut.view);
            set_img(B_U + 0, e->img.uv);
            /* (reads local memory and the CLUT, written only by operations that are not image-only:
             * barrier()'s kind 4 then orders them fully) */
            dispatch(sh_cs_st_decode, (uint32_t)(w + 7) / 8, (uint32_t)(h + 7) / 8, 1, true);
        }
        memcpy(e->key, g.dec_key, sizeof e->key);
        e->rect = rc;
        e->valid = 1;
        e->rtgen = ++rt_tex_gen;
        e->used = nr_clock;
        n_nr_tex++;
        e->etex = NULL;
        if (emi.any()) emi_capture(e, g.dec_rgba);   /* (rt8) */
        return e;
    }

    /* GS blend ((A - B) * C >> 7) + D as dual-source blending (nr_d3d11.cpp nr_blend) */
    void nr_blend(GKey &k, int abe, uint32_t abcd, uint32_t cmask)
    {
        k.cmask = (uint8_t)(cmask & 15u);
        k.blend = 0;
        k.sb = VK_BLEND_FACTOR_ONE; k.db = VK_BLEND_FACTOR_ZERO; k.op = VK_BLEND_OP_ADD;
        if (!abe) return;
        int A = (int)(abcd & 3), B = (int)((abcd >> 2) & 3), D = (int)((abcd >> 6) & 3);
        int csa = D == 0, csb = (A == 0) - (B == 0), cda = D == 1, cdb = (A == 1) - (B == 1);
        auto fac = [&](int a, int bb, bool *neg) -> VkBlendFactor {
            *neg = false;
            if (a == 0 && bb == 0) return VK_BLEND_FACTOR_ZERO;
            if (a == 1 && bb == 0) return VK_BLEND_FACTOR_ONE;
            if (a == 0 && bb == 1) return VK_BLEND_FACTOR_SRC1_ALPHA;
            if (a == 1 && bb == -1) return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
            if (a == 0 && bb == -1) { *neg = true; return VK_BLEND_FACTOR_SRC1_ALPHA; }
            n_nr_blend_approx++;
            return VK_BLEND_FACTOR_ONE;
        };
        bool ns, nd;
        k.blend = 1;
        k.sb = (uint8_t)fac(csa, csb, &ns);
        k.db = (uint8_t)fac(cda, cdb, &nd);
        k.op = (uint8_t)(ns && !nd ? VK_BLEND_OP_REVERSE_SUBTRACT : nd && !ns ? VK_BLEND_OP_SUBTRACT : VK_BLEND_OP_ADD);
        if (ns && nd) n_nr_blend_approx++;
    }
    /* (vkdirect) graphics.pipeline = direct (gpu_internal.h GpuNrDraw.direct; nr_d3d11.cpp nr_blend_direct):
     * the shader's premultiplied source term, one fixed-function factor for the destination */
    void nr_blend_direct(GKey &k, int abe, int dst, int op, int src, uint32_t cmask)
    {
        k.cmask = (uint8_t)(cmask & 15u);
        k.blend = 0;
        k.sb = VK_BLEND_FACTOR_ONE; k.db = VK_BLEND_FACTOR_ZERO; k.op = VK_BLEND_OP_ADD;
        if (!abe) return;
        static const uint8_t df[6] = { VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC1_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA,
                                       VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA };
        static const uint8_t sf[4] = { VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_DST_COLOR };
        k.blend = 1;
        k.sb = sf[src >= 0 && src < 4 ? src : 0];
        k.db = df[dst >= 0 && dst < 6 ? dst : 0];
        /* (REVERSE_SUBTRACT = destination term - source term) */
        k.op = (uint8_t)(op == 1 ? VK_BLEND_OP_REVERSE_SUBTRACT : op == 2 ? VK_BLEND_OP_SUBTRACT : VK_BLEND_OP_ADD);
    }

    void ensure_snapshot(Target &t)
    {
        if (t.snap) return;
        if (!image_raw(&t.snap, &t.snap_al, t.w * scale, t.h * scale, t.fmt,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false))
            return;
        t.snap_view = view_make(t.snap, t.fmt, VK_IMAGE_ASPECT_COLOR_BIT);
    }
    void snapshot_rect(Target &t, const GpuRect &r)
    {
        ensure_snapshot(t);
        int x0 = r.x0 < 0 ? 0 : r.x0, y0 = r.y0 < 0 ? 0 : r.y0;
        int x1 = r.x1 > t.w ? t.w : r.x1, y1 = r.y1 > t.h ? t.h : r.y1;
        if (x1 > x0 && y1 > y0 && t.snap)
            copy_img(t.snap, x0 * scale, y0 * scale, t.img, x0 * scale, y0 * scale, (x1 - x0) * scale, (y1 - y0) * scale, false, 100000 + __LINE__);   /* (RG_VK_STATS: 100000 + line = an own-target snapshot) */
    }

    /* ======================================================== ray tracing (docs/RAYTRACING.md)
     * RT1 spike: graphics.raytracing on a device with VK_KHR_acceleration_structure +
     * VK_KHR_ray_query.  Opaque, rigid native meshes drawn into a frame-sized target are the casters:
     * one BLAS per mesh, built from its own vertex / index buffers (int16 positions as
     * R16G16B16A16_SNORM), cached with the mesh; one TLAS instance per (mesh, object matrix), the
     * transform = object matrix x position scale.  The instances a frame draws are collected by
     * nr_draw and the TLAS is rebuilt when the first draw of a newer record frame arrives
     * (rt_frame): draws read the TLAS of the frame before (static geometry: exact).  Receivers
     * draw through VS_nr_rt / PS_nr_rt: shadow rays to the sun.  RT2: alpha-tested casters cut out by
     * their texture's alpha in the ray query's candidate loop (RT2b), the sun from the area light
     * set, the sticky set of culled casters (RT2a), soft penumbra (several rays in the light's cone). */
    bool rt_on = false;
    int rt_dbg = 0;
    VkDeviceSize rt_scratch_align = 256, rt_scr_off = 0;
    RtAS rt_tlas;
    uint32_t rt_tlas_cap = 0;
    bool rt_tlas_stale = false;
    Buf rt_scratch, rt_ibuf;
    /* a caster instance: the mesh, its object matrix x position scale and (RT2b) the alpha-tested
     * material: tgen = the texture's decode (rt_alpha key, 0 = opaque), mfl = ATST | AREF << 8 |
     * TFX << 16 | VCOL << 19 | clamp U << 20 | clamp V << 21 | bilinear << 23, uvs = UV scale xy +
     * scroll offset zw, ma = the material alpha, mc = its clamp (VS_nr: c = min(c, R[8])).  Zeroed
     * whole before filling: the key is a hash of the bytes */
    struct RtInst { uint32_t mesh; float m[12]; uint32_t mfl; uint64_t tgen; float uvs[4]; float ma, mc, vamin, pad; uint64_t rgen; uint32_t rfl, mcol; };   /* (rt5: rgen / rfl / mcol: the reflection hit's material) */
    std::vector<RtInst> rt_inst;
    std::vector<uint64_t> rt_keys;   /* rt_inst's keys */
    std::unordered_set<uint64_t> rt_seen;
    /* RT2b: the material table (64 bytes per TLAS instance, read through its device address by
     * the candidate loop; instanceCustomIndex = the row) and the alpha copies of the textures of
     * alpha-tested casters (RGBA8 texels, by NrTex::rtgen; freed when no instance names them) */
    Buf rt_mbuf;
    VkDeviceAddress rt_mbuf_addr = 0;
    uint32_t rt_mbuf_rows = 0, rt_pmbuf_rows = 0;   /* (rtalpha) rows in the newest table: nr_draw.hlsl RTX.w */
    uint64_t rt_tex_gen = 0;
    /* rb: a host read-back copy, scanned once its submission completed (serial): amin = the
     * smallest texel alpha; a material whose alpha test every texel passes is opaque */
    struct RtAlpha { Buf b, rb; uint32_t w = 0, h = 0; uint64_t ref = 0, serial = 0; VkDeviceAddress addr = 0; int amin = -1; };
    std::unordered_map<uint64_t, RtAlpha> rt_alpha;
    /* RT2a: the sticky set: casters kept after the game stops drawing them (culled off screen,
     * behind the camera), by key; only instances drawn in at least two frames at the same
     * transform (static geometry: a moving object's transforms are each seen once), aged out after
     * rt_stick_max frames unseen, cleared when a frame's casters are mostly new (a map change) */
    struct RtStick { RtInst in; uint64_t last = 0; uint32_t nseen = 0; };
    std::unordered_map<uint64_t, RtStick> rt_stick;
    /* RT2c (docs/RAYTRACING.md "Characters"): skinned casters (the composited characters' Z-scale
     * parts and directly drawn skinned meshes).  Their vertices are posed on the CPU with VS_nr's
     * math (decode x scale, the bones, the object matrix: world space, before the composite's
     * offscreen projection) at draw time; rt_frame uploads them into a per-(mesh, occurrence)
     * float3 buffer and builds its BLAS (identity instance transform), refits it while the same
     * mesh keeps the slot (topology fixed per mesh), rebuilt every RT_DYN_REBUILD frames.  Masks:
     * 4 opaque, 8 cut-out (as 1 / 2 for the map). */
    enum { RT_DYN_REBUILD = 16, RT_DYN_AGE = 90 };
    struct RtDynPend { RtInst in; size_t off; uint32_t nv; };
    /* (rtnext, docs/RAYTRACING.md "RT12") the characters' current pose: a game frame's skinned records posed before its draws
     * (nr_scene.c rt_prepose_scan -> rt_prepose); rt_dyn_frame gives each of the last frame's posed parts (its classification)
     * the nearest pre-posed record of the same mesh instead of moving the last pose on.  $RG_RT_PREPOSE=1: on (default off: rt7) */
    struct RtPre { uint32_t mesh, nv; size_t off; float c[3]; bool used; };
    std::vector<RtPre> rt_pre;
    std::vector<float> rt_prepos;
    uint32_t rt_pre_frame = 0;
    int rt_precfg = -1;
    /* (rt14q, docs/RAYTRACING.md "RT14q") $RG_RT_NEXTDEF=1: the defaults proposed for the USER's open RT decisions, behind
     * one switch until decided -- half-resolution GI ($RG_RT_GI_HR=1), characters at their frame's pose ($RG_RT_PREPOSE=1),
     * GI's young-history denoise ($RG_RT_GI_YOUNG=1025: the a-trous pass after a camera cut).  An explicit env knob wins */
    /* (rt14q) the GI history / half-resolution request keep the nearest fragment of a present (a fix: hidden surfaces drawn after
     * the visible one reset its history every present); $RG_RT_GI_ZW=0 = before */
    static int rt_gizw()
    {
        static int v = -1;
        if (v < 0) { const char *e = getenv("RG_RT_GI_ZW"); v = !(e && e[0] == '0'); }
        return v;
    }
    static int rt_gihdbg()   /* (rt14q) $RG_RT_GI_HDBG=1: the GI history's debug colours (nr_draw.hlsl nr_rt_gi_hdbg) */
    {
        static int v = -1;
        if (v < 0) { const char *e = getenv("RG_RT_GI_HDBG"); v = e && e[0] == '1'; }
        return v;
    }
    static int rt_nextdef()
    {
        static int v = -1;
        if (v < 0) { const char *e = getenv("RG_RT_NEXTDEF"); v = e && e[0] == '1'; }
        return v;
    }
    uint64_t rst_pre[5] = {};   /* frames with poses, records posed, parts given them, parts not; vertices in the error census */
    double rt_pre_err = 0.0, rt_pre_ms = 0.0;
    int rt_prepose_on() override
    {
        if (rt_precfg < 0) { const char *e = getenv("RG_RT_PREPOSE"); rt_precfg = e && *e ? e[0] == '1' : rt_nextdef(); }   /* (rtnext, paused: off by default until gated; rt14q: on with $RG_RT_NEXTDEF=1) */
        return rt_on && rt_chars && rt_precfg ? 1 : 0;
    }
    void rt_prepose(const gpu_nr_draw *d) override
    {
        if (!rt_prepose_on() || !d->rt_frame || !d->mesh.nvtx) return;
        const auto t0 = std::chrono::steady_clock::now();
        if (d->rt_frame != rt_pre_frame) { rt_pre.clear(); rt_prepos.clear(); rt_pre_frame = d->rt_frame; rst_pre[0]++; }
        RtPre p;
        p.mesh = d->mesh.id;
        p.nv = d->mesh.nvtx;
        p.off = rt_prepos.size();
        p.used = false;
        rt_prepos.resize(p.off + (size_t)p.nv * 3);
        if (!rt_pose(d, true, &rt_prepos[p.off])) { rt_prepos.resize(p.off); return; }
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        const float *a = &rt_prepos[p.off];
        for (uint32_t v = 0; v < p.nv; v++)
            for (int c = 0; c < 3; c++) { lo[c] = a[3 * v + c] < lo[c] ? a[3 * v + c] : lo[c]; hi[c] = a[3 * v + c] > hi[c] ? a[3 * v + c] : hi[c]; }
        for (int c = 0; c < 3; c++) p.c[c] = 0.5f * (lo[c] + hi[c]);
        rt_pre.push_back(p);
        rst_pre[1]++;
        rt_pre_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    std::vector<RtDynPend> rt_dynp;
    std::vector<float> rt_dynpos;
    struct RtDyn { RtAS blas; Buf vb; uint32_t nv = 0, nt = 0, mesh = 0, nbuilt = 0; uint64_t last = 0; float pc[3] = {}, pd[3] = {}; uint64_t pfr = 0;
                   std::vector<float> pp, ps; uint64_t vfr = 0;
                   std::vector<float> pre; uint64_t prefr = 0; };   /* (rt7) the last frame's posed vertices and their step; (rtnext) the pre-pose its TLAS used */
    /* (rt4) a game frame's TLAS holds the characters of the frame before (casters are collected
     * while a frame draws): each posed part is moved on by its own last step (bounding-box centre,
     * frame to frame) so its shadow does not trail by a game frame.  Steps longer than rt_xmax
     * units (cuts, warps) are not extrapolated.  $RG_RT_EXTRAP=0: off (rt3), =N: rt_xmax N */
    float rt_xmax = 40.0f;
    /* (rt7) the pose too: each vertex of a posed part moves on by its own last step (frame to frame),
     * so a limb's swing is predicted as well as the part's travel (reflections of the characters on the
     * map's metal, and their shadows).  Only when the part's whole step is under rt_xmax (as rt4);
     * a vertex step is clamped to rt_xmax.  $RG_RT_XVERT=0: the part's step only (rt4) */
    int rt_xvert = -1;
    std::unordered_map<uint64_t, RtDyn> rt_dyn;
    /* the posed world positions of a skinned draw (out: 3 floats per vertex; false: not posable) */
    static bool rt_pose(const gpu_nr_draw *d, bool skin, float *out)
    {
        const uint8_t *vb = (const uint8_t *)d->mesh.vtx;
        if (!vb || d->mesh.stride != 28) return false;
        float wk;
        { const uint32_t u = 0x3B808081u; memcpy(&wk, &u, 4); }   /* the decode pieces' LOI (1 / 255) */
        const float(*B)[4] = d->bones, (*W)[4] = d->rt;
        for (uint32_t i = 0; i < d->mesh.nvtx; i++, vb += 28) {
            int16_t q[3];
            memcpy(q, vb, 6);
            float p[3];
            for (int c = 0; c < 3; c++) p[c] = (float)q[c] * (1.0f / 32768.0f) * d->cb[4][c];
            if (skin) {
                float a[3] = { 0, 0, 0 };
                for (int k = 0; k < 4; k++) {
                    const float w = (float)vb[24 + k] * wk;
                    const unsigned r = vb[20 + k];
                    if (w == 0.0f) continue;
                    for (int c = 0; c < 3; c++) {
                        float s = 0.0f;   /* (rows past the 256 uploaded read as 0, as the cbuffer) */
                        if (r < 256) s += B[r][c] * p[0] * w;
                        if (r + 1 < 256) s += B[r + 1][c] * p[1] * w;
                        if (r + 2 < 256) s += B[r + 2][c] * p[2] * w;
                        if (r + 3 < 256) s += B[r + 3][c] * w;
                        a[c] += s;
                    }
                }
                p[0] = a[0]; p[1] = a[1]; p[2] = a[2];
            }
            for (int c = 0; c < 3; c++) out[3 * i + c] = W[0][c] * p[0] + W[1][c] * p[1] + W[2][c] * p[2] + W[3][c];
        }
        return true;
    }
    float rt_fnear = 40.0f, rt_ffar = 110.0f;   /* (rt3: 50, 160 -> 40, 110: Juraika 4x cost, the look unchanged) */
    /* enclosure (docs/RAYTRACING.md "Interiors"): receivers count their sun-facing pixels and the
     * shadowed ones (nr_draw.hlsl g_rtstat, one slot of 8 bytes per game frame, read back 8 frames
     * later); a scene where nearly every sun-facing pixel is shadowed is an interior / a covered
     * place whose key light the art already bakes in: the shadow strength fades out there */
    enum { RT_STAT_SLOTS = 64 };
    /* (rtalpha) after the slots: the lookup guard's counters (nr_draw.hlsl NR_RT_BAD_AT = 512: bad row,
     * triangle, vertex; the last bad lookup's row, triangle / index, bound, table rows) */
    enum { RT_STAT_BAD = RT_STAT_SLOTS * 8, RT_STAT_BYTES = RT_STAT_BAD + 32 };
    uint32_t rt_bad[8] = {};
    uint64_t rt_bad_serial = 0, rt_bad_reads = 0;
    Buf rt_stat, rt_statrb;   /* device-local counters (shader atomics), host read-back copies */
    uint64_t rt_stat_serial[RT_STAT_SLOTS] = {};
    float rt_encl = 0.0f, rt_kstr = 1.0f, rt_elo = 0.6f, rt_ehi = 0.85f;
    int rt_encl_on = 1, rt_statlog = -1;
    double rt_encl_sum = 0.0;
    uint64_t rt_encl_n = 0;
    int rt_chars = 1, rt_stick_max = 1800, rt_alpha_on = 1, rt_rays = 1, rt_sunsrc = 1;
    float rt_len = 8000.0f, rt_off = 0.5f, rt_offd = 0.002f, rt_smin = 0.45f, rt_smax = 0.8f, rt_sfix = -1.0f, rt_cone = 0.02f;
    int rt_minw = 512;
    long rt_dynlog = -1;   /* $RG_RT_DYNLOG */
    bool rt_rchr = false;  /* the receiver being drawn is a character part (rt_cb: trace masks) */
    float rt_lastL[3] = { 0, 0, 0 };   /* the last receiver's light direction (stats) */
    /* the sun (RT2, docs/RAYTRACING.md "Light model"): the drawn map area's key light (rows 8-10 of
     * every record: nr_rt_area_light, from MapAreasDrawLit_1e1830's light sets); without it for 8
     * record frames, light 0 of the lit (NRV_LIGHT) draws (RT1: Character2LightBlend's copy of
     * the same set); a key light darker than RT_SUN_MIN: no shadows */
    float rt_sun[3][4] = {};   /* direction (towards the light), colour, ambient */
    bool rt_sun_ok = false;
    int rt_sun_kind = 0;       /* 1 area light set, 2 lit draws */
    uint32_t rt_sun_area_frame = 0;
    uint64_t rt_sun_n = 0;
    uint32_t rt_cur = 0;   /* the newest record frame seen (gpu_nr_draw.rt_frame) */
    int rt_class = -1;     /* $RG_RT_CLASS=1: draw-class histogram at exit */
    std::map<uint32_t, uint64_t> rt_hist;
    struct RtStats {
        uint64_t frames, tlas, blas, blas_fail, inst, inst_max, tris, recv, cast, cast_dup, sk_skin, sk_var, sk_target,
            sk_blend, sk_ate, sk_nolight, sk_stale, cast_alpha, alpha_copies, alpha_bytes, alpha_opaque, inst_cut, stick_inst, stick_clear,
            sun_area, sun_lit, sun_dark, recv_skin, recv_aoonly, recv_refl, recv_water, cast_chr, dyn_build, dyn_refit, dyn_inst, dyn_extrap, x_n, xv_n, xv_parts;
        double ms_cpu, x_err0, x_err1, xv_err0, xv_err1, xv_err2;
    } rst = {};
    void rt_params()
    {
        const char *e;
        if ((e = getenv("RG_RT_LEN"))) rt_len = (float)atof(e);
        if ((e = getenv("RG_RT_OFFSET"))) rt_off = (float)atof(e);
        if ((e = getenv("RG_RT_OFFSET_D"))) rt_offd = (float)atof(e);
        if ((e = getenv("RG_RT_SHADE"))) rt_sfix = (float)atof(e);   /* a fixed multiplier for shadowed pixels */
        if ((e = getenv("RG_RT_MINW"))) rt_minw = atoi(e);           /* casters / receivers: targets at least this wide */
        if ((e = getenv("RG_RT_ALPHA"))) rt_alpha_on = atoi(e);      /* 0: alpha-tested casters solid (RT1) */
        if ((e = getenv("RG_RT_STICKY"))) rt_stick_max = atoi(e);    /* frames a culled caster stays; 0 off */
        if ((e = getenv("RG_RT_RAYS"))) rt_rays = atoi(e);           /* shadow rays per pixel (soft penumbra) */
        if ((e = getenv("RG_RT_CONE"))) rt_cone = (float)atof(e);    /* the light's angular radius (tangent) */
        if ((e = getenv("RG_RT_SUN"))) rt_sunsrc = !strcmp(e, "lit") ? 2 : 1;   /* area (default) | lit (RT1) */
        if ((e = getenv("RG_RT_FOLIAGE"))) { rt_fnear = (float)atof(e); const char *c = strchr(e, ','); rt_ffar = c ? (float)atof(c + 1) : 0.0f; }   /* near,far; "0" off */
        if ((e = getenv("RG_RT_ENCLOSED"))) { rt_encl_on = atoi(e) != 0; const char *c = strchr(e, ','); if (c) { rt_elo = (float)atof(c + 1); c = strchr(c + 1, ','); if (c) rt_ehi = (float)atof(c + 1); } }   /* 0 off | 1,lo,hi */
        if ((e = getenv("RG_RT_CHARS"))) rt_chars = atoi(e);         /* 0: skinned meshes do not receive */
        if ((e = getenv("RG_RT_SMIN"))) rt_smin = (float)atof(e);
        if ((e = getenv("RG_RT_SMAX"))) rt_smax = (float)atof(e);
        if ((e = getenv("RG_RT_FILTER"))) rt_filt = atoi(e);         /* 0: no penumbra filter (RT2) */
        if ((e = getenv("RG_RT_HALF"))) rt_half = atoi(e);           /* 0: every pixel traces the map every present, 1 half, 2 quarter rate */
        if ((e = getenv("RG_RT_AO_LIT"))) rt_aolit = (float)atof(e);
        if ((e = getenv("RG_RT_AO_IN"))) rt_aostr_in = (float)atof(e);
        if ((e = getenv("RG_RT_AO_NOSUN"))) rt_ao_nosun = atoi(e);
        if ((e = getenv("RG_RT_REFL"))) { rt_refl = atoi(e) != 0; const char *c = strchr(e, ','); if (c) { rt_rstr = (float)atof(c + 1); c = strchr(c + 1, ','); if (c) rt_rlen = (float)atof(c + 1); } }   /* 0 | 1[,strength[,length]] */
        if ((e = getenv("RG_RT_REFL_CLASS"))) rt_rclass = atoi(e);
        if ((e = getenv("RG_RT_REFL_FOG"))) rt_rfog = atoi(e);
        if ((e = getenv("RG_RT_REFL_FADE"))) rt_rfade = (float)atof(e);
        if ((e = getenv("RG_RT_REFL_SMOOTH"))) rt_rsmooth = atoi(e);
        if ((e = getenv("RG_RT_REFL_FLOOR"))) { rt_rfloor_in = (float)atof(e); const char *c = strchr(e, ','); rt_rfloor_out = c ? (float)atof(c + 1) : rt_rfloor_in; }   /* (rt7) in[,out] */
        if ((e = getenv("RG_RT_AO"))) { rt_ao = atoi(e) != 0; const char *c = strchr(e, ','); if (c) { rt_aolen = (float)atof(c + 1); c = strchr(c + 1, ','); if (c) rt_aostr = (float)atof(c + 1); } }   /* 0 | 1[,length[,strength]] */
        if ((e = getenv("RG_RT_FEXP"))) rt_fexp = atoi(e) & 15;     /* measurement: 1 no history read, 2 no write, 4 no characters-only ray, 8 no map rays */
        /* (rtgi) RT10 bounce GI: $RG_RT_GI=mode[,strength[,length]] (mode 0 off, 1 on, 2 the added light alone) */
        if ((e = getenv("RG_RT_GI")) && *e) { rt_gi = atoi(e); const char *c = strchr(e, ','); if (c) { rt_gistr = (float)atof(c + 1); c = strchr(c + 1, ','); if (c) rt_gilen = (float)atof(c + 1); } }
        if (rt_gi < 0 || rt_gi > 2) rt_gi = 0;
        if ((e = getenv("RG_RT_GI_QUAD")) && *e) rt_giq = atoi(e);     /* one GI ray per 2 x 2 quad from this internal resolution up (0 off) */
        if ((e = getenv("RG_RT_GI_HALF")) && *e) rt_gihalf = atoi(e);  /* 1: settled pixels trace the bounce in every other 8 x 8 tile per present */
        if ((e = getenv("RG_RT_GI_HIT")) && *e) rt_gihit = atoi(e);    /* bits: 1 the sun's shadow at the hit, 2 emissive lights at the hit, 4 cut-out casters hit (candidate loop), 8 cut-outs traced solid + one alpha test (cheaper; 4 off) */
        if ((e = getenv("RG_RT_GI_FILL")) && *e) rt_gik = (float)atof(e);   /* the dark-pixel weight's K (0: none, the bounce added everywhere alike) */
        if ((e = getenv("RG_RT_GI_SPATIAL")) && *e) rt_girad = (float)atof(e);   /* the history's spatial taps' radius in internal pixels (0 off; < 0: 1.5 x scale) */
        if ((e = getenv("RG_RT_GI_HLEN")) && *e) rt_gihlen = (float)atof(e);     /* the history's longest length (frames) */
        if ((e = getenv("RG_RT_GI_RAYS")) && *e) rt_girays = atoi(e);            /* (measurement) rays per pixel: with RG_RT_GI_HLEN=1 a converged reference */
        /* (rtgi2) RT10 follow-ups (docs/RAYTRACING.md "RT10b"): foliage levers, characters, sky, interiors */
        if ((e = getenv("RG_RT_GI_CUT")) && *e) { rt_gicut = atoi(e); const char *c = strchr(e, ','); if (c) { rt_gipeel = atoi(c + 1); c = strchr(c + 1, ','); if (c) { rt_gibud = atoi(c + 1); c = strchr(c + 1, ','); if (c) rt_gireach = (float)atof(c + 1); } } }   /* bits[,layers[,budget[,reach]]] (nr_draw.hlsl RTGK) */
        if ((e = getenv("RG_RT_GI_CHR")) && *e) { rt_gichr = atoi(e); const char *c = strchr(e, ','); if (c) { rt_gicm = (float)atof(c + 1); c = strchr(c + 1, ','); if (c) rt_gicr = atoi(c + 1); } }   /* bits[,clamp margin[,rays]] (RTGC) */
        if ((e = getenv("RG_RT_GI_SKY")) && *e) { rt_gisky = (float)atof(e); const char *c = strchr(e, ','); rt_giskyc[0] = -1.0f; if (c) { rt_giskyc[0] = (float)atof(c + 1); c = strchr(c + 1, ','); rt_giskyc[1] = c ? (float)atof(c + 1) : rt_giskyc[0]; c = c ? strchr(c + 1, ',') : NULL; rt_giskyc[2] = c ? (float)atof(c + 1) : rt_giskyc[1]; } }   /* strength[,r,g,b] (default the fog colour) */
        if ((e = getenv("RG_RT_GI_IN")) && *e) rt_giin = (float)atof(e);   /* the strength's factor in enclosed places / without a sun */
        if ((e = getenv("RG_RT_GI_HR")) && *e) rt_gihr = atoi(e);
        else if (rt_nextdef()) rt_gihr = 1;   /* (rt14q) */
        if ((e = getenv("RG_RT_GI_HRCUT")) && *e) rt_hrcut = atoi(e);
        if ((e = getenv("RG_RT_GI_YOUNG")) && *e) rt_giyoung = (int)strtol(e, NULL, 0);   /* (rt13b) the young-history denoise bits (0x.. ok) */
        else if (rt_nextdef()) rt_giyoung = 1025;   /* (rt14q) */
        if ((e = getenv("RG_RT_GI_HRCUT_PX")) && *e) rt_hrcut_px = (float)atof(e);   /* (rt13) half resolution: 1 the present after a camera cut traces its own bounce (default), 0 off (rtnext), 2 + print each present's camera step */   /* (rtnext) 1: half-resolution GI (a deferred pass traces per 2 x 2 cell), 0 inline (rtgi2), 2 a pixel without sample or history traces itself */
        if (rt_gi && !rt_filt) rt_gi = 0;   /* (the bounce needs the filter's history) */
        rt_rays = rt_rays < 1 ? 1 : rt_rays > 16 ? 16 : rt_rays;
    }
    void rt_print_stats()
    {
        if (!rt_on) return;
        if (rt_zpre > 0) fprintf(stderr, "rg rt zpre: %llu receiver draws with a depth-only pass first ($RG_RT_ZPRE)\n", (unsigned long long)rt_zpre_n);   /* (rtperf) */
        if (rt_tlas1 > 0) fprintf(stderr, "rg rt tlas1: %llu frames' two TLAS built in one call ($RG_RT_TLAS1)\n", (unsigned long long)rt_tlas1_n);   /* (rtperf) */
        /* (rtalpha) the lookup guard (nr_draw.hlsl nr_rt_tri): 0 0 0 = every hit named a row, triangle and vertices in range */
        fprintf(stderr, "rg rt bounds: bad lookups row %u triangle %u vertex %u, lookups %u ($RG_RT_GUARD=3) (%llu read-backs%s)\n", rt_bad[0], rt_bad[1], rt_bad[2],
                rt_bad[7], (unsigned long long)rt_bad_reads, rt_bad_reads ? "" : "; not counted: no counters, $RG_RT_ENCLOSED=0");
        for (auto &e : rt_hist)
            fprintf(stderr, "rg rt class: abe %u zwrite %u ate %u alpha %02x tme %u var %03x: %llu draws\n", e.first & 1, (e.first >> 1) & 1,
                    (e.first >> 2) & 1, (e.first >> 8) & 0xFF, (e.first >> 3) & 1, e.first >> 16, (unsigned long long)e.second);
        fprintf(stderr, "rg rt: %llu frames, %llu TLAS builds (%llu instances, max %llu, sticky %llu, %llu clears), %llu BLAS (%llu triangles, %llu refused), "
                        "%llu receiver draws (%llu skinned), %llu caster draws (%llu repeated, %llu alpha-tested; %llu alpha copies, %.1f MB; instances cut-out %llu, alpha-tested but opaque %llu); skipped: skinned %llu, variant %llu, target %llu, "
                        "blended %llu, translucent casters %llu, no light %llu, stale TLAS %llu; sun: area %llu, lit %llu, dark %llu; CPU %.3f ms per frame; "
                        "last record frame %u, light (%.3f %.3f %.3f) from %s, %d rays\n",
                (unsigned long long)rst.frames, (unsigned long long)rst.tlas, (unsigned long long)rst.inst,
                (unsigned long long)rst.inst_max, (unsigned long long)rst.stick_inst, (unsigned long long)rst.stick_clear,
                (unsigned long long)rst.blas, (unsigned long long)rst.tris,
                (unsigned long long)rst.blas_fail, (unsigned long long)rst.recv, (unsigned long long)rst.recv_skin, (unsigned long long)rst.cast,
                (unsigned long long)rst.cast_dup, (unsigned long long)rst.cast_alpha, (unsigned long long)rst.alpha_copies,
                rst.alpha_bytes / 1048576.0, (unsigned long long)rst.inst_cut, (unsigned long long)rst.alpha_opaque, (unsigned long long)rst.sk_skin, (unsigned long long)rst.sk_var,
                (unsigned long long)rst.sk_target, (unsigned long long)rst.sk_blend, (unsigned long long)rst.sk_ate,
                (unsigned long long)rst.sk_nolight, (unsigned long long)rst.sk_stale, (unsigned long long)rst.sun_area,
                (unsigned long long)rst.sun_lit, (unsigned long long)rst.sun_dark, rst.frames ? rst.ms_cpu / (double)rst.frames : 0.0,
                rt_cur, rt_lastL[0], rt_lastL[1], rt_lastL[2], rt_sun_kind == 1 ? "area light set" : rt_sun_kind == 2 ? "lit draws" : "none", rt_rays);
        fprintf(stderr, "rg rt chars: %llu caster draws, %llu BLAS builds, %llu refits, %llu instances (%llu moved on by their last step; part position error vs the next frame %.2f units without, %.2f with), %llu receiver draws\n",
                (unsigned long long)rst.cast_chr, (unsigned long long)rst.dyn_build, (unsigned long long)rst.dyn_refit,
                (unsigned long long)rst.dyn_inst, (unsigned long long)rst.dyn_extrap, rst.x_n ? rst.x_err0 / (double)rst.x_n : 0.0,
                rst.x_n ? rst.x_err1 / (double)rst.x_n : 0.0, (unsigned long long)rst.recv_skin);
        fprintf(stderr, "rg rt chars pose: %llu parts posed on by their vertices' own last step ($RG_RT_XVERT); vertex position error vs the next frame %.3f units last pose, %.3f moved by the part's step (rt4), %.3f by each vertex's step (%llu vertices)\n",
                (unsigned long long)rst.xv_parts, rst.xv_n ? rst.xv_err0 / (double)rst.xv_n : 0.0, rst.xv_n ? rst.xv_err1 / (double)rst.xv_n : 0.0,
                rst.xv_n ? rst.xv_err2 / (double)rst.xv_n : 0.0, (unsigned long long)rst.xv_n);
        fprintf(stderr, "rg rt motion: mode %d ($RG_RT_MV), %llu moving receiver draws with their previous pose, %llu without (no history), %llu skinned\n",
                rt_mvmode, (unsigned long long)rt_mvst[0], (unsigned long long)rt_mvst[1], (unsigned long long)rt_mvst[2]);
        fprintf(stderr, "rg rt presents: %llu with their own TLAS (RT2d), %llu failed; penumbra filter %s (%llu presents, half rate %d); ambient occlusion %s (%llu receiver draws without a sun); reflections %s (%llu reflective draws, %llu of them water)\n",
                (unsigned long long)rt_npass, (unsigned long long)rt_npass_fail, rt_filt && rt_hist_ok ? "on" : "off",
                (unsigned long long)rt_npres, rt_half, rt_ao ? "on" : "off", (unsigned long long)rst.recv_aoonly, rt_refl ? "on" : "off", (unsigned long long)rst.recv_refl, (unsigned long long)rst.recv_water);
        fprintf(stderr, "rg rt gi: mode %d ($RG_RT_GI / graphics.rt_gi), strength %.2f, length %.0f, quad from %dx, hit bits %d, fill K %.0f, spatial %.1f px, history %.0f; %llu receiver draws\n",
                rt_gi, rt_gistr, rt_gilen, rt_giq, rt_gihit, rt_gik, rt_girad < 0.0f ? 1.5f * (float)scale : rt_girad, rt_gihlen, (unsigned long long)rt_gi_recv);
        fprintf(stderr, "rg rt gi2: cut-outs %d, layers %d, budget %d, reach %.0f ($RG_RT_GI_CUT); characters %d, margin %.1f, rays %d ($RG_RT_GI_CHR); sky %.2f (%s) ($RG_RT_GI_SKY); interiors x%.2f ($RG_RT_GI_IN)\n",
                rt_gicut, rt_gipeel, rt_gibud, rt_gireach, rt_gichr, rt_gicm, rt_gicr, rt_gisky, rt_giskyc[0] >= 0.0f ? "rgb" : "fog colour", rt_giin);
        fprintf(stderr, "rg rt prepose: %s ($RG_RT_PREPOSE); %llu frames with the characters' records posed before their draws, %llu records, parts given their frame's pose %llu, left moved on %llu; vertex error of that pose vs the frame's drawn pose %.4f units (%llu vertices); posing %.3f ms CPU per frame with characters\n",
                rt_prepose_on() ? "on" : "off", (unsigned long long)rst_pre[0], (unsigned long long)rst_pre[1], (unsigned long long)rst_pre[2],
                (unsigned long long)rst_pre[3], rst_pre[4] ? rt_pre_err / (double)rst_pre[4] : 0.0, (unsigned long long)rst_pre[4],
                rst_pre[0] ? rt_pre_ms / (double)rst_pre[0] : 0.0);
        fprintf(stderr, "rg rt gi hr: half resolution %d ($RG_RT_GI_HR), %llu passes, %llu presents' requests without a pass; camera cuts traced %llu of %llu presents ($RG_RT_GI_HRCUT %d, %.0f px); young-history denoise 0x%x ($RG_RT_GI_YOUNG, %llu cuts inline, %llu a-trous passes)\n",
                rt_gihr, (unsigned long long)rt_gihr_n, (unsigned long long)rt_gihr_skip, (unsigned long long)rt_hrcut_n,
                (unsigned long long)rt_hrcut_pres, rt_hrcut, rt_hrcut_px, (unsigned)rt_giyoung, (unsigned long long)rt_ycut_n, (unsigned long long)rt_atrous_n);
        fprintf(stderr, "rg rt polish: next defaults %d ($RG_RT_NEXTDEF), drop-mode character shadows kept indoors in %llu receiver draws ($RG_RT_CHRIN)\n",
                rt_nextdef(), (unsigned long long)rt_chrin_n);
        fprintf(stderr, "rg rt sun census: key light luminance min %.2f max %.2f; draws taking it < 2 (dark) %llu, 2-8 %llu, 8-32 %llu, 32-64 %llu, 64-128 %llu, >= 128 %llu\n",
                rt_sunlum_min < 1e29f ? rt_sunlum_min : 0.0f, rt_sunlum_max, (unsigned long long)rt_sunlum[0], (unsigned long long)rt_sunlum[1],
                (unsigned long long)rt_sunlum[2], (unsigned long long)rt_sunlum[3], (unsigned long long)rt_sunlum[4], (unsigned long long)rt_sunlum[5]);
        fprintf(stderr, "rg rt enclosure: mean shadowed share %.3f over %llu frames, last %.3f, strength %.2f\n",
                rt_encl_n ? rt_encl_sum / (double)rt_encl_n : 0.0, (unsigned long long)rt_encl_n, rt_encl, rt_kstr);
    }
    VkDeviceAddress rt_addr(VkBuffer b)
    {
        VkBufferDeviceAddressInfo i = { VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
        i.buffer = b;
        return vkGetBufferDeviceAddress(dev, &i);
    }
    void rt_as_free(RtAS &a)
    {
        if (a.as) vkDestroyAccelerationStructureKHR(dev, a.as, NULL);
        buf_free(a.buf);
        a = RtAS();
    }
    void rt_as_defer(RtAS &a)
    {
        Del d;
        d.as = a.as;
        d.b = a.buf.b;
        d.a = a.buf.a;
        defer(d);
        a = RtAS();
    }
    bool rt_as_make(RtAS &a, VkAccelerationStructureTypeKHR type, VkDeviceSize size)
    {
        NR_FPU_KEEP("vkCreateAccelerationStructureKHR");   /* (gfxperf8) */
        if (!buf_make(a.buf, size, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, 0))
            return false;
        VkAccelerationStructureCreateInfoKHR ci_ = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR };
        ci_.buffer = a.buf.b;
        ci_.size = size;
        ci_.type = type;
        if (vkCreateAccelerationStructureKHR(dev, &ci_, NULL, &a.as) != VK_SUCCESS) {
            buf_free(a.buf);
            a = RtAS();
            return false;
        }
        VkAccelerationStructureDeviceAddressInfoKHR ai = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR };
        ai.accelerationStructure = a.as;
        a.addr = vkGetAccelerationStructureDeviceAddressKHR(dev, &ai);
        return true;
    }
    void rt_barrier()
    {
        VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        st_n[ST_BARRIER]++;
    }
    /* scratch for one build; builds share the buffer until it is full, then a barrier */
    bool rt_scratch_get(VkDeviceSize need, VkDeviceAddress &addr)
    {
        const VkDeviceSize al = rt_scratch_align;
        need = (need + al - 1) / al * al;
        if (rt_scratch.b && rt_scr_off + need + al > rt_scratch.size && rt_scr_off) {
            rt_barrier();
            rt_scr_off = 0;
        }
        if (!rt_scratch.b || need + al > rt_scratch.size) {
            buf_defer(rt_scratch);
            VkDeviceSize sz = (VkDeviceSize)32 << 20;
            while (sz < need + al) sz *= 2;
            if (!buf_make(rt_scratch, sz, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, 0)) return false;
            rt_scr_off = 0;
        }
        VkDeviceAddress base = rt_addr(rt_scratch.b);
        base = (base + al - 1) / al * al;
        addr = base + rt_scr_off;
        rt_scr_off += need;
        return true;
    }
    bool rt_blas(NrMeshBuf &mb)
    {
        uint32_t nv = mb.vbytes / 28, nt = mb.nidx / 3;
        mb.blas_state = -1;
        if (!nv || !nt) { rst.blas_fail++; return false; }
        VkAccelerationStructureGeometryKHR g = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
        g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;   /* (alpha-tested instances: FORCE_NO_OPAQUE, rt_frame) */
        VkAccelerationStructureGeometryTrianglesDataKHR &t = g.geometry.triangles;
        t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        t.vertexFormat = VK_FORMAT_R16G16B16A16_SNORM;   /* nr_vtx px, py, pz, pw (the 4th is ignored) */
        t.vertexData.deviceAddress = rt_addr(mb.vb.b);
        t.vertexStride = 28;
        t.maxVertex = nv - 1;
        t.indexType = VK_INDEX_TYPE_UINT32;
        t.indexData.deviceAddress = rt_addr(mb.ib.b);
        VkAccelerationStructureBuildGeometryInfoKHR bi = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };
        bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        VkAccelerationStructureBuildSizesInfoKHR sz = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
        { NR_FPU_KEEP("vkGetAccelerationStructureBuildSizesKHR"); vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &nt, &sz); }   /* (gfxperf8) */
        if (!rt_as_make(mb.blas, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sz.accelerationStructureSize)) { rst.blas_fail++; return false; }
        VkDeviceAddress sa;
        if (!rt_scratch_get(sz.buildScratchSize, sa)) { rt_as_free(mb.blas); rst.blas_fail++; return false; }
        bi.dstAccelerationStructure = mb.blas.as;
        bi.scratchData.deviceAddress = sa;
        VkAccelerationStructureBuildRangeInfoKHR r = {};
        r.primitiveCount = nt;
        const VkAccelerationStructureBuildRangeInfoKHR *pr = &r;
        vkCmdBuildAccelerationStructuresKHR(cb(), 1, &bi, &pr);
        mb.blas_state = 1;
        rst.blas++;
        rst.tris += nt;
        return true;
    }
    /* RT2b: the texels of a decoded texture for the candidate loop (a buffer copy of the image, by
     * its decode number: a texture decoded again gets a new copy, the old one stays valid for the
     * instances that still name it) */
    RtAlpha *rt_alpha_get(NrTex *tx)
    {
        if (!tx || !tx->rtgen || !tx->img.i) return NULL;
        auto it = rt_alpha.find(tx->rtgen);
        if (it != rt_alpha.end()) return &it->second;
        RtAlpha a;
        a.w = (uint32_t)tx->tw;
        a.h = (uint32_t)tx->th;
        if (!a.w || !a.h) return NULL;
        if (!buf_make(a.b, (VkDeviceSize)a.w * a.h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                                              VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, 0))
            return NULL;
        pre_op();
        rt_barrier();   /* the decode (compute / copy) is done */
        VkBufferImageCopy c = {};
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.imageSubresource.layerCount = 1;
        c.imageExtent = { a.w, a.h, 1 };
        vkCmdCopyImageToBuffer(cb(), tx->img.i, VK_IMAGE_LAYOUT_GENERAL, a.b.b, 1, &c);
        if (buf_make(a.rb, (VkDeviceSize)a.w * a.h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2))
            vkCmdCopyImageToBuffer(cb(), tx->img.i, VK_IMAGE_LAYOUT_GENERAL, a.rb.b, 1, &c);
        a.serial = subs[ci].serial;
        rt_barrier();   /* before the ray queries read it */
        post_op();
        a.addr = rt_addr(a.b.b);
        rst.alpha_copies++;
        rst.alpha_bytes += (uint64_t)a.w * a.h * 4;
        return &(rt_alpha[tx->rtgen] = a);
    }
    /* the submission with this serial has completed (no wait) */
    bool rt_serial_done(uint64_t sv)
    {
        if (recording && subs[ci].serial <= sv) return false;
        for (int i = 0; i < NSUB; i++)
            if (subs[i].busy && subs[i].serial <= sv && vkGetFenceStatus(dev, subs[i].fence) != VK_SUCCESS) return false;
        return true;
    }
    /* an instance's material row (RT2b; m[14] = the mesh id is set by the caller); cut: an
     * alpha-tested caster whose texels do not all pass (false: its alpha copy is gone, no caster) */
    /* (rtalpha) a row as collected: the 16 words of the material row, then its bounds (rt_top_build
     * uploads the rows, then the bounds after them; nr_draw.hlsl nr_rt_tri): triangles, vertices, texels */
    enum { RT_ROW_U = 20 };
    bool rt_mat(const RtInst &r, NrMeshBuf &mb, uint64_t fr, uint32_t m[RT_ROW_U], bool &cut)
    {
        m[16] = mb.nidx / 3;
        m[17] = mb.vbytes / 28;
        if (r.tgen) {
            auto at = rt_alpha.find(r.tgen);
            if (at == rt_alpha.end()) return false;   /* (its copy failed: no caster rather than a solid card) */
            at->second.ref = fr;
            /* every texel passes the test (GEQUAL / GREATER with the smallest vertex alpha): opaque */
            const int amin = at->second.amin, atst = (int)(r.mfl & 7u), tfx = (int)((r.mfl >> 16) & 3u);
            const float aref = (float)((r.mfl >> 8) & 255u);
            float A = tfx == 0 ? floorf(r.vamin * (float)amin / 128.0f) : tfx == 2 ? (float)amin + r.vamin : (float)amin;
            cut = amin < 0 || !((atst == 5 && A >= aref) || (atst == 6 && A > aref));
            if (!cut) rst.alpha_opaque++;
        }
        if (cut) {
            rst.inst_cut++;
            auto at = rt_alpha.find(r.tgen);
            VkDeviceAddress vb = rt_addr(mb.vb.b), ib = rt_addr(mb.ib.b), ta = at->second.addr;
            m[0] = (uint32_t)vb; m[1] = (uint32_t)(vb >> 32);
            m[2] = (uint32_t)ib; m[3] = (uint32_t)(ib >> 32);
            m[4] = (uint32_t)ta; m[5] = (uint32_t)(ta >> 32);
            m[6] = at->second.w | (at->second.h << 16);
            m[18] = at->second.w * at->second.h;
            m[7] = r.mfl | (1u << 24);   /* (a cut-out: hits far along the ray are foliage, nr_rt_ray) */
            memcpy(&m[8], r.uvs, 16);
            memcpy(&m[12], &r.ma, 4);
            memcpy(&m[13], &r.mc, 4);
        }
        if (rt_refl || rt_gi) {
            /* (rt5) the reflection hit's material (rtgi: and the bounce's hit) (nr_draw.hlsl nr_rt_hitcol): every instance names
             * its mesh's buffers and, when textured, a texel copy; m[7] bit 25 = a material row,
             * bit 26 = textured; m[15] the material colour (RGBA8, 0x80 = 1.0) */
            if (!cut) {
                VkDeviceAddress vb = rt_addr(mb.vb.b), ib = rt_addr(mb.ib.b), ta = 0;
                uint32_t wh = 0, fl = r.rfl;
                if (r.rgen) {
                    auto at = rt_alpha.find(r.rgen);
                    if (at != rt_alpha.end()) { at->second.ref = fr; ta = at->second.addr; wh = at->second.w | (at->second.h << 16); m[18] = at->second.w * at->second.h; }
                    else fl &= ~(1u << 26);
                }
                m[0] = (uint32_t)vb; m[1] = (uint32_t)(vb >> 32);
                m[2] = (uint32_t)ib; m[3] = (uint32_t)(ib >> 32);
                m[4] = (uint32_t)ta; m[5] = (uint32_t)(ta >> 32);
                m[6] = wh;
                m[7] = fl | (1u << 25);
                memcpy(&m[8], r.uvs, 16);
            } else {
                m[7] |= (1u << 25) | (1u << 26);
            }
            m[15] = r.mcol;
        }
        return true;
    }
    /* RT2c: the frame's posed characters into their BLAS (slot = mesh id + its occurrence in the
     * frame; a slot keeps its mesh's topology, so a later frame refits it) and their instances */
    bool rt_dyn_frame(uint64_t fr, std::vector<VkAccelerationStructureInstanceKHR> &ins, std::vector<uint32_t> &mats, uint64_t kbase = 0)
    {
        std::unordered_map<uint32_t, uint32_t> occ;
        /* all positions in one upload (float3, 16-aligned per draw) */
        std::vector<VkDeviceSize> doff(rt_dynp.size());
        VkDeviceSize tot = 0;
        for (size_t i = 0; i < rt_dynp.size(); i++) { doff[i] = tot; tot += ((VkDeviceSize)rt_dynp[i].nv * 12 + 15) & ~(VkDeviceSize)15; }
        RA ra = ring_alloc(tot, 16);
        if (!ra.p) return false;
        for (size_t i = 0; i < rt_dynp.size(); i++) memcpy(ra.p + doff[i], &rt_dynpos[rt_dynp[i].off], (size_t)rt_dynp[i].nv * 12);
        struct Job { RtDyn *e; NrMeshBuf *mb; size_t i; bool upd; bool vx; float ac[3]; };
        std::vector<Job> jobs;
        for (size_t i = 0; i < rt_dynp.size(); i++) {
            const RtDynPend &p = rt_dynp[i];
            auto mi = nr_mesh.find(p.in.mesh);
            if (mi == nr_mesh.end()) continue;
            NrMeshBuf &mb = mi->second;
            const uint32_t nt = mb.nidx / 3;
            if (!nt || mb.vbytes / 28 != p.nv) continue;
            const uint64_t key = kbase | (uint64_t)p.in.mesh << 16 | occ[p.in.mesh]++;
            RtDyn &e = rt_dyn[key];
            bool fresh = !e.blas.as || e.nv != p.nv || e.nt != nt || e.mesh != p.in.mesh;
            if (fresh) {
                if (e.blas.as) rt_as_defer(e.blas);
                buf_defer(e.vb);
                e = RtDyn();
                if (!buf_make(e.vb, (VkDeviceSize)p.nv * 12, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                                                   VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, 0)) {
                    rt_dyn.erase(key);
                    continue;
                }
                e.nv = p.nv; e.nt = nt; e.mesh = p.in.mesh;
            }
            e.last = fr;
            Job jb = { &e, &mb, i, !fresh && (e.nbuilt % RT_DYN_REBUILD) != 0, false, { 0.0f, 0.0f, 0.0f } };
            {
                /* the part's actual box centre (rt4's step is taken from it) */
                const float *a = &rt_dynpos[p.off];
                float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
                for (uint32_t v = 0; v < p.nv; v++)
                    for (int c = 0; c < 3; c++) { lo[c] = a[3 * v + c] < lo[c] ? a[3 * v + c] : lo[c]; hi[c] = a[3 * v + c] > hi[c] ? a[3 * v + c] : hi[c]; }
                for (int c = 0; c < 3; c++) jb.ac[c] = 0.5f * (lo[c] + hi[c]);
            }
            if (!kbase && e.prefr && e.prefr + 1 == fr && e.pre.size() == (size_t)p.nv * 3) {
                /* (rtnext) the last frame's TLAS pose (pre-posed) against the pose that frame's draws had */
                const float *a = &rt_dynpos[p.off];
                double s = 0.0;
                for (uint32_t v = 0; v < p.nv; v++) {
                    double q = 0.0;
                    for (int c = 0; c < 3; c++) { const double dd = (double)a[3 * v + c] - e.pre[3 * v + c]; q += dd * dd; }
                    s += sqrt(q);
                }
                rt_pre_err += s;
                rst_pre[4] += p.nv;
            }
            if (!kbase) {
                /* (rt7) per-vertex pose extrapolation (game frames only: a present's TLAS is posed at its time) */
                if (rt_xvert < 0) { const char *ev = getenv("RG_RT_XVERT"); rt_xvert = ev && *ev ? atoi(ev) : 1; }
                static int xi = -1;
                if (xi < 0) { const char *ev = getenv("RG_RT_EXTRAP"); xi = ev && *ev ? atoi(ev) : 1; if (xi > 1) rt_xmax = (float)xi; }
                float *a = &rt_dynpos[p.off];
                const size_t n3 = (size_t)p.nv * 3;
                const bool have = e.pp.size() == n3 && e.vfr + 1 == fr;
                float d2 = 0.0f;
                for (int c = 0; c < 3; c++) { const float dl = jb.ac[c] - e.pc[c]; d2 += dl * dl; }
                const bool near_ = have && e.pfr + 1 == fr && d2 <= rt_xmax * rt_xmax;
                if (near_) {
                    /* the error of each way of predicting this frame's vertices from the last one */
                    double s0 = 0.0, s1 = 0.0, s2 = 0.0;
                    for (uint32_t v = 0; v < p.nv; v++) {
                        double q0 = 0.0, q1 = 0.0, q2 = 0.0;
                        for (int c = 0; c < 3; c++) {
                            const double d = (double)a[3 * v + c] - e.pp[3 * v + c];
                            q0 += d * d; q1 += (d - e.pd[c]) * (d - e.pd[c]); q2 += (d - e.ps[3 * v + c]) * (d - e.ps[3 * v + c]);
                        }
                        s0 += sqrt(q0); s1 += sqrt(q1); s2 += sqrt(q2);
                    }
                    rst.xv_err0 += s0; rst.xv_err1 += s1; rst.xv_err2 += s2; rst.xv_n += p.nv;
                }
                const bool vx = rt_xvert > 0 && xi != 0 && near_;
                if (e.ps.size() != n3) e.ps.assign(n3, 0.0f);
                if (e.pp.size() != n3) e.pp.assign(n3, 0.0f);
                const float xm2 = rt_xmax * rt_xmax;
                for (uint32_t v = 0; v < p.nv; v++) {
                    float st[3], l2 = 0.0f;
                    for (int c = 0; c < 3; c++) { st[c] = have ? a[3 * v + c] - e.pp[3 * v + c] : 0.0f; l2 += st[c] * st[c]; }
                    const float k = l2 > xm2 ? rt_xmax / sqrtf(l2) : 1.0f;
                    for (int c = 0; c < 3; c++) {
                        e.pp[3 * v + c] = a[3 * v + c];
                        e.ps[3 * v + c] = near_ && xi != 0 ? st[c] * k : 0.0f;   /* (kept for the error census also when not applied) */
                        if (vx) a[3 * v + c] += st[c] * k;
                    }
                }
                e.vfr = fr;
                if (vx) {
                    memcpy(ra.p + doff[i], a, n3 * 4);
                    jb.vx = true;
                    rst.xv_parts++;
                }
                /* (rtnext) this frame's own pose, when its records were pre-posed: the nearest unused one of the same mesh */
                if (rt_pre_frame && rt_pre_frame != rt_cur && !rt_pre.empty()) {
                    int best = -1;
                    float bd = rt_xmax * rt_xmax;
                    for (size_t k = 0; k < rt_pre.size(); k++) {
                        const RtPre &q = rt_pre[k];
                        if (q.used || q.mesh != p.in.mesh || q.nv != p.nv) continue;
                        float d2 = 0.0f;
                        for (int c = 0; c < 3; c++) { const float dl = q.c[c] - jb.ac[c]; d2 += dl * dl; }
                        if (d2 <= bd) { bd = d2; best = (int)k; }
                    }
                    if (best >= 0) {
                        rt_pre[best].used = true;
                        memcpy(a, &rt_prepos[rt_pre[best].off], n3 * 4);
                        memcpy(ra.p + doff[i], a, n3 * 4);
                        jb.vx = true;   /* (no box step either) */
                        e.pre.assign(a, a + n3);
                        e.prefr = fr;
                        rst_pre[2]++;
                    } else {
                        rst_pre[3]++;
                    }
                }
            }
            VkBufferCopy c = { ra.off + doff[i], 0, (VkDeviceSize)p.nv * 12 };
            vkCmdCopyBuffer(cb(), ra.b, e.vb.b, 1, &c);
            jobs.push_back(jb);
        }
        if (jobs.empty()) return false;
        rt_barrier();   /* the positions are in place */
        for (Job &j : jobs) {
            RtDyn &e = *j.e;
            VkAccelerationStructureGeometryKHR g = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
            g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
            g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
            VkAccelerationStructureGeometryTrianglesDataKHR &t = g.geometry.triangles;
            t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
            t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
            t.vertexData.deviceAddress = rt_addr(e.vb.b);
            t.vertexStride = 12;
            t.maxVertex = e.nv - 1;
            t.indexType = VK_INDEX_TYPE_UINT32;
            t.indexData.deviceAddress = rt_addr(j.mb->ib.b);
            VkAccelerationStructureBuildGeometryInfoKHR bi = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };
            bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
            bi.mode = j.upd ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
            bi.geometryCount = 1;
            bi.pGeometries = &g;
            VkAccelerationStructureBuildSizesInfoKHR sz = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
            { NR_FPU_KEEP("vkGetAccelerationStructureBuildSizesKHR"); vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &e.nt, &sz); }   /* (gfxperf8) */
            if (!e.blas.as && !rt_as_make(e.blas, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sz.accelerationStructureSize)) continue;
            VkDeviceAddress sa;
            if (!rt_scratch_get(j.upd ? sz.updateScratchSize : sz.buildScratchSize, sa)) continue;
            if (j.upd) bi.srcAccelerationStructure = e.blas.as;
            bi.dstAccelerationStructure = e.blas.as;
            bi.scratchData.deviceAddress = sa;
            VkAccelerationStructureBuildRangeInfoKHR r = {};
            r.primitiveCount = e.nt;
            const VkAccelerationStructureBuildRangeInfoKHR *pr = &r;
            vkCmdBuildAccelerationStructuresKHR(cb(), 1, &bi, &pr);
            e.nbuilt++;
            if (j.upd) rst.dyn_refit++;
            else rst.dyn_build++;
            const RtInst &in = rt_dynp[j.i].in;
            uint32_t m[RT_ROW_U] = {};
            bool cut = false;
            if (!rt_mat(in, *j.mb, fr, m, cut)) continue;
            m[14] = in.mesh;
            VkAccelerationStructureInstanceKHR x;
            memset(&x, 0, sizeof x);
            memcpy(x.transform.matrix, in.m, sizeof in.m);
            /* the part's bounding box (for the characters' spheres, rt_csph) */
            const RtDynPend &pp = rt_dynp[j.i];
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
            for (uint32_t v = 0; v < pp.nv; v++)
                for (int c = 0; c < 3; c++) {
                    const float f = rt_dynpos[pp.off + 3 * v + c];
                    lo[c] = f < lo[c] ? f : lo[c];
                    hi[c] = f > hi[c] ? f : hi[c];
                }
            {
                /* (rt4) extrapolated by the part's last step: game frames only (kbase 0); an
                 * interpolated present's TLAS (RT2d) is posed at its own time already */
                static int xi = -1;
                if (xi < 0) { const char *ev = getenv("RG_RT_EXTRAP"); xi = ev && *ev ? atoi(ev) : 1; if (xi > 1) rt_xmax = (float)xi; }
                float c[3], dl[3] = { 0.0f, 0.0f, 0.0f }, d2 = 0.0f;
                /* ((rt7) the actual centre: with per-vertex extrapolation lo / hi are the moved-on pose's) */
                for (int k = 0; k < 3; k++) { c[k] = j.ac[k]; dl[k] = c[k] - e.pc[k]; d2 += dl[k] * dl[k]; }
                const bool ok = xi != 0 && !kbase && e.pfr && e.pfr + 1 == fr && d2 <= rt_xmax * rt_xmax && d2 > 1e-8f;
                if (!kbase && e.pfr && e.pfr + 1 == fr && d2 <= rt_xmax * rt_xmax) {
                    /* (the error a shadow had: this frame's centre against last frame's TLAS
                     * position, without and with the step the last frame extrapolated) */
                    double e0 = 0.0, e1 = 0.0;
                    for (int k = 0; k < 3; k++) { e0 += (double)dl[k] * dl[k]; e1 += (double)(dl[k] - e.pd[k]) * (dl[k] - e.pd[k]); }
                    rst.x_err0 += sqrt(e0); rst.x_err1 += sqrt(e1); rst.x_n++;
                }
                if (!kbase) { memcpy(e.pc, c, sizeof c); e.pfr = fr; for (int k = 0; k < 3; k++) e.pd[k] = ok ? dl[k] : 0.0f; }
                if (ok && !j.vx) {
                    for (int k = 0; k < 3; k++) { x.transform.matrix[k][3] += dl[k]; lo[k] += dl[k]; hi[k] += dl[k]; }
                    rst.dyn_extrap++;
                }
            }
            x.mask = cut ? 0x08 : 0x04;
            x.instanceCustomIndex = (uint32_t)ins.size() & 0xFFFFFFu;
            x.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR |
                      (cut ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR);
            x.accelerationStructureReference = e.blas.addr;
            if (rt_gi) m[7] |= 1u << 27;   /* (rtgi2) a posed part: nr_draw.hlsl nr_rt_gi_ray's hit faces the ray (its row's positions are not posed) */
            ins.push_back(x);
            mats.insert(mats.end(), m, m + RT_ROW_U);
            rst.dyn_inst++;
            rt_sph_add(lo, hi);
        }
        return true;
    }
    /* the characters' bounding spheres (at most RT_SPH; parts merged into the nearest sphere when
     * full): the filter's characters-only ray is traced only when it passes one (nr_draw.hlsl) */
    enum { RT_SPH = 8 };
    float rt_sph[RT_SPH][4] = {}, rt_csph[RT_SPH][4] = {}, rt_pcsph[RT_SPH][4] = {};
    int rt_nsph = 0;
    void rt_sph_add(const float lo[3], const float hi[3])
    {
        float c[3], r = 0.0f;
        for (int k = 0; k < 3; k++) { c[k] = 0.5f * (lo[k] + hi[k]); r += 0.25f * (hi[k] - lo[k]) * (hi[k] - lo[k]); }
        r = sqrtf(r);
        if (!(r < 1e6f)) return;
        int best = -1;
        float bd = 1e30f;
        for (int i = 0; i < rt_nsph; i++) {
            float d = sqrtf((rt_sph[i][0] - c[0]) * (rt_sph[i][0] - c[0]) + (rt_sph[i][1] - c[1]) * (rt_sph[i][1] - c[1]) +
                            (rt_sph[i][2] - c[2]) * (rt_sph[i][2] - c[2]));
            if (d + r <= rt_sph[i][3]) return;   /* (inside one already) */
            if (d < bd) { bd = d; best = i; }
        }
        if (rt_nsph < RT_SPH && (best < 0 || bd > rt_sph[best][3] + r)) {
            memcpy(rt_sph[rt_nsph], c, 12);
            rt_sph[rt_nsph++][3] = r;
            return;
        }
        if (best < 0) return;
        /* grow sphere best to hold this one */
        float *S = rt_sph[best];
        const float nr = 0.5f * (bd + r + S[3]);
        if (bd > 1e-6f) {
            const float t = (nr - S[3]) / bd;
            for (int k = 0; k < 3; k++) S[k] += (c[k] - S[k]) * t;
        }
        S[3] = nr > S[3] ? nr : S[3];
    }
    /* the characters' own TLAS (their instances of ins, masks 4 / 8; rows of the same material
     * table): the characters-only ray of the penumbra filter traverses a few instances instead of
     * the whole map's (nr_draw.hlsl g_tlasc) */
    RtAS rt_ctlas, rt_pctlas;
    Buf rt_cibuf, rt_pcibuf, rt_cdummy;
    uint32_t rt_ccap = 0, rt_pccap = 0;
    /* (rtperf, $RG_RT_TLAS1=1) the frame's two TLAS (characters-only, then all) in one build call: their instance / row copies,
     * one barrier, one vkCmdBuildAccelerationStructuresKHR with both, one barrier (rt_top_build records into rt_job; rt_top_flush
     * builds); the same inputs and order as two rt_top_build calls, two full barriers fewer per frame.  0 = two builds (default) */
    struct RtTopJob { VkAccelerationStructureGeometryKHR g; VkAccelerationStructureBuildGeometryInfoKHR bi; VkDeviceSize scratch; uint32_t n; bool ok, used; };
    RtTopJob *rt_job = NULL;
    int rt_tlas1 = -1;
    uint64_t rt_tlas1_n = 0;
    bool rt_top_flush(RtTopJob *j, int nj)
    {
        VkDeviceSize al = rt_scratch_align ? rt_scratch_align : 256, tot = 0;
        for (int k = 0; k < nj; k++) if (j[k].used && j[k].ok) tot += (j[k].scratch + al - 1) / al * al;
        VkDeviceAddress sa = 0;
        bool sok = tot && rt_scratch_get(tot, sa);
        rt_barrier();   /* the copies before the builds read them */
        VkAccelerationStructureBuildGeometryInfoKHR bi[2];
        VkAccelerationStructureBuildRangeInfoKHR r[2] = {};
        const VkAccelerationStructureBuildRangeInfoKHR *pr[2] = { &r[0], &r[1] };
        int nb = 0;
        for (int k = 0; k < nj; k++) {
            if (!j[k].used || !j[k].ok) continue;
            if (!sok) { j[k].ok = false; continue; }
            bi[nb] = j[k].bi;
            bi[nb].pGeometries = &j[k].g;
            bi[nb].scratchData.deviceAddress = sa;
            sa += (j[k].scratch + al - 1) / al * al;
            r[nb].primitiveCount = j[k].n;
            nb++;
        }
        if (nb) vkCmdBuildAccelerationStructuresKHR(cb(), (uint32_t)nb, bi, pr);
        rt_barrier();
        rt_tlas1_n++;
        return sok;
    }
    void rt_ctop(RtAS &tl, Buf &ib, uint32_t &cap, const std::vector<VkAccelerationStructureInstanceKHR> &ins)
    {
        std::vector<VkAccelerationStructureInstanceKHR> c;
        for (const auto &x : ins)
            if (x.mask & 12u) c.push_back(x);
        VkDeviceAddress da = 0;
        if (!rt_top_build(tl, ib, rt_cdummy, da, cap, c, std::vector<uint32_t>())) rt_as_free(tl);
    }
    /* a TLAS from instances + their material rows (the buffers grow by powers of two, kept) */
    bool rt_top_build(RtAS &tl, Buf &ib, Buf &mbf, VkDeviceAddress &maddr, uint32_t &cap_,
                      const std::vector<VkAccelerationStructureInstanceKHR> &ins, const std::vector<uint32_t> &mats, uint32_t *nrows = NULL)
    {
        uint32_t n = (uint32_t)ins.size();
        bool ok = true;
        if (!tl.as || n > cap_) {
            uint32_t cap = 1024;
            while (cap < n) cap *= 2;
            if (tl.as) rt_as_defer(tl);
            buf_defer(ib);
            buf_defer(mbf);
            ok = buf_make(ib, (VkDeviceSize)cap * sizeof(VkAccelerationStructureInstanceKHR),
                          VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                              VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, 0) &&
                 buf_make(mbf, (VkDeviceSize)cap * RT_ROW_U * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                                               VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, 0);
            maddr = ok ? rt_addr(mbf.b) : 0;
            cap_ = ok ? cap : 0;
        }
        VkAccelerationStructureGeometryKHR g = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
        g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        g.geometry.instances.data.deviceAddress = ok ? rt_addr(ib.b) : 0;
        VkAccelerationStructureBuildGeometryInfoKHR bi = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };
        bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bi.geometryCount = 1;
        bi.pGeometries = &g;
        VkAccelerationStructureBuildSizesInfoKHR sz = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
        if (ok) { NR_FPU_KEEP("vkGetAccelerationStructureBuildSizesKHR"); vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &cap_, &sz); }   /* (gfxperf8) */
        if (ok && !tl.as) ok = rt_as_make(tl, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, sz.accelerationStructureSize);
        VkDeviceAddress sa = 0;
        RtTopJob *job = rt_job;   /* (rtperf: $RG_RT_TLAS1, the build left to rt_top_flush) */
        if (job) rt_job = NULL;
        if (ok && !job) ok = rt_scratch_get(sz.buildScratchSize, sa);
        if (ok && n) {
            RA ra = ring_put(ins.data(), (VkDeviceSize)n * sizeof ins[0], 16);
            /* the rows (64 bytes each), then their bounds (16 bytes each, nr_draw.hlsl nr_rt_tri) */
            RA rm = ra;
            if (ra.p && !mats.empty() && mats.size() == (size_t)n * RT_ROW_U) {
                rm = ring_alloc((VkDeviceSize)n * RT_ROW_U * 4, 16);
                for (uint32_t i = 0; rm.p && i < n; i++) {
                    memcpy(rm.p + (size_t)i * 64, &mats[(size_t)i * RT_ROW_U], 64);
                    memcpy(rm.p + (size_t)n * 64 + (size_t)i * 16, &mats[(size_t)i * RT_ROW_U + 16], 16);
                }
            } else if (!mats.empty()) {
                rm = RA();
            }
            if (!ra.p || !rm.p) ok = false;
            else {
                VkBufferCopy c = { ra.off, 0, (VkDeviceSize)n * sizeof ins[0] };
                vkCmdCopyBuffer(cb(), ra.b, ib.b, 1, &c);
                VkBufferCopy c2 = { rm.off, 0, (VkDeviceSize)n * RT_ROW_U * 4 };
                if (!mats.empty()) vkCmdCopyBuffer(cb(), rm.b, mbf.b, 1, &c2);   /* (none: the rows are another TLAS's) */
                if (!job) rt_barrier();
            }
        }
        if (job) {
            bi.dstAccelerationStructure = tl.as;
            job->g = g;
            job->bi = bi;
            job->scratch = sz.buildScratchSize;
            job->n = n;
            job->ok = ok;
            job->used = true;
        } else if (ok) {
            bi.dstAccelerationStructure = tl.as;
            bi.scratchData.deviceAddress = sa;
            VkAccelerationStructureBuildRangeInfoKHR r = {};
            r.primitiveCount = n;
            const VkAccelerationStructureBuildRangeInfoKHR *pr = &r;
            vkCmdBuildAccelerationStructuresKHR(cb(), 1, &bi, &pr);
            rt_barrier();
        }
        if (nrows) *nrows = ok ? n : 0;
        return ok;
    }
    /* once per game frame: BLAS for new casters, the sticky set, then the TLAS + material table */
    void rt_frame()
    {
        auto t0 = std::chrono::steady_clock::now();
        rst.frames++;
        const uint64_t fr = rst.frames;
        pre_op();
        uint64_t pq0 = prof ? pts() : ~0ull;
        rt_barrier();   /* the previous frame's ray queries and builds are done with the TLAS and scratch */
        rt_scr_off = 0;
        /* RT2a: the sticky set (the frame's casters update it; the ones it keeps join them) */
        std::vector<const RtInst *> all;
        all.reserve(rt_inst.size() + rt_stick.size());
        for (const RtInst &r : rt_inst) all.push_back(&r);
        if (rt_stick_max > 0) {
            size_t known = 0;
            for (uint64_t k : rt_keys) known += rt_stick.count(k);
            if ((rt_inst.size() >= 16 && known * 10 < rt_inst.size()) || rt_stick.size() > 65536) {
                if (!rt_stick.empty()) rst.stick_clear++;
                rt_stick.clear();
            }
            for (size_t i = 0; i < rt_inst.size(); i++) {
                if (rt_inst[i].pad != 0.0f) continue;   /* (character parts move: never sticky) */
                RtStick &st = rt_stick[rt_keys[i]];
                if (!st.nseen) st.in = rt_inst[i];
                st.nseen++;
                st.last = fr;
            }
            for (auto it = rt_stick.begin(); it != rt_stick.end();) {
                if (it->second.last == fr) { ++it; continue; }
                if (fr - it->second.last > (uint64_t)rt_stick_max || !nr_mesh.count(it->second.in.mesh)) { it = rt_stick.erase(it); continue; }
                if (it->second.nseen >= 2) { all.push_back(&it->second.in); rst.stick_inst++; }
                ++it;
            }
        }
        /* enclosure: the counts of frame fr - 8 (when its submission completed) */
        if (rt_encl_on) {
            if (!rt_stat.b) {
                if (!buf_make(rt_stat, RT_STAT_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                                               VK_BUFFER_USAGE_TRANSFER_DST_BIT, 0) ||
                    !buf_make(rt_statrb, RT_STAT_BYTES, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2) || !rt_statrb.map) {
                    buf_free(rt_stat); buf_free(rt_statrb);
                    rt_encl_on = 0;
                } else {
                    vkCmdFillBuffer(cb(), rt_stat.b, 0, RT_STAT_BYTES, 0);
                    rt_barrier();   /* (before the slot copy / fill below: sync validation, rt3) */
                }
            }
            if (rt_stat.b) {
                /* the previous frame's slot to the read-back buffer, this frame's slot cleared */
                const VkDeviceSize pv = 8 * ((fr + RT_STAT_SLOTS - 1) % RT_STAT_SLOTS), cu = 8 * (fr % RT_STAT_SLOTS);
                VkBufferCopy c = { pv, pv, 8 };
                vkCmdCopyBuffer(cb(), rt_stat.b, rt_statrb.b, 1, &c);
                rt_stat_serial[pv / 8] = subs[ci].serial;
                {
                    /* (rtalpha) the guard's counters (monotonic: every frame's copy; read when the newest has landed, and at exit) */
                    VkBufferCopy cb_ = { RT_STAT_BAD, RT_STAT_BAD, 32 };
                    vkCmdCopyBuffer(cb(), rt_stat.b, rt_statrb.b, 1, &cb_);
                    if (!rt_bad_serial) rt_bad_serial = subs[ci].serial;
                }
                vkCmdFillBuffer(cb(), rt_stat.b, cu, 8, 0);
                rt_barrier();
            }
            if (rt_statrb.map && rt_bad_serial && rt_serial_done(rt_bad_serial)) {
                buf_inval(rt_statrb);
                uint32_t b[8];
                memcpy(b, rt_statrb.map + RT_STAT_BAD, 32);
                rt_bad_serial = 0;
                if (b[0] + b[1] + b[2] > rt_bad[0] + rt_bad[1] + rt_bad[2])
                    fprintf(stderr, "rg rt bounds: frame %u: bad lookups row %u triangle %u vertex %u (last: row %u, triangle / index %u, bound %u, rows %u)\n",
                            rt_cur, b[0], b[1], b[2], b[3], b[4], b[5], b[6]);
                memcpy(rt_bad, b, sizeof b);
                rt_bad_reads++;
            }
            const int k = (int)((fr + RT_STAT_SLOTS - 8) % RT_STAT_SLOTS);
            if (rt_statrb.map && fr > 8 && rt_stat_serial[k] && rt_serial_done(rt_stat_serial[k])) {
                buf_inval(rt_statrb);
                uint32_t c[2];
                memcpy(c, rt_statrb.map + 8 * k, 8);
                rt_stat_serial[k] = 0;
                if (c[0] >= 2000u) {
                    float r = (float)c[1] / (float)c[0];
                    rt_encl = rt_encl_n ? 0.85f * rt_encl + 0.15f * r : r;
                    rt_encl_sum += r;
                    rt_encl_n++;
                    float tgt = rt_encl <= rt_elo ? 1.0f : rt_encl >= rt_ehi ? 0.0f : (rt_ehi - rt_encl) / (rt_ehi - rt_elo);
                    rt_kstr += (tgt - rt_kstr) * 0.1f;
                    if (rt_statlog < 0) { const char *e = getenv("RG_RT_STATLOG"); rt_statlog = e && e[0] == '1'; }
                    if (rt_statlog) fprintf(stderr, "rg rt stat: frame %u tested %u shadowed %u share %.3f mean %.3f strength %.2f\n", rt_cur, c[0], c[1], r, rt_encl, rt_kstr);
                }
            }
        }
        /* alpha copies whose read-back landed: the smallest texel alpha */
        for (auto &e : rt_alpha) {
            RtAlpha &a = e.second;
            if (a.amin >= 0 || !a.rb.b || !rt_serial_done(a.serial)) continue;
            buf_inval(a.rb);
            int m = 255;
            const uint8_t *px = a.rb.map;
            for (size_t i = 0, n = (size_t)a.w * a.h; px && i < n && m; i++) m = px[4 * i + 3] < m ? px[4 * i + 3] : m;
            a.amin = m;
            buf_defer(a.rb);
        }
        std::vector<VkAccelerationStructureInstanceKHR> ins;
        std::vector<uint32_t> mats;
        ins.reserve(all.size());
        mats.reserve(all.size() * RT_ROW_U);
        bool built = false;
        for (const RtInst *rp : all) {
            const RtInst &r = *rp;
            auto it = nr_mesh.find(r.mesh);
            if (it == nr_mesh.end()) continue;
            NrMeshBuf &mb = it->second;
            if (mb.blas_state == 0) { const uint64_t bq = prof ? pts() : ~0ull; rt_blas(mb); built = true; if (prof) pev_add(PC_RTB, bq, 1.0); }
            if (mb.blas_state != 1) continue;
            uint32_t m[RT_ROW_U] = {};
            bool cut = false;
            if (!rt_mat(r, mb, fr, m, cut)) continue;
            m[14] = r.mesh;
            VkAccelerationStructureInstanceKHR x;
            memset(&x, 0, sizeof x);
            memcpy(x.transform.matrix, r.m, sizeof r.m);
            x.mask = (cut ? 0x02 : 0x01) << (r.pad != 0.0f ? 2 : 0);   /* (nr_rt_ray: opaque casters, then the cut-out cards; characters 4 / 8) */
            x.instanceCustomIndex = (uint32_t)ins.size() & 0xFFFFFFu;
            x.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR |
                      (cut ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR);
            x.accelerationStructureReference = mb.blas.addr;
            ins.push_back(x);
            mats.insert(mats.end(), m, m + RT_ROW_U);
        }
        /* RT2c: the posed characters (rt_dynp): positions uploaded, BLAS built or refitted */
        rt_nsph = 0;
        if (!rt_dynp.empty()) { const uint64_t dq = prof ? pts() : ~0ull; built |= rt_dyn_frame(fr, ins, mats); if (prof) pev_add(PC_RTD, dq, 1.0); }
        rt_last_chr = rt_nsph;
        memset(rt_csph, 0, sizeof rt_csph);
        memcpy(rt_csph, rt_sph, sizeof rt_sph[0] * (size_t)rt_nsph);
        for (auto it = rt_dyn.begin(); it != rt_dyn.end();) {
            if (fr - it->second.last > (uint64_t)RT_DYN_AGE || !nr_mesh.count(it->second.mesh)) {
                if (it->second.blas.as) rt_as_defer(it->second.blas);
                buf_defer(it->second.vb);
                it = rt_dyn.erase(it);
            } else {
                ++it;
            }
        }
        rt_dynp.clear();
        rt_dynpos.clear();
        rt_inst.clear();
        rt_keys.clear();
        rt_seen.clear();
        /* alpha copies no instance names any more */
        for (auto it = rt_alpha.begin(); it != rt_alpha.end();) {
            if (it->second.ref != fr) { buf_defer(it->second.b); buf_defer(it->second.rb); it = rt_alpha.erase(it); }
            else ++it;
        }
        if (built) { rt_barrier(); rt_scr_off = 0; }
        uint32_t n = (uint32_t)ins.size();
        const uint64_t tq = prof ? pts() : ~0ull;   /* (rtperf) */
        if (rt_tlas1 < 0) { const char *e = getenv("RG_RT_TLAS1"); rt_tlas1 = e && *e ? atoi(e) != 0 : 0; }   /* (rtperf) */
        RtTopJob tj[2] = {};
        if (rt_tlas1) rt_job = &tj[0];
        rt_ctop(rt_ctlas, rt_cibuf, rt_ccap, ins);
        if (rt_tlas1) rt_job = &tj[1];
        bool tok = rt_top_build(rt_tlas, rt_ibuf, rt_mbuf, rt_mbuf_addr, rt_tlas_cap, ins, mats, &rt_mbuf_rows);
        rt_job = NULL;
        if (rt_tlas1) { if (!rt_top_flush(tj, 2) || !tj[1].ok) tok = false; if (!tj[0].ok) rt_as_free(rt_ctlas); }
        if (tok) {
            rt_tlas_stale = false;
            rst.tlas++;
            rst.inst += n;
            if (n > rst.inst_max) rst.inst_max = n;
        } else {
            rt_tlas_stale = true;   /* receivers draw without ray tracing until a build succeeds */
        }
        if (prof) pev_add(PC_RTT, tq, (double)n);
        if (prof) pev_add(PC_RT, pq0, (double)n);
        post_op();
        rst.ms_cpu += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    /* RT2d (docs/RAYTRACING.md "Interpolated presents"): an interpolated present's own TLAS.  The
     * recorder (nr_iprec.cpp replay) hands the present's mesh draws at its interpolated rows to
     * rt_pass_cast before drawing them (phase 0 .. 1): they are classified as casters into a
     * collection of their own, then the TLAS of those plus the sticky set (phase 1) is what the
     * present's receivers trace (characters too, at the present's pose); phase 2 ends the present.
     * $RG_RT_PASS=0: off (presents trace the newest game frame's TLAS, as RT2) */
    RtAS rt_ptlas;
    Buf rt_pibuf, rt_pmbuf;
    VkDeviceAddress rt_pmbuf_addr = 0;
    uint32_t rt_ptlas_cap = 0;
    bool rt_prepass = false, rt_pass_on = false;
    int rt_pass_cfg = -1;
    uint64_t rt_npass = 0, rt_npass_fail = 0;
    /* (rt4) the game's plane shadows give way to ours (gpu_nr_rt_chars_shadow): ray tracing on,
     * characters cast (the last game frame's TLAS had some), a sun bright enough to shadow, a
     * TLAS, and not an interior / covered place (the enclosure fade at half strength or more) */
    int rt_last_chr = 0;
    uint64_t rt_chrin_n = 0;   /* (rt14q) receiver draws whose characters-only shadow kept its own multiplier (drop mode indoors) */
    int rt_chars_shadow() override
    {
        /* (rtnext) bit 1: ray tracing on with a TLAS (graphics.rt_char_shadows = drop, nr_dev.cpp) */
        return (rt_on && rt_chars && rt_sun_ok && !rt_tlas_stale && rt_last_chr > 0 && (!rt_encl_on || rt_kstr >= 0.5f) ? 1 : 0) |
               (rt_on && rt_tlas.as && !rt_tlas_stale ? 2 : 0);
    }
    bool rt_pass(int phase) override
    {
        if (!rt_on) return false;
        if (rt_pass_cfg < 0) { const char *e = getenv("RG_RT_PASS"); rt_pass_cfg = !(e && e[0] == '0'); }
        if (phase == 0) {
            rt_pass_on = false;
            if (!rt_pass_cfg || !rt_tlas.as || rt_tlas_stale) return false;
            std::swap(rt_inst, rt_pinst); std::swap(rt_keys, rt_pkeys); std::swap(rt_seen, rt_pseen);
            std::swap(rt_dynp, rt_pdynp); std::swap(rt_dynpos, rt_pdynpos);
            rt_inst.clear(); rt_keys.clear(); rt_seen.clear(); rt_dynp.clear(); rt_dynpos.clear();
            rt_prepass = true;
            rt_pass_new();
            return true;
        }
        if (phase == 1) {
            if (!rt_prepass) return false;
            rt_prepass = false;
            auto t0 = std::chrono::steady_clock::now();
            const uint64_t fr = rst.frames;
            pre_op();
            uint64_t pq0 = prof ? pts() : ~0ull;
            rt_barrier();   /* the previous present's ray queries are done with the TLAS */
            rt_scr_off = 0;
            std::vector<VkAccelerationStructureInstanceKHR> ins;
            std::vector<uint32_t> mats;
            bool built = false;
            auto add = [&](const RtInst &r) {
                auto it = nr_mesh.find(r.mesh);
                if (it == nr_mesh.end()) return;
                NrMeshBuf &mb = it->second;
                if (mb.blas_state == 0) { const uint64_t bq = prof ? pts() : ~0ull; rt_blas(mb); built = true; if (prof) pev_add(PC_RTB, bq, 1.0); }
                if (mb.blas_state != 1) return;
                uint32_t m[RT_ROW_U] = {};
                bool cut = false;
                if (!rt_mat(r, mb, fr, m, cut)) return;
                m[14] = r.mesh;
                VkAccelerationStructureInstanceKHR x;
                memset(&x, 0, sizeof x);
                memcpy(x.transform.matrix, r.m, sizeof r.m);
                x.mask = (cut ? 0x02 : 0x01) << (r.pad != 0.0f ? 2 : 0);
                x.instanceCustomIndex = (uint32_t)ins.size() & 0xFFFFFFu;
                x.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR |
                          (cut ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR);
                x.accelerationStructureReference = mb.blas.addr;
                ins.push_back(x);
                mats.insert(mats.end(), m, m + RT_ROW_U);
            };
            for (const RtInst &r : rt_inst) add(r);
            for (auto &kv : rt_stick)
                if (kv.second.nseen >= 2 && !rt_seen.count(kv.first)) add(kv.second.in);
            rt_nsph = 0;
            if (!rt_dynp.empty()) { const uint64_t dq = prof ? pts() : ~0ull; built |= rt_dyn_frame(fr, ins, mats, 1ull << 62); if (prof) pev_add(PC_RTD, dq, 1.0); }
            memset(rt_pcsph, 0, sizeof rt_pcsph);
            memcpy(rt_pcsph, rt_sph, sizeof rt_sph[0] * (size_t)rt_nsph);
            if (built) { rt_barrier(); rt_scr_off = 0; }
            const uint64_t tq = prof ? pts() : ~0ull;   /* (rtperf) */
            if (rt_tlas1 < 0) { const char *e = getenv("RG_RT_TLAS1"); rt_tlas1 = e && *e ? atoi(e) != 0 : 0; }   /* (rtperf) */
            RtTopJob tj[2] = {};
            if (rt_tlas1) rt_job = &tj[0];
            rt_ctop(rt_pctlas, rt_pcibuf, rt_pccap, ins);
            if (rt_tlas1) rt_job = &tj[1];
            rt_pass_on = rt_top_build(rt_ptlas, rt_pibuf, rt_pmbuf, rt_pmbuf_addr, rt_ptlas_cap, ins, mats, &rt_pmbuf_rows);
            rt_job = NULL;
            if (rt_tlas1) { if (!rt_top_flush(tj, 2) || !tj[1].ok) rt_pass_on = false; if (!tj[0].ok) rt_as_free(rt_pctlas); }
            if (rt_pass_on) rt_npass++;
            else rt_npass_fail++;
            std::swap(rt_inst, rt_pinst); std::swap(rt_keys, rt_pkeys); std::swap(rt_seen, rt_pseen);
            std::swap(rt_dynp, rt_pdynp); std::swap(rt_dynpos, rt_pdynpos);
            if (prof) pev_add(PC_RTT, tq, (double)ins.size());
            if (prof) pev_add(PC_RT, pq0, (double)ins.size());
            post_op();
            rst.ms_cpu += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            return rt_pass_on;
        }
        rt_pass_on = false;
        if (rt_prepass) {   /* (a pass that never built: the game frame's collection back) */
            rt_prepass = false;
            std::swap(rt_inst, rt_pinst); std::swap(rt_keys, rt_pkeys); std::swap(rt_seen, rt_pseen);
            std::swap(rt_dynp, rt_pdynp); std::swap(rt_dynpos, rt_pdynpos);
        }
        rt_pass_new();
        return true;
    }
    /* RT2d: one of the present's mesh draws (rows interpolated), before the present draws */
    void rt_pass_cast(const GpuNrDraw &g) override
    {
        if (!rt_prepass || !g.d || g.im || g.d->rt_ok != GPU_NR_RT_MAGIC) return;
        auto it = nr_mesh.find(g.d->mesh.id);
        if (it == nr_mesh.end()) return;
        NrTex *tx = NULL;
        if (g.tme && g.tex_rt < 0) tx = nr_find(g.dec_key, g.dec_rect, nr_hash(g.dec_key, g.dec_rect));
        rt_classify(g, g.d, &it->second, tx);
    }
    std::vector<RtInst> rt_pinst;
    std::vector<uint64_t> rt_pkeys;
    std::unordered_set<uint64_t> rt_pseen;
    std::vector<RtDynPend> rt_pdynp;
    std::vector<float> rt_pdynpos;
    /* RT2f, the penumbra filter (docs/RAYTRACING.md "Penumbra filter"; nr_draw.hlsl nr_rt_filter):
     * two history images (R32_UINT, a word per pixel of the largest receiver target), written by
     * one present's receivers and read by the next one's; the previous present's camera (world ->
     * GS screen, from its first receiver: the screen rows x the inverse of the object rows) and eye
     * position reproject.  $RG_RT_FILTER=0: off (RT2's dithered ray) */
    Img rt_hst[2];
    int rt_hcur = 0, rt_hw = 0, rt_hh = 0;
    bool rt_hist_ok = false;
    int rt_filt = 1, rt_fexp = 0, rt_half = 1;
    int rt_ao = 0;   /* RT2e: graphics.raytracing 3 (shadows + AO) or $RG_RT_AO=1 */
    float rt_aolen = 40.0f, rt_aostr = 0.5f, rt_aolit = 0.5f;   /* (rt4: rt_aolit, $RG_RT_AO_LIT; 1 = rt3) */
    float rt_aostr_in = 0.3f;   /* (rt5) AO strength in interiors / at night ($RG_RT_AO_IN; 0.5 = the outdoor value, rt4: mines / Dorgenark -5..-10 % mean luminance, 0.3: -2..-4 %) */
    int rt_ao_nosun = 1;        /* (rt5) receivers without a sun trace AO only ($RG_RT_AO_NOSUN=0: rt4, none) */
    bool rt_rnosun = false;     /* (rt5) the current receiver: no sun (AO only) */
    /* (rt5) RT3 reflections spike (docs/RAYTRACING.md "RT5"): graphics.raytracing 4 or $RG_RT_REFL=1[,strength[,length]] */
    /* (rtgi) RT10, one-bounce diffuse GI (nr_draw.hlsl nr_rt_gi, rows 38-39 RTGI / RTGJ): graphics.rt_gi or $RG_RT_GI */
    int rt_gi = 0, rt_giq = 2, rt_gihit = 11, rt_girays = 1, rt_gihalf = 0;   /* (rtgi2) hit 11: cut-out cards solid + peeled (rtgi 7) */
    float rt_gistr = 0.6f, rt_gilen = 600.0f, rt_gik = 64.0f, rt_girad = -1.0f, rt_gihlen = 32.0f;
    uint64_t rt_gi_recv = 0;
    /* (rtnext) half-resolution GI (docs/RAYTRACING.md "RT12"; nr_draw.hlsl nr_rt_gi_hrs / CS_rtgi): the receivers' requests
     * (4 words per 2 x 2 cell) and the pass's samples (3 words per cell), the rows of one map receiver of the present
     * (rt_gi_hr_take: one with a sun and emissive lights first), passes run / presents with requests but no pass */
    int rt_gihr = 0;   /* (rtnext, paused: off by default until gated; $RG_RT_GI_HR=1 half resolution) */
    Img rt_gireq, rt_gismp;
    bool rt_gihr_ok = false, rt_gic_ok = false;
    int rt_gic_score = -1;
    float rt_gic[43][4];
    uint64_t rt_gihr_n = 0, rt_gihr_skip = 0;
    bool rt_gihr_on() const { return rt_gi && rt_gihr > 0 && rt_gihr_ok && !rt_dbg; }
    void rt_gihr_need()
    {
        if (!rt_gi || rt_gihr <= 0 || !rt_hist_ok) return;
        const int wp = rt_hw / rt_hwords(), cw = (wp + 1) / 2, ch = (rt_hh + 1) / 2;
        if (rt_gihr_ok && rt_gireq.w >= cw * 4 && rt_gireq.h >= ch) return;
        img_defer(rt_gireq);
        img_defer(rt_gismp);
        rt_gihr_ok = img_make(rt_gireq, cw * 4, ch, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false) &&
                     img_make(rt_gismp, cw * 3, ch, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false);
        if (!rt_gihr_ok) { img_free(rt_gireq); img_free(rt_gismp); rt_gihr = 0; return; }
        rt_gic_ok = false;
        pre_op();
        VkClearColorValue z = {};
        VkImageSubresourceRange rr = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cb(), rt_gireq.i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
        vkCmdClearColorImage(cb(), rt_gismp.i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
        rt_barrier();
        post_op();
    }
    /* a map receiver's rows for the pass (the receivers with a sun and the emissive lights preferred) */
    void rt_gi_hr_take(const float (*o)[4])
    {
        if (!(o[38][0] > 0.0f) || rt_rchr) return;
        const int sc = (o[4][0] * o[4][0] + o[4][1] * o[4][1] + o[4][2] * o[4][2] > 0.5f ? 2 : 0) + (o[29][2] > 0.5f ? 1 : 0);
        if (rt_gic_ok && sc < rt_gic_score) return;
        memcpy(rt_gic, o, sizeof rt_gic);   /* (43 = RT_CB_ROWS) */
        rt_gic_ok = true;
        rt_gic_score = sc;
    }
    /* after a present's receivers (rt_pass_new, before the history swap): trace the present's requests against the newest
     * TLAS (a game frame's: its own casters, built just before), its material table and lights patched in */
    void rt_gi_hr_pass()
    {
        if (!rt_gic_ok) return;
        rt_gic_ok = false;
        rt_gic_score = -1;
        if (!rt_gihr_ok || !rt_tlas.as || rt_tlas_stale || !sh_cs_rtgi.m) { rt_gihr_skip++; return; }
        float o[RT_CB_ROWS][4];
        memcpy(o, rt_gic, sizeof o);
        const VkDeviceAddress ma = rt_mbuf_addr;
        uint32_t lo = (uint32_t)ma, hi = (uint32_t)(ma >> 32), nr0;
        memcpy(&o[8][0], &lo, 4);
        memcpy(&o[8][1], &hi, 4);
        memcpy(&nr0, &o[10][3], 4);
        const uint32_t nr = (nr0 & 0xC0000000u) | (rt_mbuf_rows & 0x3FFFFFFFu);
        memcpy(&o[10][3], &nr, 4);
        if (o[29][2] > 0.5f) o[29][2] = (float)emi_ln;
        slots_clear();
        set_ubo(2, o, sizeof o);
        slots[B_T + 8].as = rt_tlas.as;
        slots[B_T + 9].as = rt_ctlas.as;
        if (rt_stat.b) set_buf(B_U + 6, rt_stat.b, 0, VK_WHOLE_SIZE);
        set_img(B_U + 9, rt_gireq.uv);
        set_img(B_U + 10, rt_gismp.uv);
        pre_op();
        rt_barrier();   /* the receivers' requests (and the history writes) before the pass reads them */
        post_op();
        const uint64_t gq = prof ? pts() : ~0ull;   /* (rtperf) */
        dispatch(sh_cs_rtgi, (uint32_t)(rt_gireq.w / 4 + 7) / 8, (uint32_t)(rt_gireq.h + 7) / 8, 1);
        if (prof) pev_add(PC_RTGI, gq, (double)(rt_gireq.w / 4) * rt_gireq.h);
        pre_op();
        rt_barrier();   /* the samples before the next present's receivers read them */
        post_op();
        slots_clear();
        rt_gihr_n++;
    }
    /* (rt13c) after a camera cut ($RG_RT_GI_YOUNG bit 1024, presents 0 to the history's longest length - 1 after it): four a-trous iterations (steps 1, 2, 4, 8)
     * over the present's GI history (rt_hst[rt_hcur]) before it becomes the next present's previous one, ping-ponging through
     * the other history image (the next present's receivers overwrite it); nr_draw.hlsl CS_rtgif */
    uint64_t rt_atrous_n = 0;
    /* the window: the history's longest length ($RG_RT_GI_HLEN, as RTGJ.z; nr_rt_gi's ywin), presents after the cut */
    int rt_ywin() const { return rt_gihlen < 1.0f ? 1 : rt_gihlen > 62.0f ? 62 : (int)rt_gihlen; }
    void rt_gi_atrous()
    {
        /* (rt14q) bit 8192: every present (steady play's disocclusions; the pass only changes pixels with a young history) */
        if (!rt_gi || (!((rt_giyoung & 1024) && rt_since_cut < rt_ywin()) && !(rt_giyoung & 8192)) || !rt_hist_ok || !sh_cs_rtgif.m || rt_hwords() < 4) return;
        float o[RT_CB_ROWS][4];
        memset(o, 0, sizeof o);
        o[25][2] = (float)rt_hwords();
        o[11][2] = (float)(rt_npres % 1024);
        o[42][2] = (float)rt_ywin();
        const uint32_t gx = (uint32_t)(rt_hw / rt_hwords() + 7) / 8, gy = (uint32_t)(rt_hh + 7) / 8;
        const uint64_t fq = prof ? pts() : ~0ull;   /* (rtperf) */
        for (int k = 0; k < 4; k++) {
            const int src = (k & 1) ? (rt_hcur ^ 1) : rt_hcur;
            o[42][3] = (float)(1 << k);
            slots_clear();
            set_ubo(2, o, sizeof o);
            set_img(B_U + 7, rt_hst[src ^ 1].uv);
            set_img(B_U + 8, rt_hst[src].uv);
            pre_op();
            rt_barrier();
            post_op();
            dispatch(sh_cs_rtgif, gx, gy, 1);
        }
        if (prof) pev_add(PC_RTF, fq, (double)(rt_hw / rt_hwords()) * rt_hh);
        pre_op();
        rt_barrier();
        post_op();
        slots_clear();
        rt_atrous_n++;
    }
    /* (rtgi2) rows 40-42 RTGK / RTGS / RTGC: the cut-out cards in bounce rays, the sky on a miss, characters; interiors' factor */
    /* (rtgi2) defaults (docs/RAYTRACING.md "RT10b"): cut 12 = 4 (a texel still see-through after the last layer is a hit) | 8
     * (azimuth from white noise: the 1-ray bias / background trail), 2 layers; sky 0.1 x the fog colour; interiors x0.6;
     * characters 3 (they block bounce rays, their hit bounces).  rtgi = $RG_RT_GI_HIT=7 RG_RT_GI_CUT=0 RG_RT_GI_SKY=0
     * RG_RT_GI_IN=1 RG_RT_GI_CHR=0 */
    int rt_gicut = 12, rt_gipeel = 2, rt_gibud = 0, rt_gichr = 3, rt_gicr = 0;
    float rt_gireach = 0.0f, rt_gicm = 8.0f, rt_gisky = 0.1f, rt_giskyc[3] = { -1.0f, -1.0f, -1.0f }, rt_giin = 0.6f;
    int rt_refl = 0, rt_rclass = 1;   /* $RG_RT_REFL_CLASS bits: 1 env-map / reflection-map draws (the hit replaces the map's texel), 2 water (Fresnel blend; experimental, off by default: no confirmed water in the fixtures) */
    float rt_rstr = 1.0f, rt_rlen = 3000.0f;
    /* (rt6) reflections polish: the game's fog on the hit ($RG_RT_REFL_FOG=0 off), the distance fade's
     * start as a fraction of the ray's length ($RG_RT_REFL_FADE, >= 1 off), smooth (interpolated vertex)
     * normals ($RG_RT_REFL_SMOOTH=0: the geometric normal, rt5) */
    int rt_rfog = 1, rt_rsmooth = 1;
    float rt_rfade = 0.6f;
    float rt_fk = 0.0f;         /* (rt6) clip w per unit of eye distance of the map draws (RTF.w) */
    /* (rt7) the reflection's brightness floor (nr_draw.hlsl RTG.x): a hit darker than this fraction of
     * the painted environment texel's luminance is blended toward the texel up to it; interiors
     * (the enclosure fade) take rt_rfloor_in, open places rt_rfloor_out, mixed by the fade.
     * $RG_RT_REFL_FLOOR=in[,out]; 0 = rt6 (the hit replaces the painted surroundings at any level) */
    float rt_rfloor_in = 0.9f, rt_rfloor_out = 0.0f;
    int rt_rmode = 0;           /* the current receiver: 1 = an env / reflection-map draw, 2 = water */
    bool rt_rshadow = true;     /* the current receiver takes the shadow / AO term */
    uint64_t rt_npres = 0;
    float rt_vp_cur[4][4] = {}, rt_vp_prev[4][4] = {}, rt_cam_cur[3] = {}, rt_cam_prev[3] = {};
    bool rt_vp_cur_ok = false, rt_vp_prev_ok = false;
    /* (rt13) half-resolution GI after a camera cut (docs/RAYTRACING.md "RT13"): a present whose camera jumped has no history
     * and no deferred sample of its view, so it showed no bounce (a one-present pop).  rt_vp_take compares the present's
     * camera with the previous present's: a point on the view axis at three distances (30 / 120 / 480 units), projected by
     * both cameras; a cut = the median point moved more than $RG_RT_GI_HRCUT_PX GS pixels (192), or more than 48 with the
     * eye jumping more than 40 units, or a point behind the old camera, or no previous camera.  Census (out/rt13/cutscan.txt,
     * golden route 1-32,000): steady play's median step p99 21 px; fast pans 120-160 px with the eye < 5 units (not cuts);
     * cuts 77-38,000 px with the eye 40-5,400 units.  That present's pixels without sample or history trace their own
     * bounce (RTGI.w 128, as $RG_RT_GI_HR=2 for that present only) */
    int rt_hrcut = 1;
    /* (rt13b, docs/RAYTRACING.md "RT13b") GI right after a camera cut / a disocclusion: a young history (under 4 presents) is
     * one ray per quad, speckled.  $RG_RT_GI_YOUNG = bits (nr_draw.hlsl RTGC.w): 1 such pixels trace their own ray in quad mode
     * and average their quad's, (K << 1) 1 + K / (length + 1) rays, (S << 4) the history's spatial taps S x farther; 0 off */
    int rt_giyoung = 0;
    int rt_since_cut = 63;    /* presents since the last camera cut (63: long ago); RTGC.w bits 10-15 */
    uint64_t rt_ycut_n = 0;
    float rt_hrcut_px = 192.0f;
    bool rt_hrcut_now = false;
    uint64_t rt_hrcut_n = 0, rt_hrcut_pres = 0;
    bool rt_cut_test()
    {
        if (!rt_vp_prev_ok) return true;
        /* the view axis: the w row of the projection (world -> clip, stored as columns) */
        double f[3] = { rt_vp_cur[0][3], rt_vp_cur[1][3], rt_vp_cur[2][3] };
        const double fl = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (!(fl > 1e-12)) return false;
        double mv[3];
        bool behind = false;
        static const double D[3] = { 30.0, 120.0, 480.0 };
        for (int k = 0; k < 3; k++) {
            double P[3], a[4], b[4];
            for (int i = 0; i < 3; i++) P[i] = rt_cam_cur[i] + f[i] / fl * D[k];
            for (int r = 0; r < 4; r++) {
                a[r] = rt_vp_cur[3][r];
                b[r] = rt_vp_prev[3][r];
                for (int i = 0; i < 3; i++) { a[r] += rt_vp_cur[i][r] * P[i]; b[r] += rt_vp_prev[i][r] * P[i]; }
            }
            if (!(a[3] > 1e-6) || !(b[3] > 1e-6)) { behind = true; mv[k] = 1e9; continue; }
            const double dx = a[0] / a[3] - b[0] / b[3], dy = a[1] / a[3] - b[1] / b[3];
            mv[k] = sqrt(dx * dx + dy * dy);
        }
        const double lo = mv[0] < mv[1] ? mv[0] : mv[1], hi = mv[0] < mv[1] ? mv[1] : mv[0];
        const double med = mv[2] < lo ? lo : mv[2] > hi ? hi : mv[2];
        const double dc[3] = { rt_cam_cur[0] - rt_cam_prev[0], rt_cam_cur[1] - rt_cam_prev[1], rt_cam_cur[2] - rt_cam_prev[2] };
        const double eye = sqrt(dc[0] * dc[0] + dc[1] * dc[1] + dc[2] * dc[2]);
        const bool cut = behind || med > rt_hrcut_px || (med > 48.0 && eye > 40.0);
        if (rt_hrcut >= 2) {   /* (the wall clock, UTC ms: match with dump files' times to find the field) */
            struct timespec ts;
            timespec_get(&ts, TIME_UTC);
            fprintf(stderr, "rg rt cutdbg: present %llu step %.1f %.1f %.1f GS px, eye %.2f units%s%s utc %.3f\n", (unsigned long long)rt_npres,
                    mv[0], mv[1], mv[2], eye, behind ? " (behind)" : "", cut ? " CUT" : "", (double)ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6);
        }
        return cut;
    }
    /* the history's words per pixel: 0 the shadow, 1 AO, (rtgi) 2-3 the bounce (RGB, length | eye distance) */
    int rt_hwords() const { return rt_gi ? 4 : rt_ao ? 2 : 1; }
    void rt_hist_free() { img_free(rt_hst[0]); img_free(rt_hst[1]); rt_hist_ok = false; img_free(rt_gireq); img_free(rt_gismp); rt_gihr_ok = false; }
    /* the history images for a receiver target of w x h native pixels (grown when needed) */
    void rt_hist_need(int w, int h)
    {
        if (!rt_filt) return;
        const int W = w * scale * rt_hwords(), H = h * scale;
        if (rt_hist_ok && W <= rt_hw && H <= rt_hh) return;
        img_defer(rt_hst[0]);
        img_defer(rt_hst[1]);
        rt_hist_ok = img_make(rt_hst[0], W > rt_hw ? W : rt_hw, H > rt_hh ? H : rt_hh, VK_FORMAT_R32_UINT,
                              VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false) &&
                     img_make(rt_hst[1], rt_hst[0].w, rt_hst[0].h, VK_FORMAT_R32_UINT,
                              VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false);
        if (!rt_hist_ok) { img_free(rt_hst[0]); img_free(rt_hst[1]); rt_filt = 0; return; }
        rt_hw = rt_hst[0].w;
        rt_hh = rt_hst[0].h;
        rt_vp_prev_ok = false;
        pre_op();
        VkClearColorValue z = {};
        VkImageSubresourceRange rr = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cb(), rt_hst[0].i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
        vkCmdClearColorImage(cb(), rt_hst[1].i, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
        rt_barrier();
        post_op();
    }
    /* the present's camera from a receiver's rows (the first one of the present) */
    void rt_vp_take(const gpu_nr_draw *d)
    {
        if (rt_vp_cur_ok || !rt_filt) return;
        double M[4][4] = {}, I[4][4];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++) M[r][c] = d->rt[c][r];
        M[3][3] = 1.0;
        /* inverse of the affine object matrix */
        const double a = M[0][0], b = M[0][1], c = M[0][2], e = M[1][0], f = M[1][1], g = M[1][2], h = M[2][0], i = M[2][1], j = M[2][2];
        const double det = a * (f * j - g * i) - b * (e * j - g * h) + c * (e * i - f * h);
        if (!(fabs(det) > 1e-12)) return;
        double R3[3][3] = { { (f * j - g * i) / det, (c * i - b * j) / det, (b * g - c * f) / det },
                            { (g * h - e * j) / det, (a * j - c * h) / det, (c * e - a * g) / det },
                            { (e * i - f * h) / det, (b * h - a * i) / det, (a * f - b * e) / det } };
        memset(I, 0, sizeof I);
        for (int r = 0; r < 3; r++) {
            for (int k = 0; k < 3; k++) I[r][k] = R3[r][k];
            I[r][3] = -(R3[r][0] * M[0][3] + R3[r][1] * M[1][3] + R3[r][2] * M[2][3]);
        }
        I[3][3] = 1.0;
        /* screen = C x [p; 1] (C's columns = cb rows 0-3); world -> screen = C x I; stored as columns */
        for (int col = 0; col < 4; col++)
            for (int row = 0; row < 4; row++) {
                double v = 0.0;
                for (int k = 0; k < 4; k++) v += (double)d->cb[k][row] * I[k][col];
                rt_vp_cur[col][row] = (float)v;
            }
        for (int k = 0; k < 3; k++) rt_cam_cur[k] = d->rt[7][k];
        rt_vp_cur_ok = true;
        rt_hrcut_now = false;
        if (rt_gihr_on() && rt_hrcut > 0) {   /* (rt13) */
            rt_hrcut_pres++;
            rt_hrcut_now = rt_cut_test();
            if (rt_hrcut_now) rt_hrcut_n++;
            if (rt_hrcut_now) rt_since_cut = 0; else if (rt_since_cut < 63) rt_since_cut++;
        } else if (rt_gi && rt_giyoung) {   /* (rt13b) the young-history denoise's window: presents since a camera cut */
            if (rt_cut_test()) { rt_since_cut = 0; rt_ycut_n++; } else if (rt_since_cut < 63) rt_since_cut++;
        }
        if (rt_gi && (rt_giyoung & 4096)) rt_since_cut = 0;   /* (rt13c, measurement only) every present inside the cut window: its worst-case cost */
    }
    /* a new present / game frame begins: this present's history becomes the previous one */
    void rt_pass_new()
    {
        if (!rt_filt || !rt_hist_ok) return;
        if (rt_vp_cur_ok && rt_gic_ok) rt_gi_hr_pass();   /* (rtnext) the half-resolution GI pass of the present that ends */
        if (rt_vp_cur_ok) rt_gi_atrous();   /* (rt13c) the GI history's a-trous pass after a camera cut */
        if (rt_vp_cur_ok) {
            memcpy(rt_vp_prev, rt_vp_cur, sizeof rt_vp_cur);
            memcpy(rt_cam_prev, rt_cam_cur, sizeof rt_cam_cur);
            rt_vp_prev_ok = true;
            rt_vp_cur_ok = false;
            rt_hcur ^= 1;
            rt_npres++;
        }
        pre_op();
        rt_barrier();   /* the previous present's history writes before this one reads them */
        post_op();
    }
    /* the sun of a record (rows 8-10, or light 0 of a lit draw's rows 4-6) */
    uint64_t rt_sunlum[6] = {};
    float rt_sunlum_min = 1e30f, rt_sunlum_max = 0.0f;
    void rt_take_sun(const float (*rows)[4], int kind)
    {
        for (int k = 0; k < 3; k++) memcpy(rt_sun[k], rows[k], 16);
        rt_sun_kind = kind;
        const float *c = rt_sun[1];
        /* a key light this dark casts no visible shadow (night, an unlit interior): none */
        static float smin = -1.0f;   /* (rt5) $RG_RT_SUNMIN: the luminance below which the key light is dark (default 2; a huge value = a control of the no-sun path) */
        if (smin < 0.0f) { const char *e = getenv("RG_RT_SUNMIN"); smin = e && *e ? (float)atof(e) : 2.0f; }
        const float lum = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
        rt_sun_ok = lum >= smin;
        rt_sun_n++;
        /* (rt6) the key lights' luminance census (exit line "rg rt sun census") */
        rt_sunlum[lum < 2.0f ? 0 : lum < 8.0f ? 1 : lum < 32.0f ? 2 : lum < 64.0f ? 3 : lum < 128.0f ? 4 : 5]++;
        if (lum < rt_sunlum_min) rt_sunlum_min = lum;
        if (lum > rt_sunlum_max) rt_sunlum_max = lum;
    }
    /* a native mesh draw: collect it as a caster; true = draw it as a receiver */
    bool rt_classify(const GpuNrDraw &g, const gpu_nr_draw *d, NrMeshBuf *mb, NrTex *tx)
    {
        uint32_t var, fl;
        memcpy(&var, &g.cb[22][0], 4);
        memcpy(&fl, &g.cb[23][0], 4);
        /* a newer game frame: the TLAS of the instances collected so far (the frame before);
         * older frames' draws (interpolated replays) only read */
        /* (RT2d prepass: the present's casters only, at its rows; during the present's draws the
         * casters are its own already: receivers only) */
        const bool stale = rt_pass_on || (!rt_prepass && d->rt_frame && rt_cur && (int32_t)(d->rt_frame - rt_cur) < 0);
        if (!rt_prepass && d->rt_frame && (!rt_cur || (int32_t)(d->rt_frame - rt_cur) > 0)) {
            if (rt_cur) rt_frame();
            rt_cur = d->rt_frame;
            rt_pass_new();
        }
        if (rt_class < 0) { const char *e = getenv("RG_RT_CLASS"); rt_class = e && e[0] == '1'; }
        if (d->rt_ok == GPU_NR_RT_MAGIC && !stale && !rt_prepass) {
            const float *A = d->rt[8], *L = d->rt[4];
            if (rt_sunsrc == 1 && A[3] > 0.5f && A[0] * A[0] + A[1] * A[1] + A[2] * A[2] > 1e-6f) {
                rt_take_sun(&d->rt[8], 1);
                rt_sun_area_frame = d->rt_frame;
                rst.sun_area++;
            } else if ((var & 0x80u) && L[0] * L[0] + L[1] * L[1] + L[2] * L[2] > 1e-6f &&
                       (rt_sun_kind != 1 || (uint32_t)(d->rt_frame - rt_sun_area_frame) > 8u)) {
                rt_take_sun(&d->rt[4], 2);
                rst.sun_lit++;
            }
        }
        if (rt_class && g.depth_rt >= 0 && g.rt_w >= rt_minw)
            rt_hist[(uint32_t)(g.abe ? 1 : 0) | (g.zwrite ? 2u : 0u) | ((fl & 4u) ? 4u : 0u) | (g.tme ? 8u : 0u) |
                    ((g.alpha_abcd & 0xFFu) << 8) | ((var & 0x7FFFu) << 16)]++;   /* (rt6: 0x1FFF, the reflection-map kind 0x1000 was cut off; rtshadow: 0x7FFF, cut3d3's 0x2000 / 0x4000) */
        enum { V_SKIN = 1, V_SCROLL = 2, V_VCOL = 4, V_ZSCALE = 8, V_ENVMAP = 64, V_LIGHT = 128, V_REFRACT = 1024, V_IM = 2048, V_REFLECT = 4096, V_UVWIDE = 0x2000, V_PROJ = 0x4000,
               F_ATE = 4, F_TCC = 16, F_CT24 = 0x200, F_CT16 = 0x2000 };
        if (var & (V_REFRACT | V_IM)) { rst.sk_var++; return false; }
        /* (rtshadow) a projected-texture (shadow map) pass has no vertex UV to look up at a hit: never a caster or a receiver */
        if (var & V_PROJ) { rst.sk_var++; return false; }
        /* (rtshadow) a projected-texture (shadow map) pass has no vertex UV to look up at a hit: never a caster or a receiver */
        if (var & V_PROJ) { rst.sk_var++; return false; }
        /* RT2c: characters (the composite's Z-scale parts, drawn into the work buffer at their frame
         * coordinates, and directly drawn skinned meshes) cast (posed on the CPU, rt_dynp) and
         * receive; $RG_RT_CHARS=0: neither (RT2: the Z-scale parts were skipped) */
        const bool chr = (var & (V_ZSCALE | V_SKIN)) || d->nbones_rows;
        if (chr && !rt_chars) { rst.sk_var++; return false; }
        if (rt_dynlog < 0) { const char *e = getenv("RG_RT_DYNLOG"); rt_dynlog = e ? atol(e) : 0; }
        if (chr && rt_dynlog && (long)d->rt_frame >= rt_dynlog && (long)d->rt_frame < rt_dynlog + 2) {
            /* $RG_RT_DYNLOG=FRAME: the character draws of that record frame and the next */
            std::vector<float> wp((size_t)d->mesh.nvtx * 3);
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
            if (rt_pose(d, (var & V_SKIN) != 0, wp.data()))
                for (size_t i = 0; i < wp.size(); i++) { lo[i % 3] = fminf(lo[i % 3], wp[i]); hi[i % 3] = fmaxf(hi[i % 3], wp[i]); }
            fprintf(stderr, "rg rt chr: frame %u mesh %u var %03x nv %u tris %u rt %d %dx%d depth %d zw %d abe %d alpha %02x bones %d "
                            "world %.0f..%.0f %.0f..%.0f %.0f..%.0f obj %.1f %.1f %.1f\n",
                    d->rt_frame, d->mesh.id, var & 0xFFFu, d->mesh.nvtx, d->mesh.nidx / 3, g.color_rt, g.rt_w, g.rt_h, g.depth_rt, g.zwrite,
                    g.abe, g.alpha_abcd & 0xFFu, d->nbones_rows, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], d->rt[3][0], d->rt[3][1], d->rt[3][2]);
        }
        if (g.depth_rt < 0 || g.rt_w < rt_minw) { rst.sk_target++; return false; }
        if (chr) rst.sk_skin++;
        /* (rt5) a reflective draw (RT3 spike): the art's environment / reflection map (kinds 0x43EA30,
         * 0x43F100), whatever its blend: its texel becomes the ray-traced reflection where the ray
         * hits the scene (nr_draw.hlsl nr_rt_refl); not a shadow receiver unless it is one below */
        const bool rdraw1 = rt_refl && (rt_rclass & 1) && g.tme && (var & (V_ENVMAP | V_REFLECT));
        /* (rt5) water: a blended map layer without Z write with the UV-scroll kind (a sea / lake /
         * pool / puddle surface; the shader keeps level pixels only, not waterfalls); the hit
         * blends in by a Fresnel term */
        /* (rt6) $RG_RT_WATER_SEL=varmask,varval,abe,zwrite,tme (hex mask / value of the variant bits; -1 =
         * any): which draws the water class takes (investigation: with $RG_RT_REFLDBG=1 a class's pixels
         * show cyan / red); default 2,2,1,0,1 = rt5's (UV scroll, blended, no Z write, textured) */
        static int wsel[5] = { -2, 0, 0, 0, 0 };
        if (wsel[0] == -2) {
            int v[5] = { 2, 2, 1, 0, 1 };
            const char *e = getenv("RG_RT_WATER_SEL");
            if (e) sscanf(e, "%x,%x,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]);
            memcpy(wsel, v, sizeof v);
        }
        const bool wsel_ok = ((int)(var & (uint32_t)wsel[0]) == wsel[1]) && (wsel[2] < 0 || (int)g.abe == wsel[2]) &&
                             (wsel[3] < 0 || (int)g.zwrite == wsel[3]) && (wsel[4] < 0 || (int)g.tme == wsel[4]);
        const bool rdraw2 = rt_refl && (rt_rclass & 2) && !rdraw1 && !chr && wsel_ok;   /* (level surfaces only: nr_rt_refl_water's normal test) */
        const bool rdraw = rdraw1 || rdraw2;
        rt_rmode = 0;
        rt_rshadow = true;
        if (rdraw) {
            /* (rt6) $RG_RT_REFLLOG=N: the first N reflective draws' fog row (R[9]) and fog-enable bit */
            static long rl = -2;
            if (rl == -2) { const char *e = getenv("RG_RT_REFLLOG"); rl = e ? atol(e) : 0; }
            if (rl > 0) {
                rl--;
                uint32_t fcol;
                memcpy(&fcol, &g.cb[23][2], 4);
                fprintf(stderr, "rg rt refl draw: var %04x abe %d zw %d alpha %02x fge %u fog %.2f %.4f (clamp %.0f..%.0f) fogcol %06x\n", var & 0x7FFFu, (int)g.abe,
                        (int)g.zwrite, g.alpha_abcd & 0xFFu, (fl >> 1) & 1u, g.cb[9][0], g.cb[9][3], g.cb[9][2], g.cb[9][1], fcol & 0xFFFFFFu);
            }
        }
        auto refl_only = [&]() -> bool {
            if (!rdraw || stale || rt_prepass || !rt_tlas.as || rt_tlas_stale) return false;
            rt_rmode = rdraw1 ? 1 : 2;
            if (rdraw2) rst.recv_water++;
            rt_rshadow = false;
            rt_rchr = chr;
            rt_rnosun = !rt_sun_ok;
            rst.recv_refl++;
            return true;
        };
        /* (the census, RG_RT_CLASS=1: every map draw has the alpha test on and most blend
         * (Cs - Cd) As + Cd with Z write: the art's solid geometry; translucent layers do not
         * write Z; additive / other blends are effects) */
        const uint32_t ab = g.alpha_abcd & 0xFFu;
        const bool plain = !g.abe || ab == 0x44u || (ab & 3u) == ((ab >> 2) & 3u);
        if (!plain || !g.zwrite) { rst.sk_blend++; return refl_only(); }
        /* blended with (Cs - Cd) As + Cd: a caster only when the material x vertex alpha is opaque
         * (>= 0x78 of 0x80; the transporter's light beams are Z-writing, alpha-blended meshes) */
        bool solid = true;
        if (g.abe && ab == 0x44u) {
            if (mb->amin < 0) {
                int a = 255;
                const uint8_t *v = (const uint8_t *)d->mesh.vtx;
                for (uint32_t i = 0; v && d->mesh.stride == 28 && i < d->mesh.nvtx; i++) a = v[28 * i + 19] < a ? v[28 * i + 19] : a;
                mb->amin = a;
            }
            float ea = ((var & 0x80u) ? g.cb[21][3] : g.cb[7][3]) * ((var & 4u) ? (float)mb->amin / 128.0f : 1.0f);
            solid = ea >= 120.0f;
            /* a scrolling texture on a blended mesh (UV scroll kind with a non-zero offset): an effect
             * (light beams, glows, water), not geometry */
            if ((var & 2u) && (g.cb[6][2] != 0.0f || g.cb[6][3] != 0.0f)) solid = false;
        }
        uint32_t at;
        memcpy(&at, &g.cb[23][1], 4);
        if ((fl & F_ATE) && (at & 7u) == 0u) solid = false;   /* ATST NEVER (AFAIL KEEP): draws nothing */
        {
            /* $RG_RT_SKIP=id,id,..: these mesh ids never cast (classification work) */
            static std::vector<uint32_t> skip;
            static int init = 0;
            if (!init) {
                init = 1;
                const char *e = getenv("RG_RT_SKIP");
                for (const char *q = e; q && *q;) { skip.push_back((uint32_t)strtoul(q, (char **)&q, 10)); if (*q == ',') q++; else break; }
            }
            for (uint32_t s : skip) if (s == d->mesh.id) solid = false;
        }
        if (stale) {
            rst.sk_stale++;
        } else if (!solid) {
            rst.sk_ate++;
        } else {
            /* caster: object matrix x position scale (the SNORM fetch is int16 / 32767) */
            RtInst in;
            memset(&in, 0, sizeof in);
            in.mesh = d->mesh.id;
            const float k = 32767.0f / 32768.0f;
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) in.m[4 * r + c] = d->rt[c][r] * d->cb[4][c] * k;
                in.m[4 * r + 3] = d->rt[3][r];
            }
            /* (rt5) reflections: the hit's colour (texture, vertex colour, material colour) */
            if (rt_refl || rt_gi) {   /* (rtgi: the bounce's hit too) */
                RtAlpha *rc = tx && g.tme && !(var & (V_ENVMAP | V_REFLECT)) && !(g.tex_rt >= 0) ? rt_alpha_get(tx) : NULL;
                in.rgen = rc ? tx->rtgen : 0;
                in.rfl = (((at >> 16) & 3u) << 16) | ((var & V_VCOL) ? 1u << 19 : 0u) | (g.clamp_u ? 1u << 20 : 0u) |
                         (g.clamp_v ? 1u << 21 : 0u) | (rc ? 1u << 26 : 0u);
                in.uvs[0] = g.cb[6][0];
                in.uvs[1] = g.cb[6][1];
                in.uvs[2] = ((var & V_SCROLL) ? g.cb[6][2] : 0.0f) + ((var & V_UVWIDE) ? g.cb[6][0] : 0.0f);   /* (rtshadow: (t + 32768) / 32768 x s = t / 32768 x s + s) */
                in.uvs[3] = ((var & V_SCROLL) ? g.cb[6][3] : 0.0f) + ((var & V_UVWIDE) ? g.cb[6][1] : 0.0f);
                float mc4[4];
                for (int k = 0; k < 4; k++)   /* (lit meshes: ambient + light 0, a stand-in for N.L) */
                    mc4[k] = (var & V_LIGHT) ? g.cb[21][k] + (k < 3 ? 0.7f * g.cb[17][k] : 0.0f) : g.cb[7][k];
                in.mcol = 0;
                for (int k = 0; k < 4; k++) in.mcol |= (uint32_t)fminf(fmaxf(mc4[k], 0.0f), 255.0f) << (8 * k);
            }
            /* RT2b: an alpha-tested material with its texture's alpha (the GS rule in the candidate
             * loop): a texture from the decode cache, alpha from the texels (TCC), UVs from the mesh
             * (not the environment / reflection kinds) */
            const uint32_t atst = at & 7u;
            if (rt_alpha_on && tx && g.tme && (fl & F_ATE) && (fl & F_TCC) && !(fl & (F_CT24 | F_CT16)) && atst != 1u &&
                !(var & (V_ENVMAP | V_REFLECT))) {
                RtAlpha *ra = rt_alpha_get(tx);
                if (ra) {
                    in.tgen = tx->rtgen;
                    in.mfl = atst | (((at >> 8) & 255u) << 8) | (((at >> 16) & 3u) << 16) | ((var & V_VCOL) ? 1u << 19 : 0u) |
                             (g.clamp_u ? 1u << 20 : 0u) | (g.clamp_v ? 1u << 21 : 0u) | (g.lin ? 1u << 23 : 0u);
                    in.uvs[0] = g.cb[6][0];
                    in.uvs[1] = g.cb[6][1];
                    in.uvs[2] = ((var & V_SCROLL) ? g.cb[6][2] : 0.0f) + ((var & V_UVWIDE) ? g.cb[6][0] : 0.0f);   /* (rtshadow: (t + 32768) / 32768 x s = t / 32768 x s + s) */
                    in.uvs[3] = ((var & V_SCROLL) ? g.cb[6][3] : 0.0f) + ((var & V_UVWIDE) ? g.cb[6][1] : 0.0f);
                    in.ma = (var & V_LIGHT) ? g.cb[21][3] : g.cb[7][3];
                    in.mc = g.cb[8][3];
                    if ((var & V_VCOL) && mb->amin < 0) {
                        int a = 255;
                        const uint8_t *v = (const uint8_t *)d->mesh.vtx;
                        for (uint32_t i = 0; v && d->mesh.stride == 28 && i < d->mesh.nvtx; i++) a = v[28 * i + 19] < a ? v[28 * i + 19] : a;
                        mb->amin = a;
                    }
                    in.vamin = floorf(fminf(in.ma * ((var & V_VCOL) ? (float)mb->amin / 128.0f : 1.0f), in.mc));
                }
            }
            if (chr) in.pad = 1.0f;   /* (a character part: never sticky, mask 4 / 8) */
            uint64_t h = 1469598103934665603ull;
            const uint8_t *pb = (const uint8_t *)&in;
            for (size_t i = 0; i < sizeof in; i++) { h ^= pb[i]; h *= 1099511628211ull; }
            if (chr && (var & V_SKIN)) {
                /* RT2c: posed on the CPU (the bones and object rows are part of the key); only the
                 * recorded draws (an interpolated replay's rows are a present's, rt_frame 0: RT2d) */
                const uint8_t *pq = (const uint8_t *)d->rt;
                for (size_t i = 0; i < sizeof d->rt[0] * 4; i++) { h ^= pq[i]; h *= 1099511628211ull; }
                pq = (const uint8_t *)d->bones;
                for (size_t i = 0; i < sizeof d->bones; i++) { h ^= pq[i]; h *= 1099511628211ull; }
                if ((d->rt_frame || rt_prepass) && d->mesh.nvtx && d->mesh.nidx >= 3 && rt_seen.insert(h).second) {
                    for (int r = 0; r < 3; r++)
                        for (int c = 0; c < 4; c++) in.m[4 * r + c] = r == c ? 1.0f : 0.0f;
                    RtDynPend p;
                    p.in = in;
                    p.off = rt_dynpos.size();
                    p.nv = d->mesh.nvtx;
                    rt_dynpos.resize(p.off + (size_t)p.nv * 3);
                    if (rt_pose(d, true, &rt_dynpos[p.off])) {
                        rt_dynp.push_back(p);
                        rst.cast++;
                        rst.cast_chr++;
                    } else {
                        rt_dynpos.resize(p.off);
                    }
                } else {
                    rst.cast_dup++;
                }
            } else if (rt_seen.insert(h).second) {
                rt_inst.push_back(in);
                rt_keys.push_back(h);
                rst.cast++;
                if (in.tgen) rst.cast_alpha++;
                /* $RG_RT_LOG=FRAME: the casters of that record frame (classification work) */
                static long logf = -2;
                if (logf == -2) { const char *e = getenv("RG_RT_LOG"); logf = e ? atol(e) : -1; }
                if (logf >= 0 && d->rt_frame == (uint32_t)logf) {
                    float ylo = 1e30f, yhi = -1e30f;   /* the mesh's world Y range (rotation ignored) */
                    const int16_t *v = (const int16_t *)d->mesh.vtx;
                    for (uint32_t i = 0; v && d->mesh.stride == 28 && i < d->mesh.nvtx; i++) {
                        float y = v[14 * i + 1] / 32768.0f * d->cb[4][1] * d->rt[1][1] + d->rt[3][1];
                        ylo = y < ylo ? y : ylo; yhi = y > yhi ? y : yhi;
                    }
                    fprintf(stderr, "rg rt caster: y %.0f..%.0f mesh %u tris %u var %03x abe %d alpha %02x tfx %u tcc %u fl %05x at %08x alpha-tested %d origin %.1f %.1f %.1f scale %.1f %.1f %.1f\n",
                            ylo, yhi, d->mesh.id, d->mesh.nidx / 3, var & 0xFFFu, g.abe, g.alpha_abcd & 0xFFu, (at >> 16) & 3u, (fl >> 4) & 1u, fl & 0xFFFFFu,
                            at, in.tgen ? 1 : 0, d->rt[3][0], d->rt[3][1], d->rt[3][2], d->cb[4][0], d->cb[4][1], d->cb[4][2]);
                }
            } else {
                rst.cast_dup++;
            }
        }
        if (rt_prepass) return false;
        if (!rt_tlas.as || rt_tlas_stale) { rst.sk_stale++; return false; }
        /* (rt5) without a sun (night, unlit interiors) a receiver traces ambient occlusion only
         * (graphics.raytracing = shadows + AO): rt_cb gives it no light direction */
        rt_rnosun = !rt_sun_ok;
        rt_rmode = rdraw1 ? 1 : rdraw2 ? 2 : 0;
        if (rdraw) rst.recv_refl++;
        if (rdraw2) rst.recv_water++;
        if (!rt_sun_ok && !(rt_ao && rt_ao_nosun) && !emi_ln && !rt_gi) {   /* (rtgi: the bounce receives without a sun) */   /* (rt8: emissive lights receive without a sun) */
            rst.sk_nolight++;
            if (rt_sun_kind) rst.sun_dark++;
            if (!rdraw) return false;
            rt_rshadow = false;   /* (a reflective draw without a sun: the reflection only) */
        }
        if (rt_rnosun) rst.recv_aoonly++;
        rt_rchr = chr;
        if (chr) rst.recv_skin++;
        rst.recv++;
        return true;
    }
    /* the receiver's constants (nr_draw.hlsl NrRT) */
    enum { RT_CB_ROWS = 43 };   /* (rtgi: rows 38 RTGI, 39 RTGJ; rtgi2: 40 RTGK, 41 RTGS, 42 RTGC) */   /* (rt8: row 29 RTI, emissive lights; rt9: rows 30-33 RTWP, 34 RTMV, 35 RTN, 36 RTO, 37 RTJ) */
    void rt_cb(const gpu_nr_draw *d, float o[RT_CB_ROWS][4])
    {
        memset(o, 0, RT_CB_ROWS * 16);
        memcpy(o[0], d->rt, 4 * 16);
        const float *L = rt_sun[0];
        float l = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        /* (rt5) no sun: a zero direction (no face is sun-facing: nr_rt_shade's AO-only path) */
        for (int k = 0; k < 3; k++) o[4][k] = rt_rnosun || !(l > 0.0f) ? 0.0f : (rt_lastL[k] = L[k] / l);
        o[4][3] = rt_rshadow ? 1.0f : 0.0f;   /* (rt5: 0 = no shadow / AO term: a reflective draw only) */
        float mavg = 0.0f;   /* (rt14q) */
        for (int k = 0; k < 3; k++) {
            /* a shadowed pixel keeps the ambient's share of ambient + the key light (true to the
             * light set), clamped; RG_RT_SHADE = a fixed multiplier */
            float a = rt_sun[2][k], c = rt_sun[1][k], m = a + c > 0.0f ? a / (a + c) : 0.6f;
            if (m < rt_smin) m = rt_smin;
            if (m > rt_smax) m = rt_smax;
            m = rt_sfix >= 0.0f ? rt_sfix : m;
            o[5][k] = 1.0f - (1.0f - m) * rt_kstr;   /* (faded in enclosed scenes) */
            mavg += m / 3.0f;
        }
        o[5][3] = 1.0f;
        /* (rt14q, docs/RAYTRACING.md "RT14q") graphics.rt_char_shadows = drop leaves the game's character shadows out
         * everywhere ray tracing runs, but the enclosure fade (rt_kstr) also fades the characters' ray-traced shadow indoors:
         * no character shadow at all there.  In drop mode the characters-only ray keeps its own multiplier, faded no
         * further than $RG_RT_CHRIN (default 0.5 = half the open-air strength: full strength gave long, hard, dark shadows across interior floors; 1 = full, 0 = rtnext's behaviour); RTC.w = 2 + the multiplier */
        if (gpu_nr_rt_csmode_cur() == 2 && rt_kstr < 0.999f) {
            static float chrin = -1.0f;
            if (chrin < 0.0f) { const char *e = getenv("RG_RT_CHRIN"); chrin = e && *e ? (float)atof(e) : 0.5f; if (!(chrin >= 0.0f)) chrin = 0.0f; if (chrin > 1.0f) chrin = 1.0f; }
            const float kc = rt_kstr > chrin ? rt_kstr : chrin;
            if (kc > rt_kstr) { o[5][3] = 2.0f + (1.0f - (1.0f - mavg) * kc); rt_chrin_n++; }
        }
        {
            /* (rtshadow, docs/RAYTRACING.md "RT14s") the characters-only ray's soft edge, nr_draw.hlsl RTO.zw:
             * $RG_RT_CHRSOFT=N[,R[,Q]] = N rays over a disc of radius R (tangent) around the sun direction, Q 1: then the
             * 2 x 2 quad's mean; 0 or 1 = rt4's single hard ray along L.  Default 4,0.01,1 (lane rtshadow boards: 0.02-0.03 smeared a distant caster's silhouette into grain) */
            static int cn = -1, cq = 1;
            static float cr = 0.01f;
            if (cn < 0) {
                cn = 4;
                const char *e = getenv("RG_RT_CHRSOFT");
                if (e && *e) sscanf(e, "%d,%f,%d", &cn, &cr, &cq);
                cn = cn < 1 ? 1 : cn > 16 ? 16 : cn;
                if (!(cr > 0.0f)) cn = 1;
            }
            o[36][2] = cn > 1 ? (float)cn + (cq ? 0.5f : 0.0f) : 0.0f;
            o[36][3] = cn > 1 ? cr : 0.0f;
        }
        o[6][0] = rt_len;
        o[6][1] = rt_off;
        o[6][2] = rt_offd;
        o[6][3] = rt_dbg ? (getenv("RG_RT_DBGMV") ? 5.0f : getenv("RG_RT_DBGHIST") ? 4.0f : getenv("RG_RT_DBGVIS") ? 3.0f : getenv("RG_RT_DBGID") ? 2.0f : 1.0f) : 0.0f;
        memcpy(o[7], d->rt[7], 16);
        /* RT2b / soft shadows: the material table's address, rays per pixel, the light's radius */
        const VkDeviceAddress ma = rt_pass_on ? rt_pmbuf_addr : rt_mbuf_addr;
        uint32_t lo = (uint32_t)ma, hi = (uint32_t)(ma >> 32);
        memcpy(&o[8][0], &lo, 4);
        memcpy(&o[8][1], &hi, 4);
        o[8][2] = (float)rt_rays;
        o[8][3] = rt_cone;
        {
            /* the enclosure counters' slot of this game frame (-1: none) */
            const int k = (int)(rst.frames % RT_STAT_SLOTS);
            o[9][0] = rt_stat.b ? (float)k : -1.0f;
        }
        o[9][1] = rt_alpha_on == 3 ? 1.0f : rt_alpha_on == 2 ? 2.0f : 0.0f;   /* 3: control, alpha-tested candidates never hit; 2: bilinear alpha */
        o[9][2] = rt_fnear;   /* foliage: a cut-out hit this far along the ray shadows fully, */
        o[9][3] = rt_ffar;    /* fading to nothing at this distance (0: no fade) */
        /* RT2c: the trace masks (map opaque 1, cut-out 2; characters 4, 8).  A character receiver
         * does not trace characters while their instances are a frame old (self-shadow of the last
         * pose); a present's own TLAS (RT2d) has them at this pose */
        const bool chr_ok = !rt_rchr || rt_pass_on;
        o[10][0] = chr_ok ? 5.0f : 1.0f;
        o[10][1] = chr_ok ? 10.0f : 2.0f;
        o[10][2] = rt_rchr ? 3.0f : 15.0f;
        {
            /* (rtalpha) the table's rows (as uint): a hit's lookups are checked against them and the bounds after them */
            static int gd = -1;
            if (gd < 0) { const char *e = getenv("RG_RT_GUARD"); gd = e && *e ? atoi(e) : 1; }
            /* ($RG_RT_GUARD=0: unchecked, a control; 2: the table claims half its rows, a control that the counters count;
             * 3: every lookup counted too, a measurement) */
            uint32_t nr = rt_pass_on ? rt_pmbuf_rows : rt_mbuf_rows;
            nr = gd == 0 ? nr | 0x80000000u : gd == 2 ? nr / 2 : gd == 3 ? nr | 0x40000000u : nr;
            memcpy(&o[10][3], &nr, 4);
        }   /* (rt5) a reflection ray's mask: a character part's sees the map only (its own last pose would mirror itself) */
        /* RT2f: the penumbra filter (history images of this present and the previous one, its camera) */
        rt_vp_take(d);
        const bool hf = rt_filt && rt_hist_ok;
        o[11][0] = hf ? 1.0f : 0.0f;
        o[11][1] = (float)scale;
        o[11][2] = (float)(rt_npres % 1024);
        {
            /* (rt4) one map trace per 2 x 2 pixel quad from internal resolution $RG_RT_QUAD up (default
             * 3; 0 off): nr_draw.hlsl nr_rt_shade, RTH.w bit 6 */
            static int rq = -1;
            if (rq < 0) { const char *e = getenv("RG_RT_QUAD"); rq = e && *e ? atoi(e) : 3; }
            const bool quad = rq > 0 && scale >= rq && !rt_dbg;
            o[11][3] = (float)((rt_half ? 1 : 0) | (rt_fexp << 1) | (rt_half >= 2 ? 32 : 0) | (quad ? 64 : 0));
        }
        if (hf && rt_vp_prev_ok) {
            for (int k = 0; k < 3; k++) o[12][k] = rt_cam_prev[k];
            o[12][3] = 1.0f;
            memcpy(o[13], rt_vp_prev, sizeof rt_vp_prev);
        }
        memcpy(o[17], rt_pass_on ? rt_pcsph : rt_csph, sizeof rt_csph);   /* the characters' spheres (r 0: none) */
        /* RT2e: ambient occlusion (graphics.raytracing = shadows + AO, $RG_RT_AO) */
        o[25][0] = rt_ao ? rt_aolen : 0.0f;
        /* (rt5) interiors / night (no sun, or the enclosure fade below half): their own strength
         * against the baked interior light ($RG_RT_AO_IN); the sunlit faces' share fades with the
         * enclosure (an enclosed place has no real sunlit faces) */
        const bool inside = rt_rnosun || (rt_encl_on && rt_kstr < 0.5f);
        o[25][1] = inside ? rt_aostr_in : rt_aostr;
        o[25][2] = (float)rt_hwords();
        o[25][3] = getenv("RG_RT_AODBG") ? -1.0f : 1.0f + (rt_aolit - 1.0f) * (rt_encl_on ? rt_kstr : 1.0f);   /* (rt4) AO share on sunlit faces; < 0: the AO debug view */
        /* (rt5) reflections (nr_draw.hlsl RTR): x 1 = this draw's environment / reflection map texel
         * becomes the reflection's hit, y strength, z ray length, w bit 0 one ray per 2 x 2 quad */
        o[26][0] = (float)rt_rmode;
        o[26][1] = rt_rstr;
        o[26][2] = rt_rlen;
        {
            static int rq = -1;
            if (rq < 0) { const char *e = getenv("RG_RT_REFL_QUAD"); rq = e && *e ? atoi(e) : 3; }
            static int rdbg = -1;
            if (rdbg < 0) { const char *e = getenv("RG_RT_REFLDBG"); rdbg = e && e[0] == '1'; }
            o[26][3] = (float)((rq > 0 && scale >= rq && !rt_dbg ? 1 : 0) | (rdbg ? 2 : 0));   /* (bit 1: $RG_RT_REFLDBG=1, the reflections' debug colours only: cyan hit, red miss) */
        }
        /* (rt6) nr_draw.hlsl RTF: the hit's fog, the distance fade's start, smooth normals */
        o[27][0] = rt_rfog ? 1.0f : 0.0f;
        o[27][1] = rt_rfade;
        o[27][2] = rt_rsmooth ? 1.0f : 0.0f;
        {
            /* (rt6) the hit's fog distance: clip w per unit of eye distance, from the map draws (a
             * character part's own projection is the composite's work buffer, not the scene's) */
            if (!rt_rchr) {
                const float dx = d->rt[3][0] - d->rt[7][0], dy = d->rt[3][1] - d->rt[7][1], dz = d->rt[3][2] - d->rt[7][2];
                const float de = sqrtf(dx * dx + dy * dy + dz * dz), w0 = d->cb[3][3];
                if (de > 50.0f && w0 > 0.0f && w0 / de < 100.0f) rt_fk = rt_fk > 0.0f ? rt_fk + (w0 / de - rt_fk) * 0.1f : w0 / de;
            }
            o[27][3] = rt_fk;
        }
        {
            /* (rt7) nr_draw.hlsl RTG.x: the reflection's brightness floor, interiors -> open places by
             * the enclosure fade (rt_kstr 1 open, 0 enclosed; no sun = an interior) */
            const float k = rt_rnosun ? 0.0f : rt_encl_on ? rt_kstr : 1.0f;
            float f = rt_rfloor_in + (rt_rfloor_out - rt_rfloor_in) * k;
            o[28][0] = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
            /* (rt7) one AO ray per 2 x 2 quad on map receivers from internal resolution $RG_RT_AO_QUAD up (default 3; 0 off) */
            static int aq = -1;
            if (aq < 0) { const char *e = getenv("RG_RT_AO_QUAD"); aq = e && *e ? atoi(e) : 3; }
            /* (not on a character part: it moves, its history rarely settles, and a shared ray per quad
             * showed as a 2 x 2 mesh on the skin -- shots/aoquad_ctx.png) */
            o[28][1] = aq > 0 && scale >= aq && !rt_dbg && !rt_rchr ? 1.0f : 0.0f;
            static int ax = -1;
            if (ax < 0) { const char *e = getenv("RG_RT_AOEXP"); ax = e && *e ? atoi(e) & 3 : 0; }
            o[28][2] = (float)ax;   /* (measurement: 1 no AO ray, 2 no AO history) */
            static int h2 = -1;
            if (h2 < 0) { const char *e = getenv("RG_RT_HIST2"); h2 = !(e && e[0] == '0'); }
            o[28][3] = h2 ? 1.0f : 0.0f;   /* (rt7) the shadow's and AO's history words in one read (nr_draw.hlsl nr_rt_hist2) */
        }
        /* (rt8) nr_draw.hlsl RTI: the emissive lights (xy the list's device address, z count: 0 for a draw
         * that is itself emissive, w bits: 1 debug view = the added light only) */
        if (emi_ln && !emi_self) {
            uint32_t lo2 = (uint32_t)emi_laddr, hi2 = (uint32_t)(emi_laddr >> 32);
            memcpy(&o[29][0], &lo2, 4);
            memcpy(&o[29][1], &hi2, 4);
            o[29][2] = (float)emi_ln;
            o[29][3] = (float)(emi_dbg ? 1 : 0);
            /* (rt9) RTJ: the lights that reach this draw (emi_mask), the quad sharing from internal
             * resolution $RG_EMI_QUAD up (default 2; 0 off) */
            const uint64_t m = emi_mask(d);
            const uint32_t mlo = (uint32_t)m, mhi = (uint32_t)(m >> 32);
            memcpy(&o[37][0], &mlo, 4);
            memcpy(&o[37][1], &mhi, 4);
            if (emi_quad < 0) { const char *e = getenv("RG_EMI_QUAD"); emi_quad = e && *e ? atoi(e) : 2; }
            o[37][2] = emi_quad > 0 && scale >= emi_quad && !emi_dbg ? 1.0f : 0.0f;
            o[37][3] = emi_ln > 64 || !emi_cull ? 1.0f : 0.0f;
        }
        {
            /* (rt8) $RG_RT_CHRPAT=0: rt7's character receivers (AO, jittered shadow ray; the halftone pattern) */
            static int cp = -1;
            if (cp < 0) { const char *e = getenv("RG_RT_CHRPAT"); cp = !(e && e[0] == '0'); }
            if (!cp) o[29][3] = (float)((int)o[29][3] | 2);
        }
        /* (rtgi) RT10 bounce GI (nr_draw.hlsl nr_rt_gi): RTGI x mode (1 on, 2 the added light alone), y strength,
         * z ray length, w bits (1 one ray per 2 x 2 quad, 2 the sun's shadow at the hit, 4 emissive lights at the
         * hit, 8 cut-out casters hit); RTGJ x the dark-pixel weight's K, y the history's spatial taps' radius
         * (internal pixels), z the history's longest length */
        if (rt_gi && rt_filt && rt_hist_ok) {
            o[38][0] = (float)rt_gi;
            o[38][1] = rt_gistr;
            o[38][2] = rt_gilen;
            const bool q = rt_giq > 0 && scale >= rt_giq && !rt_dbg && !rt_rchr;
            o[38][3] = (float)((q ? 1 : 0) | ((rt_gihit & 1) ? 2 : 0) | ((rt_gihit & 2) ? 4 : 0) | ((rt_gihit & 4) ? 8 : 0) | (rt_gihalf ? 16 : 0) | ((rt_gihit & 8) ? 32 : 0) |
                               (rt_gihr_on() ? 64 : 0) | (rt_gihr_on() && (rt_gihr == 2 || rt_hrcut_now) ? 128 : 0) |   /* (128: $RG_RT_GI_HR=2, a pixel without sample or history traces itself) */
                               (rt_gihr_on() && getenv("RG_RT_GI_HRDBG") ? 256 : 0) | (rt_gihdbg() ? 512 : 0) | (rt_gizw() ? 1024 : 0));   /* (rt14q, 512: why a pixel has no GI history; 1024: nearest fragment wins) */   /* (256: the debug colours of the half-resolution samples) */   /* (rtnext) 64: half resolution (the deferred pass's samples) */
            o[39][0] = rt_gik;
            o[39][1] = rt_girad < 0.0f ? 1.5f * (float)scale : rt_girad;
            o[39][2] = rt_gihlen < 1.0f ? 1.0f : rt_gihlen > 63.0f ? 63.0f : rt_gihlen;
            o[39][3] = (float)(rt_girays < 1 ? 1 : rt_girays > 64 ? 64 : rt_girays);
            /* (rtgi2) open places (1) .. enclosed / no sun (0), as the reflections' floor: the interiors' strength factor, the sky */
            const float ko = rt_rnosun ? 0.0f : rt_encl_on ? rt_kstr : 1.0f;
            o[38][1] = rt_gistr * (rt_giin + (1.0f - rt_giin) * ko);
            o[40][0] = (float)rt_gicut;
            o[40][1] = (float)(rt_gipeel < 1 ? 1 : rt_gipeel > 8 ? 8 : rt_gipeel);
            o[40][2] = (float)(rt_gibud < 0 ? 0 : rt_gibud);
            o[40][3] = rt_gireach > 0.0f ? rt_gireach : 0.0f;
            if (rt_gisky > 0.0f) {
                if (rt_giskyc[0] >= 0.0f) for (int k = 0; k < 3; k++) o[41][k] = rt_gisky * rt_giskyc[k] * ko;
                else o[41][3] = rt_gisky * ko;
            }
            o[42][0] = (float)rt_gichr;
            o[42][1] = rt_gicm;
            o[42][2] = (float)(rt_gicr < 0 ? 0 : rt_gicr > 16 ? 16 : rt_gicr);
            o[42][3] = (float)((rt_giyoung & 0xFFFF) | (rt_giyoung ? rt_since_cut << 16 : 0));   /* (rt13b) RTGC.w: the young-history denoise ($RG_RT_GI_YOUNG; 0 off) */
            rt_gi_recv++;
        }
    }
    /* (rt9) motion vectors of moving receivers (docs/RAYTRACING.md "RT9"): a character part's previous
     * present's object rows and bones (by mesh id and its occurrence among this present's character
     * receivers), so nr_draw.hlsl reprojects its history from where the same surface point was and the
     * character gets its AO and soft shadow back.  $RG_RT_MV=bits[,tol fraction[,tol units[,AO rays[,least
     * weight]]]]: bit 0 on (0 = rt8: no AO, hard shadow on characters), bit 1 the quad average of the noisy
     * terms, bit 2 the characters' AO rays see the characters too, bit 3 (measurement: the reference of
     * tools/rt/rt_ghost.py) every receiver traces RTN.z AO rays, bit 4 the history clamped to the quad's current
     * samples, bit 5 white-noise samples; default (rt9b) 51,0.01,1,4,0.1 (rt9's tuning: 3,..,2); $RG_RT_CHRPAT=1
     * = rt8, =0 = rt7.
     * Returns true when rt_mvb holds the previous bones (bound as b3). */
    struct RtMvEnt { uint64_t pres; bool sk; float w[4][4]; float b[256][4]; };
    std::unordered_map<uint64_t, RtMvEnt> rt_mvm;
    std::unordered_map<uint32_t, uint32_t> rt_mvocc;
    uint64_t rt_mvocc_p = ~0ull;
    float rt_mvb[256][4];
    int rt_mvmode = -1;
    float rt_mvp[4] = { 0.01f, 1.0f, 4.0f, 0.1f };
    float rt_mvclamp = 0.05f;   /* ($RG_RT_MV_CLAMP: the history clamp's margin, bit 4) */
    int rt_mvsr = 1;            /* ($RG_RT_MV_RAYS: a moving character part's shadow rays per pixel) */
    uint64_t rt_mvst[3] = {};   /* moving receivers drawn: with the previous pose, without (first present), skinned */
    bool rt_mv_rows(const gpu_nr_draw *d, float o[RT_CB_ROWS][4])
    {
        if (rt_mvmode < 0) {
            rt_mvmode = 51;
            const char *e = getenv("RG_RT_MV");
            if (e && *e) {
                float v[4] = { rt_mvp[0], rt_mvp[1], rt_mvp[2], rt_mvp[3] };
                int b = 51;
                sscanf(e, "%d,%f,%f,%f,%f", &b, &v[0], &v[1], &v[2], &v[3]);
                rt_mvmode = b;
                memcpy(rt_mvp, v, sizeof v);
            }
            if ((e = getenv("RG_RT_MV_CLAMP")) && *e) rt_mvclamp = (float)atof(e);
            if ((e = getenv("RG_RT_MV_RAYS")) && *e) rt_mvsr = atoi(e);
            const char *c = getenv("RG_RT_CHRPAT");
            if (c && (c[0] == '0' || c[0] == '1')) rt_mvmode = 0;
        }
        if (!rt_rchr && (rt_mvmode & 8)) { o[34][3] = 8.0f; memcpy(o[35], rt_mvp, sizeof rt_mvp); }   /* (measurement: every receiver RTN.z AO rays) */
        if (!rt_rchr || !(rt_mvmode & 1) || !rt_filt || !rt_hist_ok) return false;
        if (rt_mvocc_p != rt_npres) {
            rt_mvocc.clear();
            rt_mvocc_p = rt_npres;
            for (auto it = rt_mvm.begin(); it != rt_mvm.end();) it = it->second.pres + 8 < rt_npres ? rt_mvm.erase(it) : std::next(it);
        }
        const uint64_t key = ((uint64_t)d->mesh.id << 32) | rt_mvocc[d->mesh.id]++;
        const bool sk = d->nbones_rows > 0;
        bool pb = false;
        o[34][0] = 1.0f;
        o[34][3] = (float)(rt_mvmode & 63);
        memcpy(o[35], rt_mvp, sizeof rt_mvp);
        o[36][0] = rt_mvclamp;
        o[36][1] = (float)rt_mvsr;
        auto it = rt_mvm.find(key);
        if (it != rt_mvm.end() && it->second.pres + 1 == rt_npres && it->second.sk == sk) {
            memcpy(o[30], it->second.w, sizeof it->second.w);
            if (sk) { memcpy(rt_mvb, it->second.b, sizeof rt_mvb); o[34][1] = 1.0f; pb = true; }
            rt_mvst[0]++;
        } else {
            memcpy(o[30], d->rt, 4 * 16);
            o[34][2] = 1.0f;   /* (no previous pose: no history) */
            rt_mvst[1]++;
        }
        if (sk) rt_mvst[2]++;
        if (it == rt_mvm.end() || it->second.pres != rt_npres) {
            RtMvEnt &e = rt_mvm[key];
            e.pres = rt_npres;
            e.sk = sk;
            memcpy(e.w, d->rt, sizeof e.w);
            if (sk) memcpy(e.b, d->bones, sizeof e.b);
        }
        return pb;
    }

    /* (gfxperf7, measurement) RG_VK_DRAWLOG=FILE: one line per recorded native draw with hashes of
     * everything the host hands the GPU for it (constants, bones, mesh / immediate vertices, the
     * texture's decode key and constants, pipeline key without its pointer, viewport / scissor), to
     * compare two exes draw by draw (docs/NATIVE-RENDER.md "GPU throughput 6") */
    FILE *drawlog_f = []() -> FILE * { const char *e = getenv("RG_VK_DRAWLOG"); return e && e[0] ? fopen(e, "w") : NULL; }();
    uint64_t drawlog_n = 0;
    static uint64_t dl_fnv(const void *p, size_t n, uint64_t h = 1469598103934665603ull)
    {
        const uint8_t *b = (const uint8_t *)p;
        for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
        return h;
    }
    static unsigned dl_csr()
    {
#if defined(__i386__) || defined(_M_IX86)
        unsigned short cw;
        __asm__ volatile("fnstcw %0" : "=m"(cw));   /* (i686: the x87 control word in the high half) */
        return _mm_getcsr() | ((unsigned)cw << 16);
#elif defined(__x86_64__) || defined(_M_X64)
        return _mm_getcsr();
#else
        return 0;
#endif
    }
    void drawlog(const GpuNrDraw &g, const GKey &k, const Target &ct, const Target *zt, bool zr, const float (*cbv)[4],
                 const NrTex *tx, VkImageView tview, bool clipgs, bool rtr)
    {
        const gpu_nr_draw *d = g.d;
        GKey kk = k;
        kk.p = NULL;
        const char *vs = k.p && k.p->vs ? k.p->vs->entry : "-", *ps = k.p && k.p->ps ? k.p->ps->entry : "-";
        const char *gs = k.p && k.p->gs ? k.p->gs->entry : "-";
        uint64_t hm = 0, hi = 0, hb = 0;
        if (!g.im && d) {
            if (d->mesh.vtx) hm = dl_fnv(d->mesh.vtx, (size_t)d->mesh.nvtx * 28);
            if (d->mesh.idx) hi = dl_fnv(d->mesh.idx, (size_t)d->mesh.nidx * 4);
            if (d->nbones_rows) hb = dl_fnv(d->bones, sizeof d->bones);
        } else if (g.im) {
            hm = dl_fnv(g.im, (size_t)g.nim * sizeof(GpuImVtx));
            if (g.nruns > 0) hi = dl_fnv(g.runs, (size_t)g.nruns * 8);
        }
        fprintf(drawlog_f, "%llu rt %d %dx%d f%u z %d%s im %u mesh %u nv %u ni %u cb %016llx bo %016llx vb %016llx ib %016llx "
                "key %016llx %s/%s/%s tex %d/%d snap %d h %016llx dk %016llx dcb %016llx rgba %d lin %d cl %d%d an %d rep %d tv %d "
                "vp %d %d sc %d %d %d %d clip %d rtr %d mx %08x\n",
                (unsigned long long)drawlog_n++, g.color_rt, ct.w, ct.h, (unsigned)ct.fmt, g.depth_rt, zr ? "r" : "", g.nim,
                d && !g.im ? d->mesh.id : 0u, d && !g.im ? d->mesh.nvtx : 0u, d && !g.im ? d->mesh.nidx : 0u,
                (unsigned long long)dl_fnv(cbv, sizeof(float) * 4 * 26), (unsigned long long)hb, (unsigned long long)hm,
                (unsigned long long)hi, (unsigned long long)dl_fnv(&kk, sizeof kk), vs, gs, ps, g.tme, g.tex_rt, g.tex_snap,
                (unsigned long long)(tx ? tx->h : 0), (unsigned long long)dl_fnv(g.dec_key, sizeof g.dec_key),
                (unsigned long long)dl_fnv(&g.dec_cb, sizeof g.dec_cb), g.dec_rgba != NULL, g.lin, g.clamp_u, g.clamp_v, g.aniso,
                g.rep != NULL, tview != VK_NULL_HANDLE, g.vp_w, g.vp_h, g.scissor.x0, g.scissor.y0, g.scissor.x1, g.scissor.y1,
                (int)clipgs, (int)rtr, dl_csr());
        /* RG_VK_DRAWLOG_RB=FROM:TO: for those draws also the texels of the decoded texture, the colour
         * target and an ordered depth target before the draw, read back (waits for the GPU) */
        static int rb0 = -2, rb1;
        if (rb0 == -2) { const char *e = getenv("RG_VK_DRAWLOG_RB"); if (!e || sscanf(e, "%d:%d", &rb0, &rb1) != 2) rb0 = -1; }
        const long long n = (long long)drawlog_n - 1;
        if (rb0 >= 0 && n >= rb0 && n <= rb1) {
            std::vector<uint32_t> px;
            uint64_t ht = 0, hc = 0, hz = 0;
            if (tx && tx->img.i && tx->tw > 0) {
                px.resize((size_t)tx->tw * tx->th);
                if (read_img(tx->img.i, 0, 0, tx->tw, tx->th, px.data()) >= 0) ht = dl_fnv(px.data(), px.size() * 4);
            }
            px.resize((size_t)ct.w * scale * ct.h * scale);
            if (read_img(ct.img, 0, 0, ct.w * scale, ct.h * scale, px.data()) >= 0) hc = dl_fnv(px.data(), px.size() * 4);
            if (zt && zr) {
                px.resize((size_t)zt->w * scale * zt->h * scale);
                if (read_img(zt->img, 0, 0, zt->w * scale, zt->h * scale, px.data()) >= 0) hz = dl_fnv(px.data(), px.size() * 4);
            }
            fprintf(drawlog_f, "  rb tex %016llx colour %016llx depth %016llx\n", (unsigned long long)ht, (unsigned long long)hc,
                    (unsigned long long)hz);
            /* the values themselves: constant rows, immediate vertices (bit patterns) */
            for (int r = 0; r < 26; r++) {
                const uint32_t *w = (const uint32_t *)cbv[r];
                fprintf(drawlog_f, "  cb%02d %08x %08x %08x %08x\n", r, w[0], w[1], w[2], w[3]);
            }
            for (uint32_t v = 0; g.im && v < g.nim && v < 64; v++) {
                const uint32_t *w = (const uint32_t *)&g.im[v];
                fprintf(drawlog_f, "  v%u %08x %08x %08x %08x %08x %08x %08x %08x\n", v, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
            }
        }
    }

    bool nr_draw(const GpuNrDraw &g) override
    {
        if (!nr_ok) return false;
        Target &ct = targets[g.color_rt];
        Target *zt = g.depth_rt >= 0 ? &targets[g.depth_rt] : NULL;
        /* (vkdirect) graphics.pipeline = direct: every draw's depth through the D32 attachment (an
         * ordered-colour draw, a state $RG_NR_DIRECT_KEEP keeps exact, takes the ordered depth view);
         * exact mode: the ordered view when the device has it */
        const bool zatt = vkd == 1 && g.direct_mode && !g.crov;
        if (vkd == 1) {
            vkd_now = g.direct_mode != 0;
            if (zt && zrov_ok && (zt->dsv != 0) != zatt && !zlay(*zt, zatt)) return false;
        }
        const bool zr = zt && !zt->dsv;
        const bool zd = zt && !zr && zatt;                              /* NR_ZDSV shaders */
        const bool dm = vkd == 1 && g.direct && g.im && !g.crov && !zr;   /* NR_DIRECT shaders */
        if (zr && (!sh_ps_nr_z.m || !zt->uv)) return false;
        /* (gfxperf9) $RG_VK_CLR: an ordered-view immediate draw through the colour attachment + local reads
         * (not when it samples the target itself: the attachment would be read as a texture) */
        const bool clr = clr_ok && g.crov && g.im && g.nim && ct.view && (zr ? sh_ps_nr_czl.m != VK_NULL_HANDLE : (sh_ps_nr_cl.m && !zt)) &&
                         !(g.tme && g.tex_rt == g.color_rt && !g.tex_snap);
        if (g.crov && (!g.im || !ct.uv || (zr ? !sh_ps_nr_cz.m : (!sh_ps_nr_c.m || zt)))) return false;
        const gpu_nr_draw *d = g.d;
        if (prof && !g.im && d && d->rt_frame && (!pf_frame || (int32_t)(d->rt_frame - pf_frame) > 0)) pf_frame = d->rt_frame;   /* (rtperf) */
        NrMeshBuf *mb = NULL;
        if (!g.im) {
            mb = nr_mesh_get(d->mesh);
            if (!mb) return false;
        } else if (!g.nim) {
            return false;
        }
        /* texture (may record a decode / copy: before the rendering instance) */
        VkImageView tview = VK_NULL_HANDLE;
        VkSampler tsmp = VK_NULL_HANDLE;
        NrTex *rtx = NULL;   /* ray tracing: an alpha-tested caster's texture (RT2b) */
        if (g.tme && g.tex_rt >= 0) {
            if (g.tex_snap) {
                if (g.tex_snap != 2) snapshot_rect(ct, g.tex_rect);   /* (2: the pass's snapshot, taken by an earlier draw: RG_NR_FBX) */
                tview = ct.snap_view;
            } else {
                tview = targets[g.tex_rt].view;
                if (zd && g.tex_rt == g.depth_rt) {
                    /* (vkdirect) the depth attachment as the texture: a copy (the ordered view's image
                     * could be read while written; an attachment cannot) */
                    const int zw_ = zt->w * scale, zh_ = zt->h * scale;
                    if (zsamp.w != zw_ || zsamp.h != zh_) {
                        img_defer(zsamp);
                        if (!image_raw(&zsamp.i, &zsamp.a, zw_, zh_, VK_FORMAT_D32_SFLOAT,
                                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false))
                            return false;
                        zsamp.fmt = VK_FORMAT_D32_SFLOAT; zsamp.w = zw_; zsamp.h = zh_;
                        zsamp.v = view_make(zsamp.i, zsamp.fmt, VK_IMAGE_ASPECT_DEPTH_BIT);
                    }
                    copy_img(zsamp.i, 0, 0, zt->img, 0, 0, zw_, zh_, true);
                    tview = zsamp.v;
                    n_vkd[6]++;
                }
            }
            if (!tview) return false;
            tsmp = smp_nr[g.lin ? 1 : 0][1][1];
            if (!g.im) tsmp = smp_nr[g.lin ? 1 : 0][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];   /* (tgt6) a mesh reading a work buffer's copy, RG_NR_TGT >= 4: its own wrap modes */
            if (!g.im && g.aniso > 1 && aniso_ok)   /* (tgt7) and the anisotropic sampler its decoded texture took */
                tsmp = smp_nr_an[g.aniso >= 16 ? 3 : g.aniso >= 8 ? 2 : g.aniso >= 4 ? 1 : 0][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
        } else if (g.tme) {
            uint64_t q0 = prof ? pts() : ~0ull;
            uint64_t nd0 = n_nr_tex;
            NrTex *tx = nr_tex_get(g);
            rtx = tx;
            if (prof && n_nr_tex != nd0)
                pev_add(PC_DECODE, q0, (double)(g.dec_rect.x1 - g.dec_rect.x0) * (g.dec_rect.y1 - g.dec_rect.y0));
            if (!tx) return false;
            tview = tx->img.v;
            tsmp = smp_nr[g.lin ? 1 : 0][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
            if (g.aniso > 1 && aniso_ok) {
                int a = g.aniso >= 16 ? 3 : g.aniso >= 8 ? 2 : g.aniso >= 4 ? 1 : 0;
                tsmp = smp_nr_an[a][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
            }
            if (g.rep && tx == nr_rep_last && smp_rep[0][0][0]) {
                /* an HD replacement: its mip chain (nr_rep_get) */
                int a = g.aniso >= 16 ? 3 : g.aniso >= 8 ? 2 : g.aniso >= 4 ? 1 : 0;
                VkSampler sa = g.aniso > 1 && aniso_ok ? smp_rep_an[a][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0] : VK_NULL_HANDLE;
                tsmp = sa ? sa : smp_rep[g.lin ? 1 : 0][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
            }
        }
        if (emi.any()) emi_draw(g, d, rtx);   /* (rt8) census / emitters */
        /* immediate vertices into the ring */
        RA vra = { VK_NULL_HANDLE, 0, NULL };
        if (g.im) {
            vra = ring_put(g.im, (VkDeviceSize)g.nim * sizeof(GpuImVtx), 16);
            if (!vra.p) return false;
        }
        /* constants */
        float cbv[26][4];
        memcpy(cbv, g.cb, sizeof cbv);
        {
            uint32_t zc = (uint32_t)(zt ? g.zfunc : GZ_OFF) | (zt && g.zwrite ? 16u : 0u);
            memcpy(&cbv[23][3], &zc, 4);
        }
        /* ray tracing (docs/RAYTRACING.md): a caster is collected; a receiver draws with the shadow term */
        emi_self = rtx && rtx->etex && rtx->etex->row;   /* (rt8) an emitter is not lit by the lights */
        const bool rtr = rt_on && !g.im && !g.crov && d && mb && d->rt_ok == GPU_NR_RT_MAGIC && rt_classify(g, d, mb, rtx);
        slots_clear();
        set_ubo(0, cbv, sizeof cbv);
        if (d->nbones_rows && !g.im) set_ubo(1, d->bones, sizeof d->bones);
        if (rtr) rt_hist_need(ct.w, ct.h);
        if (rtr) rt_gihr_need();   /* (rtnext) */
        if (rtr) {
            float rcb[RT_CB_ROWS][4];
            rt_cb(d, rcb);
            const bool mvb = rt_mv_rows(d, rcb);   /* (rt9) */
            if (((uint32_t)rcb[38][3] & 64u) && !(rcb[34][0] > 0.5f)) rt_gi_hr_take(rcb);   /* (rtnext: a map receiver's rows for the pass) */
            set_ubo(2, rcb, sizeof rcb);
            if (mvb) set_ubo(3, rt_mvb, sizeof rt_mvb);
            slots[B_T + 8].as = rt_pass_on ? rt_ptlas.as : rt_tlas.as;
            slots[B_T + 9].as = rt_pass_on ? rt_pctlas.as : rt_ctlas.as;
            if (rt_stat.b) set_buf(B_U + 6, rt_stat.b, 0, VK_WHOLE_SIZE);
            if (rt_hist_ok) { set_img(B_U + 7, rt_hst[rt_hcur].uv); set_img(B_U + 8, rt_hst[rt_hcur ^ 1].uv); }
            /* (rtnext) the half-resolution GI images (R32_UINT; without them the history's stand in, never read) */
            if (rt_gihr_ok) { set_img(B_U + 9, rt_gireq.uv); set_img(B_U + 10, rt_gismp.uv); }
            else if (rt_hist_ok) { set_img(B_U + 9, rt_hst[rt_hcur ^ 1].uv); set_img(B_U + 10, rt_hst[rt_hcur ^ 1].uv); }
        }
        if (tview) { set_img(B_T + 0, tview); set_smp(0, tsmp); }
        if (zr) set_img(B_U + 2, zt->uv);
        if (g.crov && !clr) set_img(B_U + 3, ct.uv);
        if (clr) set_img(B_T + 14, ct.view);   /* (gfxperf9) binding 30: the input attachment */
        /* pipeline */
        const Shader *ps = g.crov ? (zr ? &sh_ps_nr_cz : &sh_ps_nr_c) : zr ? &sh_ps_nr_z : &sh_ps_nr;
        if (dm) { ps = zd ? &sh_ps_nr_dzd : &sh_ps_nr_d; n_vkd[0]++; }   /* (vkdirect) */
        else if (zd) { ps = &sh_ps_nr_zd; n_vkd[5]++; }
        if (g.im && !g.crov && !zr && !clr && (zcull_vk > 0 || imlean_vk > 0)) {
            /* (lane imclear) RG_NR_ZCULL bit 1: no depth output (for an immediate the attachment's own depth is what
             * PS_nr_zd outputs); RG_NR_IMLEAN: the first lean variant whose compiled-out PS_FLAGS bits the draw has none of */
            static const uint32_t nri_off[5] = { 0x1C00D901u, 0x1C00D900u, 0x1C009900u, 0x1C00C100u, 0x1800D900u };
            const bool ze = zcull_vk > 0 && zd;
            if (ze) { ps = dm ? &sh_ps_nr_dze : &sh_ps_nr_ze; n_zcull_vk++; }
            if (imlean_vk > 0) {
                uint32_t fl;
                memcpy(&fl, &g.cb[23][0], 4);
                const int kd = ze ? (dm ? 5 : 4) : (dm ? 2 : 0) + (zd ? 1 : 0);
                for (int v = imlean_vk == 2 ? 2 : 0; v < 5; v++)
                    if (!(fl & nri_off[v]) && sh_ps_nri[v][kd].m) { ps = &sh_ps_nri[v][kd]; n_imlean_vk[v]++; break; }
            }
        }
        if (clr) ps = zr ? &sh_ps_nr_czl : &sh_ps_nr_cl;   /* (gfxperf9) */
        if (rtr) ps = zr ? &sh_ps_nr_zrt : &sh_ps_nr_rt;
        /* a mesh with the VU clipper (rows 24-25, nr_scene.c nr_clip_cb): GS_nr cuts its triangles */
        const bool clipgs = !g.im && gs_ok && g.cb[25][2] != 0.0f;
        GKey k = key0(rtr ? (clipgs ? prog_gs_rt(ps) : prog(&sh_vs_nr_rt, ps))
                          : clipgs ? prog_gs(ps) : prog(g.im ? &sh_vs_im : &sh_vs_nr, ps));
        k.vin = g.im ? 2 : 1;
        k.cf = g.crov && !clr ? VK_FORMAT_UNDEFINED : ct.fmt;   /* (gfxperf9: && !clr) */
        k.df = zt && !zr ? zt->fmt : VK_FORMAT_UNDEFINED;
        VkImageView dkeep = VK_NULL_HANDLE;   /* (vkdirect) */
        if (dkeep_on < 0) { const char *e = getenv("RG_VK_DKEEP"); dkeep_on = !(e && e[0] == '0'); }
        if (dkeep_on && zatt && !zt && in_rp && rp.noatt == 0 && rp.c == ct.view && rp.d && rp.d == rp_zatt &&
            rp.w == ct.w * scale && rp.h == ct.h * scale && !(g.tme && g.tex_rt >= 0 && targets[g.tex_rt].depth)) {
            dkeep = rp.d;
            k.df = VK_FORMAT_D32_SFLOAT;
            n_vkd[7]++;
        }
        if (dm) nr_blend_direct(k, g.abe, g.d_dst, g.d_op, g.d_src, g.cmask);   /* (vkdirect) */
        else nr_blend(k, g.abe, g.alpha_abcd, g.cmask);
        if (g.crov) { k.blend = 0; k.cmask = 0; }
        if (clr) k.cmask = 15;   /* (gfxperf9) the shader's bytes as they are (blend off) */
        k.cull = g.im ? 0 : (uint8_t)(g.cull >= 0 && g.cull <= 2 ? g.cull : 0);
        /* the rasterizer bias: with a depth attachment as D3D11; with depth in an ordered view
         * (no attachment) D3D11 still biases SV_Position.z as for a float buffer, which Vulkan
         * expresses with VK_EXT_depth_bias_control's float representation (without the
         * extension: no bias; docs/NATIVE-VULKAN.md "Depth bias") */
        k.bias = (g.im || !zt || (zr && !zrov_brep && !zrov_bias_att)) ? 0 : (int8_t)(zr ? zrov_units : nr_zbias);
        k.brep = zr && zrov_brep ? 1 : 0;
        VkImageView zbv = VK_NULL_HANDLE;
        if (zr && k.bias && !zrov_brep && !g.crov) {
            Img &zb = zbias_img[std::make_pair(ct.w * scale, ct.h * scale)];
            if (!zb.i && !img_make_depth(zb, ct.w * scale, ct.h * scale)) return false;
            zbv = zb.v;
            k.df = zbias_fmt;   /* zt / zw stay 0: never tested or written */
        } else if (zr && !zrov_brep) {
            k.bias = 0;
        }
        if (zt && !zr && g.zfunc != GZ_OFF) {
            static const uint8_t zf[4] = { VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_GREATER };
            k.zt = 1;
            k.zf = zf[g.zfunc & 3];
            k.zw = g.zwrite ? 1 : 0;
        }
        /* (rtperf, $RG_RT_ZPRE) a receiver on the depth attachment testing GEQUAL / GREATER with Z write: a depth-only pass first */
        VkPipeline ppz = VK_NULL_HANDLE;
        GKey kz = k;
        if (rt_zpre && (rt_zpre != 2 || rt_gi) && rtr && zt && !zr && !g.crov && !dm && k.zt && k.zw && (k.zf == VK_COMPARE_OP_GREATER_OR_EQUAL || k.zf == VK_COMPARE_OP_GREATER)) {
            kz.p = clipgs ? prog_gs_rt(&sh_ps_nr_rtzp) : prog(&sh_vs_nr_rt, &sh_ps_nr_rtzp);
            kz.blend = 0;
            kz.cmask = 0;
            ppz = gpipe(kz);
            if (ppz) {
                k.p = clipgs ? prog_gs_rt(&sh_ps_nr_rtez) : prog(&sh_vs_nr_rt, &sh_ps_nr_rtez);
                k.zf = VK_COMPARE_OP_EQUAL;
                k.zw = 0;
                rt_zpre_n++;
            }
        }
        VkPipeline pp = gpipe(k);
        if (!pp) return false;
        VkPipeline pp_sw = VK_NULL_HANDLE;
        if (g.im && g.nruns > 0) {
            GKey ks = k;
            if (dm) nr_blend_direct(ks, g.abe, g.d_dst_sw, g.d_op_sw, g.d_src, g.cmask);   /* (vkdirect) */
            else nr_blend(ks, g.abe, (g.alpha_abcd & ~0xFu) | ((g.alpha_abcd & 3u) << 2) | ((g.alpha_abcd >> 2) & 3u), g.cmask);
            if (g.crov) { ks.blend = 0; ks.cmask = 0; }
            if (clr) ks.cmask = 15;   /* (gfxperf9) */
            pp_sw = gpipe(ks);
        }
        /* (vkdirect) the direct pipeline's second draw (GpuNrDraw.d_pass2: AFAIL's failing pixels, or the
         * pixels with a blend factor above 1): its pipeline and constants, made before the instance begins
         * (a ring wrap submits) */
        VkPipeline pp2 = VK_NULL_HANDLE;
        RA cb2 = { VK_NULL_HANDLE, 0, NULL };
        if (dm && g.d_pass2 && g.nruns <= 0) {
            GKey k2 = k;
            nr_blend_direct(k2, g.abe, g.d_dst2, g.d_op2, g.d_src, g.d_cmask2);
            if (k2.zt) k2.zw = g.d_zwrite2 ? 1 : 0;
            pp2 = gpipe(k2);
            float cbw[26][4];
            memcpy(cbw, cbv, sizeof cbw);
            memcpy(&cbw[1][0], &g.d_fl2, 4);
            cb2 = ring_put(cbw, sizeof cbw, lim.minUniformBufferOffsetAlignment);
            if (!cb2.p) pp2 = VK_NULL_HANDLE;
        }
        /* the third draw (factor above 1, GpuNrDraw.d_pass3): + max(Cs * F - 1, 0), the part of the second
         * draw's source term the [0, 1] source clamp cut; no depth write */
        VkPipeline pp3 = VK_NULL_HANDLE;
        RA cb3 = { VK_NULL_HANDLE, 0, NULL };
        if (pp2 && g.d_pass3 && g.d_cmask3) {
            GKey k3 = k;
            nr_blend_direct(k3, g.abe, 1, 0, 0, g.d_cmask3);
            if (k3.zt) k3.zw = 0;
            pp3 = gpipe(k3);
            float cbw[26][4];
            memcpy(cbw, cbv, sizeof cbw);
            memcpy(&cbw[1][0], &g.d_fl3, 4);
            cb3 = ring_put(cbw, sizeof cbw, lim.minUniformBufferOffsetAlignment);
            if (!cb3.p) pp3 = VK_NULL_HANDLE;
        }
        int W = ct.w * scale, H = ct.h * scale;
        int sx0 = g.scissor.x0 * scale, sy0 = g.scissor.y0 * scale, sx1 = g.scissor.x1 * scale, sy1 = g.scissor.y1 * scale;
        if (sx0 < 0) sx0 = 0;
        if (sy0 < 0) sy0 = 0;
        if (sx1 > W) sx1 = W;
        if (sy1 > H) sy1 = H;
        if (sx1 <= sx0 || sy1 <= sy0) return true;   /* nothing inside the target */
        if (drawlog_f) drawlog(g, k, ct, zt, zr, cbv, rtx, tview, clipgs, rtr);   /* (gfxperf7, measurement: RG_VK_DRAWLOG) */
        rp_next_ct = g.color_rt;
        rp_next_crov = g.crov != 0 && !clr;   /* (gfxperf9: && !clr) */
        if (clr) begin_rp(ct.view, VK_NULL_HANDLE, W, H, 0);   /* (gfxperf9) the instance on the attachment (kept when it is the current one) */
        else if (g.crov) begin_rp(VK_NULL_HANDLE, VK_NULL_HANDLE, W, H, g.color_rt + 1);
        else begin_rp(ct.view, dkeep ? dkeep : zt && !zr ? zt->view : zbv, W, H, 0);
        rp_zatt = dkeep ? dkeep : zt && !zr && zt->fmt == VK_FORMAT_D32_SFLOAT ? zt->view : VK_NULL_HANDLE;   /* (vkdirect) */
        rp_next_ct = -1;
        clr_split.clear();   /* (gfxperf9) */
        if (clr) clr_plan(g);
        else if (clr_ok) clr_other();
        VkCommandBuffer c = subs[ci].cb;
        if (pp != bound_pipe) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pp); bound_pipe = pp; }
        push(k.p, VK_PIPELINE_BIND_POINT_GRAPHICS);
        st_n[ST_DRAW]++;
        set_vp_sc(g.vp_w * scale, g.vp_h * scale, sx0, sy0, sx1, sy1, W, H);
        uint64_t pq0 = prof ? pts() : ~0ull;
        if (!g.im) {
            VkDeviceSize o = 0;
            vkCmdBindVertexBuffers(c, 0, 1, &mb->vb.b, &o);
            vkCmdBindIndexBuffer(c, mb->ib.b, 0, VK_INDEX_TYPE_UINT32);
            if (ppz) {   /* (rtperf, $RG_RT_ZPRE) the depth-only pass, then the shading pass's pipeline */
                vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, ppz);
                push(kz.p, VK_PIPELINE_BIND_POINT_GRAPHICS);
                vkCmdDrawIndexed(c, mb->nidx, 1, 0, 0, 0);
                vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pp);
                bound_pipe = pp;
                push(k.p, VK_PIPELINE_BIND_POINT_GRAPHICS);
            }
            vkCmdDrawIndexed(c, mb->nidx, 1, 0, 0, 0);
        } else {
            vkCmdBindVertexBuffers(c, 0, 1, &vra.b, &vra.off);
            if (g.nruns > 0) {
                uint32_t at = 0;
                int cur = 0;
                for (int i = 0; i < g.nruns; i++) {
                    uint32_t e = g.runs[2 * i], sw = g.runs[2 * i + 1];
                    if (e > g.nim) e = g.nim;
                    if (e <= at) continue;
                    if ((int)sw != cur && pp_sw) {
                        VkPipeline np = sw ? pp_sw : pp;
                        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, np);
                        bound_pipe = np;
                        cur = (int)sw;
                    }
                    clr_draw(c, at, e);   /* (gfxperf9: vkCmdDraw(c, e - at, 1, at, 0) cut at the local-read splits) */
                    at = e;
                }
            } else {
                clr_draw(c, 0, g.nim);   /* (gfxperf9: vkCmdDraw(c, g.nim, 1, 0, 0) cut at the local-read splits) */
                if (dm && g.d_twice) { vkCmdDraw(c, g.nim, 1, 0, 0); n_vkd[2]++; }   /* (vkdirect) factor Ad / 255 twice */
                if (pp2) {
                    vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pp2);
                    bound_pipe = pp2;
                    set_buf(B_CB + 0, cb2.b, cb2.off, sizeof cbv);
                    push(k.p, VK_PIPELINE_BIND_POINT_GRAPHICS);
                    vkCmdDraw(c, g.nim, 1, 0, 0);
                    n_vkd[1]++;
                    if (pp3) {
                        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pp3);
                        bound_pipe = pp3;
                        set_buf(B_CB + 0, cb3.b, cb3.off, sizeof cbv);
                        push(k.p, VK_PIPELINE_BIND_POINT_GRAPHICS);
                        vkCmdDraw(c, g.nim, 1, 0, 0);
                        n_vkd[1]++;
                    }
                }
            }
        }
        if (prof) pev_add(rtr ? PC_RTR : PC_NR, pq0, (double)(g.scissor.x1 - g.scissor.x0) * (g.scissor.y1 - g.scissor.y0) * scale * scale);
        return true;
    }

    void kick() override { submit(); }

    /* ======================================================== early copies */
    int snap_copy(const uint32_t *runs, int nruns) override
    {
        int k = snap_next;
        if (!snapb[k].b && !buf_make(snapb[k], SNAP_BYTES, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 2)) return -1;
        uint32_t at = 0;
        std::vector<VkBufferCopy> cs;
        for (int i = 0; i < nruns; i++) {
            if (at + runs[2 * i + 1] > SNAP_BYTES) return -1;
            if ((runs[2 * i] | runs[2 * i + 1]) & 3u) return -1;
            cs.push_back(VkBufferCopy{ runs[2 * i], at, runs[2 * i + 1] });
            at += runs[2 * i + 1];
        }
        if (!cs.empty()) {   /* (gsm stage B) the runs through the store */
            /* (perf lane) the flush only when one of the runs' blocks has an unsent table entry (tr_runs_dirty) */
            spre_runs(runs, nruns);
            /* (perf lane) the runs' store words straight into the snapshot buffer: ONE compute barrier, then one
             * CS_store_read dispatch per run with no barrier between them (each reads the store and writes only its
             * own range of the snapshot), no copy.  The snapshot is read only by the host after the submission's
             * fence, so what follows needs only an execution dependency on the compute stage (the store's later
             * writers): an image-only compute write (post_op_cimg), the narrow barriers.  Stage B's version (a read
             * into st_out with a barrier before every dispatch, then pre_op + copy + post_op) put two GLOBAL barriers
             * around every early copy: town Vulkan +16.5k barriers, GPU +13 % (REPORT.md, source B).  emufinal r4's
             * mirror copy took the narrow transfer barriers (gfxperf6, $RG_VK_CBAR bit 8); with bit 8 off: as stage B */
            if (!(cbar_bits() & 8) || !gfxbar_bits()) {
                uint32_t o = 0;
                for (const VkBufferCopy &c : cs) {
                    if (!st_read_gpu((uint32_t)c.srcOffset / 4u, (uint32_t)c.size / 4u, o)) return -1;
                    o += (uint32_t)c.size;
                }
                VkBufferCopy one = { 0, 0, o };
                pre_op();
                vkCmdCopyBuffer(cb(), st_out.b, snapb[k].b, 1, &one);
                post_op();
            } else if (!st_read_runs(snapb[k], cs)) return -1;
        }
        snap_serial[k] = recording ? subs[ci].serial : serial_next - 1;
        snap_next = (k + 1) % SNAP_SLOTS;
        return k;
    }
    const uint8_t *snap_map(int slot) override
    {
        if (slot < 0 || !snapb[slot].b) return NULL;
        wait_serial(snap_serial[slot]);
        buf_inval(snapb[slot]);
        return snapb[slot].map;
    }
    void snap_unmap(int slot) override { (void)slot; }

    /* ======================================================== display */
    bool compose(const GpuDisplay &d)
    {
        int W = d.out_w * d.scale, H = d.out_h * d.scale;
        if (W <= 0 || H <= 0) return false;
        if (!disp.i || disp.w != W || disp.h != H) {
            if (in_rp && rp.c == disp.v) end_rp();
            img_defer(disp);
            if (!img_make(disp, W, H, VK_FORMAT_R8G8B8A8_UNORM,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, false))
                return false;
        }
        slots_clear();
        uint32_t u[8][4] = {};
        u[0][0] = (uint32_t)d.out_w; u[0][1] = (uint32_t)d.out_h; u[0][2] = (uint32_t)d.scale;
        u[0][3] = (uint32_t)(d.field & 1) | ((uint32_t)d.field_sel << 1);
        u[1][0] = (uint32_t)d.x0; u[1][1] = (uint32_t)d.y0;
        u[1][2] = (uint32_t)d.mmod | ((uint32_t)d.slbg << 1); u[1][3] = d.alp;
        u[2][0] = d.bg;
        if ((d.c[0].en && d.c[0].rt < 0) || (d.c[1].en && d.c[1].rt < 0)) spre();   /* (gsm stage B) circuits without a target read the store */
        set_buf(B_T + 12, st.b, 0, VK_WHOLE_SIZE);
        for (int i = 0; i < 2; i++) {
            const GpuCircuit &c = d.c[i];
            int mirror = c.rt < 0;
            u[3 + 2 * i][0] = (uint32_t)(c.en && c.w > 0 && c.h > 0) | ((uint32_t)mirror << 1);
            u[3 + 2 * i][1] = c.fbp; u[3 + 2 * i][2] = c.fbw ? c.fbw : 1;
            u[3 + 2 * i][3] = (uint32_t)c.psm;
            u[4 + 2 * i][0] = (c.dbx & 0xFFFF) | (c.dby << 16);
            u[4 + 2 * i][1] = (uint32_t)c.ox; u[4 + 2 * i][2] = (uint32_t)c.oy;
            u[4 + 2 * i][3] = ((uint32_t)c.w & 0xFFFF) | ((uint32_t)c.h << 16);
            u[7][i] = (uint32_t)(c.rt_scale > 0 ? c.rt_scale : 1);
            u[7][2 + i] = (uint32_t)c.af_hr;
            if (!mirror) set_img(B_T + 1 + i, targets[c.rt].view);
        }
        set_ubo(0, u, sizeof u);
        GKey k = key0(prog(&sh_vs_quad, &sh_ps_st_display));
        k.cf = VK_FORMAT_R8G8B8A8_UNORM;
        k.clamp = 1;
        return quad(k, disp.v, VK_NULL_HANDLE, W, H, W, H, 0, 0, W, H);
    }

    int display(const GpuDisplay &d, uint32_t *out) override
    {
        if (!out && !pres_ok) { ps_last = NULL; return -1; }   /* no presenter queue: the caller reads back */
        disp_q0 = prof ? pts() : ~0ull;
        if (!compose(d)) return -1;
        return out_frame(disp.i, disp.w, disp.h, out);
    }

    /* the composed frame (W x H of src, RGBA8) to the caller: read back now, read back one call
     * late (readback_lag), or left on the GPU for the presenter (out == NULL) */
    int out_frame(VkImage src, int W, int H, uint32_t *out)
    {
        if (!out) return share_out(src, W, H);
        if (lag) return read_lag(src, W, H, out);
        if (prof) disp_end((double)W * H);
        return read_img(src, 0, 0, W, H, out);
    }

    /* Lagged read-back (nr_d3d11.cpp readback_lag): queue the copy of this frame and return the
     * frame the previous read queued (same size), whose copy has long completed.  With none
     * queued (the first frame, a new size) this frame is returned now and stays queued, so the
     * next read returns it again. */
    int read_lag(VkImage src, int W, int H, uint32_t *out)
    {
        LagSlot &cur = lagq[lag_cur], &prev = lagq[lag_cur ^ 1];
        VkDeviceSize need = (VkDeviceSize)W * H * 4;
        if (!cur.b.b || cur.w != W || cur.h != H) {
            buf_defer(cur.b);
            cur.pending = false;
            if (!buf_make(cur.b, need, VK_BUFFER_USAGE_TRANSFER_DST_BIT, 2)) { cur.w = cur.h = 0; return -1; }
            cur.w = W; cur.h = H;
        }
        pre_op();
        VkBufferImageCopy c = {};
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.imageSubresource.layerCount = 1;
        c.imageExtent = { (uint32_t)W, (uint32_t)H, 1 };
        vkCmdCopyImageToBuffer(cb(), src, VK_IMAGE_LAYOUT_GENERAL, cur.b.b, 1, &c);
        post_op();
        if (prof) disp_end((double)W * H);
        cur.serial = subs[ci].serial;
        cur.pending = true;
        submit();
        lag_cur ^= 1;
        LagSlot &ret = prev.pending && prev.b.b && prev.w == W && prev.h == H ? prev : cur;
        wait_serial(ret.serial);
        buf_inval(ret.b);
        memcpy(out, ret.b.map, (size_t)need);
        prev.pending = false;
        return 0;
    }

    /* ---- zero-copy presentation ---- */
    static uint64_t h64(VkImage i)
    {
        uint64_t v = 0;
        memcpy(&v, &i, sizeof i);
        return v;
    }
    static int ps_acquire(void *arg)
    {
        PSlot *s = (PSlot *)arg;
        int e = 1;
        if (!s->st.compare_exchange_strong(e, 2)) return -1;   /* taken back by the backend */
        VkSemaphoreWaitInfo wi = { VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO };
        wi.semaphoreCount = 1;
        wi.pSemaphores = &s->be->tl;
        wi.pValues = &s->serial;
        if (vkWaitSemaphores(s->be->dev, &wi, 500000000ull) != VK_SUCCESS) {
            s->st.store(0);
            return -1;
        }
        return 0;
    }
    static void ps_release(void *arg) { ((PSlot *)arg)->st.store(0); }

    bool vk_present_device(gpu_vk_device *o) override
    {
        if (!pres_ok) return false;
        o->instance = (void *)inst;
        o->physical_device = (void *)pd;
        o->device = (void *)dev;
        o->queue_family = qf;
        return true;
    }
    void *shared_out() override { return ps_last; }

    int share_out(VkImage src, int W, int H)
    {
        ps_last = NULL;
        PSlot &s = ps[ps_cur];
        s.be = this;
        /* the slot back from the presenter: a frame it never took is taken back; one it is
         * drawing now is waited for (as D3D11's keyed mutex, 500 ms) */
        for (int spin = 0;; spin++) {
            int e = 1;
            if (s.st.compare_exchange_strong(e, 0) || e == 0) break;
            if (spin >= 5000) return -1;
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        if (!s.img.i || s.img.w < W || s.img.h < H) {
            /* grow (never shrink: a window resize does not reallocate every frame); the old image
             * may still be wrapped by the presenter's texture cache, freed 16 presents later */
            int nw = s.img.i && s.img.w > W ? s.img.w : W, nh = s.img.i && s.img.h > H ? s.img.h : H;
            if (s.img.i) {
                if (in_rp && rp.c == s.img.v) end_rp();
                ps_retired.push_back(Retired{ s.img, ps_count });
                s.img = Img();
            }
            if (!img_make(s.img, nw, nh, VK_FORMAT_R8G8B8A8_UNORM,
                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false))
                return -1;
        }
        pre_op();
        VkImageMemoryBarrier b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        b.srcAccessMask = 0;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;   /* the whole frame is written */
        b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = s.img.i;
        b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        b.subresourceRange.levelCount = 1;
        b.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        VkImageCopy c = {};
        c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
        c.extent = { (uint32_t)W, (uint32_t)H, 1 };
        vkCmdCopyImage(cb(), src, VK_IMAGE_LAYOUT_GENERAL, s.img.i, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        /* for the presenter's sampling (SDL's Vulkan renderer expects SHADER_READ_ONLY_OPTIMAL) */
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier(cb(), VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        post_op();
        if (prof) disp_end((double)W * H);
        s.serial = subs[ci].serial;
        submit();
        s.fr.image = h64(s.img.i);
        s.fr.img_w = (uint32_t)s.img.w;
        s.fr.img_h = (uint32_t)s.img.h;
        s.fr.acquire = ps_acquire;
        s.fr.release = ps_release;
        s.fr.arg = &s;
        s.st.store(1);
        ps_last = &s.fr;
        ps_cur ^= 1;
        ps_count++;
        for (size_t i = 0; i < ps_retired.size();)
            if (ps_retired[i].at + 16 <= ps_count) {
                img_defer(ps_retired[i].img);
                ps_retired.erase(ps_retired.begin() + (long)i);
            } else {
                i++;
            }
        return 0;
    }

    bool ensure_post(Img &t, int w, int h, VkFormat f)
    {
        if (t.i && t.w == w && t.h == h && t.fmt == f) return true;
        if (in_rp && rp.c == t.v) end_rp();
        img_defer(t);
        return img_make(t, w, h, f, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                        false);
    }
    void post_pass(const Shader &ps, VkImageView src, Img &dst, const float pf[4][4], const uint32_t pq[2][4])
    {
        slots_clear();
        uint8_t cbd[6 * 16];
        memcpy(cbd, pf, 64);
        memcpy(cbd + 64, pq, 32);
        set_ubo(0, cbd, sizeof cbd);
        set_img(B_T + 0, src);
        set_smp(0, smp_lin);
        GKey k = key0(prog(&sh_vs_quad, &ps));
        k.cf = dst.fmt;
        k.clamp = 1;
        quad(k, dst.v, VK_NULL_HANDLE, dst.w, dst.h, dst.w, dst.h, 0, 0, dst.w, dst.h);
    }
    bool resample(VkImageView &cur, int &cw, int &ch, int &slot, int tw, int th, int down, int up)
    {
        for (int axis = 0; axis < 2; axis++) {
            int sn = axis ? ch : cw, dn = axis ? th : tw;
            if (sn == dn || dn <= 0) continue;
            int filt = dn < sn ? down : up;
            int ow = axis ? cw : tw, oh = axis ? th : ch;
            Img &dst = post[slot];
            if (!ensure_post(dst, ow, oh, VK_FORMAT_R16G16B16A16_SFLOAT)) return false;
            float pf[4][4] = { { (float)cw, (float)ch, (float)ow, (float)oh } };
            uint32_t pq[2][4] = { { (uint32_t)axis, (uint32_t)filt, 0, 0 } };
            post_pass(sh_ps_resample, cur, dst, pf, pq);
            cur = dst.v; cw = ow; ch = oh; slot ^= 1;
        }
        return true;
    }
    int display_post(const GpuDisplay &d, const GpuPost &p, uint32_t *out) override
    {
        if (!out && !pres_ok) { ps_last = NULL; return -1; }
        if (!compose(d)) return -1;
        VkImageView cur = disp.v;
        int cw = disp.w, ch = disp.h, slot = 0;
        const VkFormat F16 = VK_FORMAT_R16G16B16A16_SFLOAT;
        if (!resample(cur, cw, ch, slot, p.ssaa_w, p.ssaa_h, p.downsample, p.downsample)) return -1;
        if (p.fxaa) {
            if (!ensure_post(post[slot], cw, ch, F16)) return -1;
            float pf[4][4] = { { (float)cw, (float)ch, 1.0f / (float)cw, 1.0f / (float)ch } };
            uint32_t pq[2][4] = {};
            post_pass(sh_ps_fxaa, cur, post[slot], pf, pq);
            cur = post[slot].v; slot ^= 1;
        }
        if (p.sharpen > 0.0f) {
            if (!ensure_post(post[slot], cw, ch, F16)) return -1;
            float pf[4][4] = { { (float)cw, (float)ch, p.sharpen, 0 } };
            uint32_t pq[2][4] = {};
            post_pass(sh_ps_sharpen, cur, post[slot], pf, pq);
            cur = post[slot].v; slot ^= 1;
        }
        if (!resample(cur, cw, ch, slot, p.final_w, p.final_h, p.downsample, p.upscale)) return -1;
        if (!ensure_post(post[2], cw, ch, VK_FORMAT_R8G8B8A8_UNORM)) return -1;
        {
            float g = p.gamma > 0.01f ? p.gamma : 1.0f;
            int lines = p.src_lines > 0 ? p.src_lines : ch;
            float lpp = (float)ch / (float)lines;
            float strength = lpp >= 2.0f ? 0.55f : (lpp > 1.0f ? 0.55f * (lpp - 1.0f) : 0.0f);
            float pf[4][4] = { { (float)cw, (float)ch, p.brightness, 1.0f / g }, { (float)lines, strength, 0, 0 } };
            uint32_t pq[2][4] = { { (uint32_t)p.output_filter, 0, 0, 0 } };
            post_pass(sh_ps_final, cur, post[2], pf, pq);
        }
        return out_frame(post[2].i, cw, ch, out);
    }

    void set_scale(int s) override
    {
        end_rp();
        rt_pool_free();
        scale = s;
        img_defer(disp);
    }
};

} /* namespace */

GpuBackend *gpu_backend_vulkan_create(const gpu_config *cfg, int scale, char *err, size_t cap)
{
    VkBackend *b = new VkBackend();
    if (!b->init(cfg, scale, err, cap)) {
        delete b;
        return NULL;
    }
    return b;
}

#endif /* RG_NATIVE_ONLY && RG_HAVE_VULKAN */
