/* D3DMetal advertises ID3D11Device3, but CreateShaderResourceView1 returns
 * E_NOTIMPL. Use ReShade's existing base-D3D11 fallback paths for its own
 * textures, views, and samplers. Game interface queries remain unchanged.
 * Only the exact downloaded ReShade build is supported; patches are in memory.
 */
static BOOL repair_reshade_d3d11(HMODULE module)
{
    unsigned char *base=(unsigned char *)module;
    const DWORD sites[]={0x117c54,0x117d5d,0x1180de,0x11820e,0x118312,0x11918d};
    const unsigned char tail[]={0x48,0x8b,0x01,0xff,0x10};
    for(unsigned i=0;i<sizeof(sites)/sizeof(sites[0]);i++){
        unsigned char *p=base+sites[i];LONG displacement;
        memcpy(&displacement,p+3,4);
        if(p[0]!=0x48||p[1]!=0x8d||p[2]!=0x15||
           p+7+displacement!=base+0x41c9c8||memcmp(p+7,tail,sizeof(tail))){
            logmsg("ReShade D3D11 fallback rejected: unknown code at %lx",sites[i]);return FALSE;
        }
    }
    for(unsigned i=0;i<sizeof(sites)/sizeof(sites[0]);i++){
        unsigned char *p=base+sites[i];DWORD old,ignored;
        if(!VirtualProtect(p,12,PAGE_EXECUTE_READWRITE,&old))return FALSE;
        /* The output COM pointer is already initialized to null. Report
           E_NOINTERFACE without calling QI, selecting the normal fallback. */
        const unsigned char no_interface[]={0xb8,0x02,0x40,0x00,0x80};
        memcpy(p,no_interface,sizeof(no_interface));memset(p+5,0x90,7);
        VirtualProtect(p,12,old,&ignored);FlushInstructionCache(GetCurrentProcess(),p,12);
    }
    logmsg("ReShade D3DMetal compatibility: legacy D3D11 resource/view/sampler paths enabled");
    return TRUE;
}
