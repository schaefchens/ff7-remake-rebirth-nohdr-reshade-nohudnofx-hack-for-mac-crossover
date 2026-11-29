// Experimental FF7 Remake / Rebirth compatibility loader for CrossOver/D3DMetal.
// Original work: tholtman1-del (MIT); see LICENSE.
// Revision 5: loaded through xinput1_3.dll before the executable starts.
// Original FFVIIHook is preserved byte for byte in FFVIIHook/xinput1_3.dll.
//
// Reports SDR display capabilities using CrossOver's original DXGI backend.
// D3DMetal host vtables and their C++ metadata are copied rather than modified.
//
// Build with FF7_REMAKE for the DirectX 11 Remake compatibility path.
// Env: nonempty W3HDRFIX_ALLOW_HDR permits HDR while keeping diagnostic logging.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <tlhelp32.h>
#include <initguid.h>
#include <dxgi1_6.h>

#ifdef FF7_REMAKE
#define GAME_NAME "Remake"
#define GAME_LOG_ENV "REMAKE_HDR_LOG"
#define GAME_LOG_FILE "\\remake-hdrfix.log"
#else
#define GAME_NAME "Rebirth"
#define GAME_LOG_ENV "REBIRTH_HDR_LOG"
#define GAME_LOG_FILE "\\rebirth-hdrfix.log"
#endif

static FILE *logf;
static CRITICAL_SECTION lock;
static int allowHdr;
static HMODULE self_module;

static void logmsg(const char *fmt, ...)
{
    if (!logf) return;
    va_list ap;
    va_start(ap, fmt);
    EnterCriticalSection(&lock);
    fprintf(logf, "[%lu] ", GetTickCount());
    vfprintf(logf, fmt, ap);
    fputc('\n', logf);
    fflush(logf);
    LeaveCriticalSection(&lock);
    va_end(ap);
}
#ifdef FF7_REMAKE
#include "crash_trace.h"
#endif

/* Remake diagnostic adaptation: hook actual game imports and returned interfaces.
   No replacement dxgi.dll, no forced swap-chain format or color-space conversion. */
typedef HRESULT (WINAPI *QI)(void *, REFIID, void **);
typedef HRESULT (WINAPI *Enum)(void *, UINT, void **);
typedef HRESULT (WINAPI *Factory)(REFIID, void **);
typedef HRESULT (WINAPI *Factory2)(UINT, REFIID, void **);
static SRWLOCK slots_lock = SRWLOCK_INIT;
static struct { void **vt; unsigned slot; void *original; } slots[512];
static unsigned slot_count;
static struct { void **source; void **table; unsigned length; } shadows[512];
static unsigned shadow_count;
/* Some D3DMetal COM vtables are in host memory. Wine VirtualProtect rejects
   those addresses (ERROR_INVALID_PARAMETER). Give each interface a writable
   copy of its table instead. Tables live until process exit so concurrent COM
   calls cannot use freed tables. Never write to the host implementation. */
