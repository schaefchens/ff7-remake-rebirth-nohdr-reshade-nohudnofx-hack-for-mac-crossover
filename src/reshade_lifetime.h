/* Private compatibility patch for the exact downloaded ReShade 6.7.3 build.
 * D3DMetal releases resource private-data interfaces after the resource's
 * derived destructor has replaced its vtable with a base interface table.
 * ReShade's destruction callback consequently calls a null GetDesc method.
 * When that method is absent, remove the resource from ReShade's GPU-address
 * map by its stored pointer instead. Live resources keep the original path.
 * All code changes are in memory; the downloaded DLL is never modified.
 */
typedef void (WINAPI *ResourceUnregister)(void *,void *);
typedef void *(WINAPI *EraseResourceNode)(void *,void *);
typedef void (WINAPI *FreeResourceNode)(void *,size_t);
static ResourceUnregister original_unregister;
static EraseResourceNode erase_resource_node;
static FreeResourceNode free_resource_node;
static LONG lifetime_repairs;

static void *find_resource_node(unsigned char *node,void *resource,unsigned depth)
{
    if(!node||node[25]||depth>64)return NULL;
    if(*(void **)(node+48)==resource)return node;
    void *found=find_resource_node(*(void **)node,resource,depth+1);
    return found?found:find_resource_node(*(void **)(node+16),resource,depth+1);
}
static void WINAPI safe_unregister_resource(void *device,void *resource)
{
    void **vt=*(void ***)resource;
    if(vt[10]&&vt[11]){original_unregister(device,resource);return;}
    SRWLOCK *mutex=(SRWLOCK *)((unsigned char *)device+0x268);
    void *map=(unsigned char *)device+0x2c8;
    AcquireSRWLockExclusive(mutex);
    unsigned char *head=*(unsigned char **)map;
    void *node=find_resource_node(*(unsigned char **)(head+8),resource,0);
    if(node)free_resource_node(erase_resource_node(map,node),0x40);
    ReleaseSRWLockExclusive(mutex);
    LONG count=InterlockedIncrement(&lifetime_repairs);
    if(count<=3||count%1000==0)logmsg("ReShade D3DMetal resource cleanup repaired: count=%ld buffer=%u",count,node!=NULL);
}
static DWORD code_fingerprint(const unsigned char *p,size_t n)
{
    DWORD h=2166136261u;
    while(n--)h=(h^*p++)*16777619u;
    return h;
}
static void write_absolute_jump(unsigned char *p,void *target)
{
    /* RIP-relative indirect jump preserves every register. */
    p[0]=0xff;p[1]=0x25;memset(p+2,0,4);memcpy(p+6,&target,8);
}
static BOOL repair_reshade_lifetime(HMODULE module)
{
    unsigned char *base=(unsigned char *)module;
    IMAGE_DOS_HEADER *dos=(void *)base;
    IMAGE_NT_HEADERS64 *nt=(void *)(base+dos->e_lfanew);
    unsigned char *entry=base+0x1441f0;
    /* Exact code fingerprints and complete instructions are checked before
       using internal addresses. A different ReShade build is rejected. */
    if(nt->OptionalHeader.SizeOfImage!=0x583000 ||
       nt->FileHeader.TimeDateStamp!=0x69a30293 ||
       code_fingerprint(entry,0xcc)!=0x1405ab9c ||
       code_fingerprint(base+0x147dc0,32)!=0x55c53afa ||
       code_fingerprint(base+0x38ec00,5)!=0x04be6bf2){
        logmsg("ReShade lifetime repair rejected: unknown DLL build");return FALSE;
    }
    unsigned char *trampoline=VirtualAlloc(NULL,64,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!trampoline)return FALSE;
    /* The first 16 bytes have no relative addresses or branches. */
    memcpy(trampoline,entry,16);write_absolute_jump(trampoline+16,entry+16);
    DWORD old,ignored;
    if(!VirtualProtect(trampoline,64,PAGE_EXECUTE_READ,&old))return FALSE;
    original_unregister=(ResourceUnregister)trampoline;
    erase_resource_node=(EraseResourceNode)(base+0x147dc0);
    free_resource_node=(FreeResourceNode)(base+0x38ec00);
    if(!VirtualProtect(entry,16,PAGE_EXECUTE_READWRITE,&old))return FALSE;
    write_absolute_jump(entry,safe_unregister_resource);entry[14]=entry[15]=0x90;
    VirtualProtect(entry,16,old,&ignored);
    FlushInstructionCache(GetCurrentProcess(),entry,16);
    logmsg("ReShade D3DMetal resource lifetime repair installed");return TRUE;
}
