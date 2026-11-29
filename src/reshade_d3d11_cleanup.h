/* D3DMetal may destroy a D3D11 child's private-data tracker from a native Metal
 * completion thread. Running Windows heap/add-on code there wedges Wine's heap
 * lock. Only the tracker's final Release is deferred to a Windows worker.
 * Resource handles passed to D3D11 destroy events are opaque, never dereferenced.
 * ReShade's original callback and destructor still run, including map cleanup.
 */
typedef ULONG (WINAPI *TrackerRelease)(void *);
static struct {
    DWORD slot,entry,fingerprint;
    void **table;
    TrackerRelease release;
} cleanup_trackers[]={
    {0x41bf68,0x10c9c0,0x3ae8b2af,0,0},{0x41bfa0,0x10ca40,0x8f0fbe2a,0,0},
    {0x41b5b0,0x10cac0,0x62eff1fe,0,0},{0x41be18,0x10cb40,0xf80613fd,0,0},
    {0x41b9f0,0x10cbc0,0xf7fa8666,0,0},{0x41bb40,0x10cc40,0x65fd268a,0,0},
    {0x41bed8,0x10ccc0,0xd4148ba1,0,0},{0x41b698,0x10cd40,0x4abed64d,0,0},
    {0x41b5c8,0x10cdc0,0x9f45a79a,0,0},{0x41be00,0x10ce40,0xe32cc6ce,0,0},
    {0x41bdd0,0x10cec0,0x071fcc35,0,0},{0x41b878,0x10cf40,0xbe0f9e0b,0,0},
    {0x41bf08,0x10cfc0,0x779d2b6c,0,0},{0x41bf20,0x10d040,0xe9fe35ec,0,0},
    {0x41bde8,0x10d0c0,0xff5338e6,0,0},{0x41b6b0,0x10d140,0xac33e6ea,0,0},
    {0x41bef0,0x10d1c0,0xc320fdce,0,0},{0x41be70,0x10d240,0x796d0300,0,0},
    {0x41b490,0x10d2c0,0xd92a289f,0,0},{0x41be58,0x10d340,0xa897b238,0,0},
    {0x41bf50,0x10d3c0,0x095b8877,0,0},{0x41ba08,0x10d440,0x3ced16c8,0,0},
    {0x41b4e0,0x10d4c0,0x597d7034,0,0},{0x41b860,0x10d540,0x448d346b,0,0},
    {0x41bdb8,0x10d5c0,0xe6df0cb7,0,0},{0x41bd90,0x10d640,0xd2fd11d0,0,0},
    {0x41bb28,0x10d6c0,0x36103a7c,0,0},{0x41bf38,0x10d740,0xfc8fddb3,0,0},
    {0x41b680,0x10d7c0,0xb2df316f,0,0},{0x41b6c8,0x10d840,0x7e4b6048,0,0},
    {0x41be40,0x10d8c0,0x8135f426,0,0}
};
#define CLEANUP_QUEUE_SIZE 65536u
static struct {void *object;TrackerRelease release;LONG ready;} cleanup_queue[CLEANUP_QUEUE_SIZE];
static LONG cleanup_write,cleanup_read,cleanup_overflow;
static ULONG cleanup_count,cleanup_late;
static CRITICAL_SECTION cleanup_dispatch;
static void *cleanup_live_devices[256];

static ULONG WINAPI defer_tracker_release(void *object)
{
    LONG count=InterlockedDecrement((LONG *)((unsigned char *)object+8));
    if(count)return (ULONG)count;
    TrackerRelease release=NULL;void **table=*(void ***)object;
    for(unsigned i=0;i<sizeof(cleanup_trackers)/sizeof(cleanup_trackers[0]);i++)
        if(cleanup_trackers[i].table==table){release=cleanup_trackers[i].release;break;}
    /* Never wait, allocate, log, or enter Windows from a native completion
       callback. An exhausted queue retains the tracker rather than corrupting
       Wine's heap; the worker records the diagnostic. */
    if(!release){InterlockedIncrement(&cleanup_overflow);return 0;}
    ULONG ticket;
    for(;;){
        ticket=(ULONG)InterlockedCompareExchange(&cleanup_write,0,0);
        ULONG read=(ULONG)InterlockedCompareExchange(&cleanup_read,0,0);
        if(ticket-read>=CLEANUP_QUEUE_SIZE){InterlockedIncrement(&cleanup_overflow);return 0;}
        if((ULONG)InterlockedCompareExchange(&cleanup_write,(LONG)(ticket+1),(LONG)ticket)==ticket)break;
    }
    unsigned slot=ticket&(CLEANUP_QUEUE_SIZE-1);
    cleanup_queue[slot].object=object;cleanup_queue[slot].release=release;
    InterlockedExchange(&cleanup_queue[slot].ready,1);return 0;
}
/* Called only from Windows threads with cleanup_dispatch held. Process old
   destroy events before a newly allocated shader can reuse the same handle. */