static int shadow_interface(void *obj,unsigned length)
{
    void **current=*(void ***)obj,**source=current,**table=NULL;
    AcquireSRWLockExclusive(&slots_lock);
    for(unsigned i=0;i<shadow_count;i++)if(shadows[i].table==current){
        if(shadows[i].length>=length){ReleaseSRWLockExclusive(&slots_lock);return 1;}
        source=shadows[i].source;break;
    }
    for(unsigned i=0;i<shadow_count;i++)if(shadows[i].source==source&&shadows[i].length>=length){table=shadows[i].table;break;}
    if(!table&&shadow_count<512){
        /* D3DMetal's C++ virtual-inheritance metadata precedes the callable
           entries. The game uses an offset at table[-6] during device creation.
           Preserve the prefix along with the interface methods. */
        const unsigned prefix=32;
        void **storage=VirtualAlloc(NULL,(length+prefix)*sizeof(void *),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(storage){table=storage+prefix;memcpy(storage,source-prefix,(length+prefix)*sizeof(void *));shadows[shadow_count].source=source;
            shadows[shadow_count].table=table;shadows[shadow_count++].length=length;
            logmsg("Shadow vtable: source=%p table=%p methods=%u",source,table,length);}
    }
    if(table)InterlockedExchangePointer((PVOID volatile *)obj,table);
    ReleaseSRWLockExclusive(&slots_lock);return table!=NULL;
}
static void *original(void *obj, unsigned slot)
{
    void **vt = *(void ***)obj; void *p = NULL;
    AcquireSRWLockShared(&slots_lock);
    for (unsigned i=0;i<slot_count;i++) if (slots[i].vt==vt && slots[i].slot==slot) {p=slots[i].original; break;}
    if(!p)p=vt[slot];
    ReleaseSRWLockShared(&slots_lock); return p;
}
static void patch(void *obj, unsigned slot, void *hook)
{
    void **vt=*(void ***)obj; DWORD old, ignored;
    AcquireSRWLockExclusive(&slots_lock);
    if (vt[slot]!=hook && slot_count<512) {
        if(!VirtualProtect(&vt[slot],sizeof(void *),PAGE_READWRITE,&old)) {
            logmsg("Vtable patch FAILED: object=%p table=%p slot=%u err=%lu",obj,vt,slot,GetLastError());
            ReleaseSRWLockExclusive(&slots_lock);return;
        }
        slots[slot_count].vt=vt; slots[slot_count].slot=slot; slots[slot_count++].original=vt[slot];
        InterlockedExchangePointer((PVOID volatile *)&vt[slot],hook);
        VirtualProtect(&vt[slot],sizeof(void *),old,&ignored);
        logmsg("Vtable patched: object=%p table=%p slot=%u",obj,vt,slot);
    }
    ReleaseSRWLockExclusive(&slots_lock);
}
static void hook_interface(void *p, REFIID iid);
static HRESULT WINAPI hkQI(void *p, REFIID iid, void **out)
{
    QI f=(QI)original(p,0); if(!f) return E_FAIL;
    HRESULT hr=f(p,iid,out); if(SUCCEEDED(hr)&&out&&*out) hook_interface(*out,iid); return hr;
}
static HRESULT WINAPI hkEnumAdapter(void *p,UINT i,void **out)
{
    Enum f=(Enum)original(p,7); if(!f)return E_FAIL; HRESULT hr=f(p,i,out);
    if(SUCCEEDED(hr)&&out&&*out) {logmsg("EnumAdapters(%u)",i); hook_interface(*out,&IID_IDXGIAdapter);} return hr;
}
static HRESULT WINAPI hkEnumAdapter1(void *p,UINT i,void **out)
{
    Enum f=(Enum)original(p,12); if(!f)return E_FAIL; HRESULT hr=f(p,i,out);
    if(SUCCEEDED(hr)&&out&&*out) {logmsg("EnumAdapters1(%u)",i); hook_interface(*out,&IID_IDXGIAdapter1);} return hr;
}
static HRESULT WINAPI hkEnumOutput(void *p,UINT i,void **out)
{
    Enum f=(Enum)original(p,7); if(!f)return E_FAIL; HRESULT hr=f(p,i,out);
    if(SUCCEEDED(hr)&&out&&*out) {logmsg("EnumOutputs(%u)",i); hook_interface(*out,&IID_IDXGIOutput);} return hr;
}
static HRESULT WINAPI hkLuid(void *p,LUID luid,REFIID iid,void **out)
{
    typedef HRESULT(WINAPI *F)(void *,LUID,REFIID,void **); F f=(F)original(p,26); if(!f)return E_FAIL;
    HRESULT hr=f(p,luid,iid,out); if(SUCCEEDED(hr)&&out&&*out){logmsg("EnumAdapterByLuid");hook_interface(*out,iid);} return hr;
}
static HRESULT WINAPI hkPreference(void *p,UINT i,DXGI_GPU_PREFERENCE pref,REFIID iid,void **out)
{
    typedef HRESULT(WINAPI *F)(void *,UINT,DXGI_GPU_PREFERENCE,REFIID,void **); F f=(F)original(p,29); if(!f)return E_FAIL;
    HRESULT hr=f(p,i,pref,iid,out); if(SUCCEEDED(hr)&&out&&*out){logmsg("EnumAdapterByGpuPreference(%u)",i);hook_interface(*out,iid);} return hr;
}
static HRESULT WINAPI hkDesc(void *p,DXGI_OUTPUT_DESC1 *d)
{
    typedef HRESULT(WINAPI *F)(void *,DXGI_OUTPUT_DESC1 *); F f=(F)original(p,27); if(!f)return E_FAIL;
    HRESULT hr=f(p,d); if(SUCCEEDED(hr)&&d){logmsg("GetDesc1: space=%u bits=%u maxLum=%.1f",d->ColorSpace,d->BitsPerColor,d->MaxLuminance);
        if(!allowHdr){d->ColorSpace=DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;d->BitsPerColor=8;logmsg("GetDesc1: reported SDR");}}
    return hr;
}
static HRESULT WINAPI hkCheck(void *p,DXGI_COLOR_SPACE_TYPE cs,UINT *support)
{
    typedef HRESULT(WINAPI *F)(void *,DXGI_COLOR_SPACE_TYPE,UINT *); F f=(F)original(p,37);if(!f)return E_FAIL;
    HRESULT hr=f(p,cs,support);if(SUCCEEDED(hr)&&support){UINT old=*support;
        if(!allowHdr&&(cs==DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020||cs==DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709))*support=0;
        logmsg("CheckColorSpaceSupport: space=%u support=%u -> %u",cs,old,*support);}return hr;
}
static HRESULT WINAPI hkSet(void *p,DXGI_COLOR_SPACE_TYPE cs)
{
    typedef HRESULT(WINAPI *F)(void *,DXGI_COLOR_SPACE_TYPE);F f=(F)original(p,38);if(!f)return E_FAIL;
    HRESULT hr=f(p,cs);logmsg("SetColorSpace1: requested=%u hr=0x%08lx%s",cs,(unsigned long)hr,SUCCEEDED(hr)&&cs==0?" (SDR accepted)":"");return hr;
}
static HRESULT WINAPI hkResize(void *p,UINT count,UINT w,UINT h,DXGI_FORMAT fmt,UINT flags)
{
    typedef HRESULT(WINAPI *F)(void *,UINT,UINT,UINT,DXGI_FORMAT,UINT);F f=(F)original(p,13);if(!f)return E_FAIL;
    HRESULT hr=f(p,count,w,h,fmt,flags);logmsg("ResizeBuffers: %ux%u format=%u hr=0x%08lx",w,h,fmt,(unsigned long)hr);return hr;
}
static HRESULT WINAPI hkContaining(void *p,void **out)
{
    typedef HRESULT(WINAPI *F)(void *,void **);F f=(F)original(p,15);if(!f)return E_FAIL;
    HRESULT hr=f(p,out);if(SUCCEEDED(hr)&&out&&*out){logmsg("GetContainingOutput");hook_interface(*out,&IID_IDXGIOutput);}return hr;
}
static HRESULT WINAPI hkSwap(void *p,IUnknown *dev,DXGI_SWAP_CHAIN_DESC *d,void **out)
{
    typedef HRESULT(WINAPI *F)(void *,IUnknown *,DXGI_SWAP_CHAIN_DESC *,void **);F f=(F)original(p,10);if(!f)return E_FAIL;
    HRESULT hr=f(p,dev,d,out);logmsg("CreateSwapChain: format=%u hr=0x%08lx",d?d->BufferDesc.Format:0,(unsigned long)hr);
    if(SUCCEEDED(hr)&&out&&*out)hook_interface(*out,&IID_IDXGISwapChain);return hr;
}
static HRESULT WINAPI hkHwnd(void *p,IUnknown *dev,HWND hwnd,const DXGI_SWAP_CHAIN_DESC1 *d,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fs,IDXGIOutput *o,void **out)
{
    typedef HRESULT(WINAPI *F)(void *,IUnknown *,HWND,const DXGI_SWAP_CHAIN_DESC1 *,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *,IDXGIOutput *,void **);F f=(F)original(p,15);if(!f)return E_FAIL;
    HRESULT hr=f(p,dev,hwnd,d,fs,o,out);logmsg("CreateSwapChainForHwnd: format=%u hr=0x%08lx",d?d->Format:0,(unsigned long)hr);
    if(SUCCEEDED(hr)&&out&&*out)hook_interface(*out,&IID_IDXGISwapChain1);return hr;
}
#define IS(x) IsEqualGUID(iid,&IID_##x)
static void hook_interface(void *p,REFIID iid)
{
    logmsg("Hook interface: object=%p iid=%08lx-%04x-%04x",p,(unsigned long)iid->Data1,iid->Data2,iid->Data3);
    unsigned length=IS(IDXGIFactory7)?32:IS(IDXGIFactory6)?30:IS(IDXGIFactory5)?29:IS(IDXGIFactory4)?28:IS(IDXGIFactory3)?26:IS(IDXGIFactory2)?25:IS(IDXGIFactory1)?14:IS(IDXGIFactory)?12:
        IS(IDXGIAdapter4)?19:IS(IDXGIAdapter3)?18:IS(IDXGIAdapter2)?12:IS(IDXGIAdapter1)?11:IS(IDXGIAdapter)?10:
        IS(IDXGIOutput6)?29:IS(IDXGIOutput5)?27:IS(IDXGIOutput4)?26:IS(IDXGIOutput3)?25:IS(IDXGIOutput2)?24:IS(IDXGIOutput1)?23:IS(IDXGIOutput)?19:
        IS(IDXGISwapChain4)?41:IS(IDXGISwapChain3)?40:IS(IDXGISwapChain2)?36:IS(IDXGISwapChain1)?29:IS(IDXGISwapChain)?18:0;
    if(!length||!shadow_interface(p,length))return;
    int f=IS(IDXGIFactory6)||IS(IDXGIFactory7)?6:IS(IDXGIFactory4)||IS(IDXGIFactory5)?4:IS(IDXGIFactory2)||IS(IDXGIFactory3)?2:IS(IDXGIFactory1)?1:IS(IDXGIFactory)?0:-1;
    if(f>=0){patch(p,0,hkQI);patch(p,7,hkEnumAdapter);patch(p,10,hkSwap);if(f>=1)patch(p,12,hkEnumAdapter1);if(f>=2)patch(p,15,hkHwnd);if(f>=4)patch(p,26,hkLuid);if(f>=6)patch(p,29,hkPreference);return;}
    if(IS(IDXGIAdapter)||IS(IDXGIAdapter1)||IS(IDXGIAdapter2)||IS(IDXGIAdapter3)||IS(IDXGIAdapter4)){patch(p,0,hkQI);patch(p,7,hkEnumOutput);return;}
    if(IS(IDXGIOutput)||IS(IDXGIOutput1)||IS(IDXGIOutput2)||IS(IDXGIOutput3)||IS(IDXGIOutput4)||IS(IDXGIOutput5)||IS(IDXGIOutput6)){patch(p,0,hkQI);if(IS(IDXGIOutput6)){patch(p,27,hkDesc);logmsg("Output6 hook installed");}return;}
    if(IS(IDXGISwapChain)||IS(IDXGISwapChain1)||IS(IDXGISwapChain2)||IS(IDXGISwapChain3)||IS(IDXGISwapChain4)){patch(p,0,hkQI);patch(p,13,hkResize);patch(p,15,hkContaining);if(IS(IDXGISwapChain3)||IS(IDXGISwapChain4)){patch(p,37,hkCheck);patch(p,38,hkSet);logmsg("SwapChain3+ hooks installed");}}
}
#undef IS
/* ShaderToggler Advanced queries XInput from its DLL_PROCESS_ATTACH callback.
   Wine's first XInputGetState starts a worker thread and waits for it; that
   worker cannot finish while the calling thread holds the DLL loader lock.
   A factory call runs outside DllMain, before ReShade loads the add-on. */
static INIT_ONCE controller_once=INIT_ONCE_STATIC_INIT;
static HMODULE reshade_module;
#include "reshade_lifetime.h"
#ifdef FF7_REMAKE
#include "reshade_d3d11.h"
#include "reshade_d3d11_cleanup.h"
#endif
static BOOL CALLBACK prepare_shader_toggler(PINIT_ONCE once,void *parameter,void **context)
{
    (void)once;(void)parameter;(void)context;
    WCHAR path[MAX_PATH];DWORD n=GetModuleFileNameW(NULL,path,MAX_PATH);
    if(!n||n>=MAX_PATH-32)return TRUE;
    WCHAR *slash=wcsrchr(path,L'\\');if(!slash)return TRUE;
    wcscpy(slash+1,L"ShaderToggler.addon64");
    if(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES)return TRUE;
    HMODULE input=LoadLibraryExW(L"xinput1_4.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    typedef DWORD(WINAPI *GetState)(DWORD,void *);
    GetState state=input?(GetState)GetProcAddress(input,"XInputGetState"):NULL;
    if(state){unsigned char buffer[32]={0};DWORD result=state(0,buffer);
        logmsg("ShaderToggler compatibility: controller preinitialization complete (status=%lu)",result);}
    else logmsg("ShaderToggler compatibility: XInput initialization unavailable (error=%lu)",GetLastError());
    /* Rebirth loads D3D12 dynamically. Load it before ReShade so the latter
       installs its hooks immediately, instead of from a DLL notification. */
    HMODULE d3d12=LoadLibraryExW(L"d3d12.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    logmsg("ShaderToggler compatibility: D3D12 preloaded (%p)",d3d12);
    wcscpy(slash+1,L"ReShade64.dll");
    reshade_module=LoadLibraryExW(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    logmsg("ShaderToggler compatibility: ReShade loaded (%p, error=%lu)",reshade_module,reshade_module?0:GetLastError());
    BOOL compatible=!reshade_module||repair_reshade_lifetime(reshade_module);
#ifdef FF7_REMAKE
    if(reshade_module&&compatible)
        compatible=repair_reshade_d3d11(reshade_module)&&repair_reshade_d3d11_cleanup(reshade_module);
#endif
    if(!compatible){
        logmsg("ReShade compatibility setup failed; stopping before device creation");
        ExitProcess(202);
    }
    return TRUE;
}
static FARPROC dxgi_proc(const char *name){
    InitOnceExecuteOnce(&controller_once,prepare_shader_toggler,NULL,NULL);
    if(reshade_module)return GetProcAddress(reshade_module,name);
    HMODULE m=GetModuleHandleA("dxgi.dll");if(!m)m=LoadLibraryA("dxgi.dll");
    return m?GetProcAddress(m,name):NULL;
}
HRESULT WINAPI make0(REFIID iid,void **out){Factory f=(Factory)dxgi_proc("CreateDXGIFactory");if(!f)return E_FAIL;HRESULT hr=f(iid,out);logmsg("CreateDXGIFactory: hr=0x%08lx",(unsigned long)hr);if(SUCCEEDED(hr)&&out&&*out)hook_interface(*out,iid);return hr;}
HRESULT WINAPI make1(REFIID iid,void **out){Factory f=(Factory)dxgi_proc("CreateDXGIFactory1");if(!f)return E_FAIL;HRESULT hr=f(iid,out);logmsg("CreateDXGIFactory1: hr=0x%08lx",(unsigned long)hr);if(SUCCEEDED(hr)&&out&&*out)hook_interface(*out,iid);return hr;}
HRESULT WINAPI make2(UINT flags,REFIID iid,void **out){Factory2 f=(Factory2)dxgi_proc("CreateDXGIFactory2");if(!f)return E_FAIL;HRESULT hr=f(flags,iid,out);logmsg("CreateDXGIFactory2: hr=0x%08lx",(unsigned long)hr);if(SUCCEEDED(hr)&&out&&*out)hook_interface(*out,iid);return hr;}
static FARPROC factory_hook(const char *n){if(!strcmp(n,"CreateDXGIFactory"))return (FARPROC)make0;if(!strcmp(n,"CreateDXGIFactory1"))return (FARPROC)make1;if(!strcmp(n,"CreateDXGIFactory2"))return (FARPROC)make2;return NULL;}
static FARPROC WINAPI hkGetProc(HMODULE m,LPCSTR n)
{
    FARPROC p=GetProcAddress(m,n);if(p&&(ULONG_PTR)n>0xffff&&m==GetModuleHandleA("dxgi.dll")){FARPROC h=factory_hook(n);if(h){logmsg("GetProcAddress intercepted: %s",n);return h;}}return p;
}
/* Only patch normal import tables of the game executable and DLLs in its directory.
   The DLL's own imports and Wine/system modules are deliberately excluded. */
static void patch_imports(HMODULE m)
{
    if(!m||m==self_module)return; BYTE *b=(BYTE *)m;IMAGE_DOS_HEADER *dos=(void *)b;
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE)return;IMAGE_NT_HEADERS64 *nt=(void *)(b+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return;
    DWORD r=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;if(!r)return;
    IMAGE_IMPORT_DESCRIPTOR *d=(void *)(b+r);
    for(;d->Name;d++){
        const char *dll=(char *)(b+d->Name);int isdxgi=!_stricmp(dll,"dxgi.dll");int iskernel=!_stricmp(dll,"kernel32.dll")||!_stricmp(dll,"kernelbase.dll")||!_strnicmp(dll,"api-ms-win-core-libraryloader",28);
        if((!isdxgi&&!iskernel)||!d->OriginalFirstThunk||!d->FirstThunk)continue;
        IMAGE_THUNK_DATA64 *names=(void *)(b+d->OriginalFirstThunk),*iat=(void *)(b+d->FirstThunk);
        for(;names->u1.AddressOfData;names++,iat++){
            if(IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal))continue;
            const char *n=(char *)((IMAGE_IMPORT_BY_NAME *)(b+names->u1.AddressOfData))->Name;
            FARPROC hook=isdxgi?factory_hook(n):!strcmp(n,"GetProcAddress")?(FARPROC)hkGetProc:NULL;
            if(hook&&iat->u1.Function!=(ULONGLONG)(ULONG_PTR)hook){DWORD old,ignored;
                if(VirtualProtect(&iat->u1.Function,sizeof(void *),PAGE_READWRITE,&old)){
                    InterlockedExchangePointer((PVOID volatile *)&iat->u1.Function,(void *)hook);
                    VirtualProtect(&iat->u1.Function,sizeof(void *),old,&ignored);logmsg("IAT patched: %s (module %p)",n,m);}}
        }
    }
}
static DWORD WINAPI worker(LPVOID unused)
{
    (void)unused;char dir[MAX_PATH];DWORD n=GetModuleFileNameA(NULL,dir,sizeof(dir));if(!n||n>=sizeof(dir))return 0;char *slash=strrchr(dir,'\\');if(!slash)return 0;slash[1]=0;size_t len=strlen(dir);
    for(unsigned i=0;i<120;i++){
        HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());
        if(snap!=INVALID_HANDLE_VALUE){MODULEENTRY32 e;memset(&e,0,sizeof(e));e.dwSize=sizeof(e);if(Module32First(snap,&e))do{
            if(!_strnicmp(e.szExePath,dir,len) && _stricmp(e.szModule,"xinput1_3.dll") && _stricmp(e.szModule,"D3D12Core.dll") && _stricmp(e.szModule,"d3d12SDKLayers.dll") && _stricmp(e.szModule,"dstorage.dll") && _stricmp(e.szModule,"dstoragecore.dll")) {
                HMODULE held=NULL;
                if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCSTR)e.hModule,&held)){patch_imports(held);FreeLibrary(held);}
            }
        }while(Module32Next(snap,&e));CloseHandle(snap);}Sleep(250);
    }logmsg("Module scan finished");return 0;
}
BOOL WINAPI DllMain(HINSTANCE inst,DWORD reason,LPVOID reserved)
{
    (void)reserved;if(reason==DLL_PROCESS_ATTACH){self_module=inst;DisableThreadLibraryCalls(inst);InitializeCriticalSection(&lock);
        char path[MAX_PATH];DWORD n=GetEnvironmentVariableA(GAME_LOG_ENV,path,MAX_PATH);
        if(n&&n<MAX_PATH)logf=fopen(path,"w");
        else {n=GetEnvironmentVariableA("USERPROFILE",path,MAX_PATH);if(n&&n<MAX_PATH-32){strcat(path,GAME_LOG_FILE);logf=fopen(path,"w");}}
        allowHdr=GetEnvironmentVariableA("W3HDRFIX_ALLOW_HDR",NULL,0)>0;
        logmsg("FF7 " GAME_NAME " NoHDR v5 loaded, pid=%lu (%s)",GetCurrentProcessId(),allowHdr?"diagnostic only":"SDR capability filter");
#ifdef FF7_REMAKE
        crash_trace_handler=AddVectoredExceptionHandler(1,trace_remake_fault);
        logmsg("Remake cleanup exception tracing enabled");
#endif
        /* Patch already resolved main executable imports before returning from attach. */
        patch_imports(GetModuleHandleA(NULL));HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t);
#ifdef FF7_REMAKE
    }else if(reason==DLL_PROCESS_DETACH&&crash_trace_handler){
        RemoveVectoredExceptionHandler(crash_trace_handler);crash_trace_handler=NULL;
#endif
    }return TRUE;
}