static void drain_cleanup(void)
{
    while(cleanup_read!=InterlockedCompareExchange(&cleanup_write,0,0)){
        unsigned slot=(ULONG)cleanup_read&(CLEANUP_QUEUE_SIZE-1);
        if(InterlockedCompareExchange(&cleanup_queue[slot].ready,1,1)!=1){SwitchToThread();continue;}
        void *object=cleanup_queue[slot].object;TrackerRelease release=cleanup_queue[slot].release;
        InterlockedExchange(&cleanup_queue[slot].ready,0);
        InterlockedIncrement(&cleanup_read);
        /* The validated D3D11 tracker is 32 bytes: IUnknown, refcount,
           captured D3D11Device*, captured opaque child handle. Its API-device
           base is at +0x28 in this exact ReShade build. */
        void *device=(unsigned char *)*(void **)((unsigned char *)object+16)+0x28;
        int alive=0;
        for(unsigned i=0;i<256;i++)if(cleanup_live_devices[i]==device){alive=1;break;}
        if(alive){
            InterlockedExchange((LONG *)((unsigned char *)object+8),1);
            release(object);
        }else{
            /* The device's destroy event already ended add-on ownership.
               Late Metal completions may free their tracker, but must not
               call into an unloaded add-on or a destroyed device. */
            free_resource_node(object,32);cleanup_late++;
        }
        cleanup_count++;
        if(cleanup_count<=3||cleanup_count%1000==0)
            logmsg("ReShade D3D11 deferred cleanup completed: %lu (after device shutdown: %lu)",cleanup_count,cleanup_late);
    }
}
static void cleanup_before_init(void)
{
    EnterCriticalSection(&cleanup_dispatch);drain_cleanup();LeaveCriticalSection(&cleanup_dispatch);
}
static void cleanup_device_created(void *device)
{
    EnterCriticalSection(&cleanup_dispatch);drain_cleanup();
    for(unsigned i=0;i<256;i++)if(!cleanup_live_devices[i]||cleanup_live_devices[i]==device){cleanup_live_devices[i]=device;break;}
    LeaveCriticalSection(&cleanup_dispatch);
}
static void cleanup_device_destroyed(void *device)
{
    EnterCriticalSection(&cleanup_dispatch);drain_cleanup();
    for(unsigned i=0;i<256;i++)if(cleanup_live_devices[i]==device)cleanup_live_devices[i]=NULL;
    LeaveCriticalSection(&cleanup_dispatch);
}
static DWORD WINAPI cleanup_worker(void *unused)
{
    (void)unused;
    for(;;){
        cleanup_before_init();Sleep(1);
        LONG overflow=InterlockedExchange(&cleanup_overflow,0);
        if(overflow)logmsg("ReShade D3D11 cleanup queue exhausted: retained %ld trackers",overflow);
    }
    return 0;
}
static BOOL repair_reshade_d3d11_cleanup(HMODULE module)
{
    unsigned char *base=(unsigned char *)module;
    for(unsigned i=0;i<sizeof(cleanup_trackers)/sizeof(cleanup_trackers[0]);i++){
        void **slot=(void **)(base+cleanup_trackers[i].slot);
        if(*slot!=base+cleanup_trackers[i].entry||
           code_fingerprint(base+cleanup_trackers[i].entry,64)!=cleanup_trackers[i].fingerprint){
            logmsg("ReShade D3D11 cleanup rejected: unknown callback at %lx",cleanup_trackers[i].entry);return FALSE;
        }
        cleanup_trackers[i].table=slot-2;
        cleanup_trackers[i].release=(TrackerRelease)*slot;
    }
    /* Register before ShaderToggler, using the public API. These init hooks
       preserve event ordering when native pointers are reused during reload. */
    typedef unsigned char (*RegisterAddon)(void *,unsigned);
    typedef void (*RegisterEvent)(unsigned,void *);
    RegisterAddon register_addon=(RegisterAddon)GetProcAddress(module,"ReShadeRegisterAddon");
    RegisterEvent register_event=(RegisterEvent)GetProcAddress(module,"ReShadeRegisterEvent");
    InitializeCriticalSection(&cleanup_dispatch);
    if(!register_addon||!register_event||!register_addon(self_module,18))return FALSE;
    register_event(0,(void *)cleanup_device_created);
    register_event(1,(void *)cleanup_device_destroyed);
    register_event(11,(void *)cleanup_before_init);
    register_event(14,(void *)cleanup_before_init);
    register_event(17,(void *)cleanup_before_init);
    register_event(26,(void *)cleanup_before_init);
    HANDLE thread=CreateThread(NULL,0,cleanup_worker,NULL,0,NULL);
    if(!thread)return FALSE;CloseHandle(thread);
    for(unsigned i=0;i<sizeof(cleanup_trackers)/sizeof(cleanup_trackers[0]);i++){
        void **slot=(void **)(base+cleanup_trackers[i].slot);DWORD old,ignored;
        if(!VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&old))return FALSE;
        InterlockedExchangePointer(slot,(void *)defer_tracker_release);
        VirtualProtect(slot,sizeof(*slot),old,&ignored);
    }
    logmsg("ReShade D3D11 native-thread cleanup deferral installed");return TRUE;
}
