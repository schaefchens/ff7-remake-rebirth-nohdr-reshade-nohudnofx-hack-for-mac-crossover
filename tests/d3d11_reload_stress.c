#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <initguid.h>
#include <dxgi1_6.h>
#include <d3d11_3.h>
#include <d3dcompiler.h>

__declspec(dllimport) DWORD WINAPI XInputGetState(DWORD,void *);
#define CHECK(call) do {HRESULT result=(call);if(FAILED(result)){fprintf(stderr,"FAIL line %d: %s = %08lx\n",__LINE__,#call,result);return 1;}}while(0)
static ID3D11Device *device;
static ID3DBlob *stress_shaders[32];
static unsigned active_filter;
static const char *probe_shader="float4 VS(uint id:SV_VertexID):SV_Position{float2 p[3]={float2(0,.7),float2(.7,-.7),float2(-.7,-.7)};return float4(p[id],0,1);}float4 PS():SV_Target{return float4(.2,.8,.4,1);}";
static unsigned crc32(const void *data,SIZE_T size)
{
    const unsigned char *p=data;unsigned crc=~0u;
    while(size--){crc^=*p++;for(unsigned bit=0;bit<8;bit++)crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);}
    return ~crc;
}
static int save_probe_config(unsigned hash)
{
    char path[MAX_PATH];GetModuleFileNameA(NULL,path,MAX_PATH);char *slash=strrchr(path,'\\');if(!slash)return 1;
    strcpy(slash+1,"ShaderToggler.ini");FILE *f=fopen(path,"w");if(!f)return 1;
    fprintf(f,"[General]\nGTAmountGroups=1\n[GTGroup0]\nName=Cleanup test\nToggleKey=1962934272\nIsActiveAtStartup=%s\n[GTGroup0_VertexShaders]\nAmountHashes=0\n[GTGroup0_PixelShaders]\nAmountHashes=1\nShaderHash0=%u\n[GTGroup0_ComputeShaders]\nAmountHashes=0\n",active_filter?"True":"False",hash);
    fclose(f);return 0;
}
static LONG CALLBACK failed(EXCEPTION_POINTERS *p)
{
    if(p->ExceptionRecord->ExceptionCode==0xe06d7363)return EXCEPTION_CONTINUE_SEARCH;
    fprintf(stderr,"EXCEPTION %08lx at %p\n",p->ExceptionRecord->ExceptionCode,(void *)p->ContextRecord->Rip);
    TerminateProcess(GetCurrentProcess(),200);return EXCEPTION_CONTINUE_SEARCH;
}
static DWORD WINAPI timeout(void *unused)
{
    (void)unused;Sleep(120000);fputs("FAIL: timeout\n",stderr);TerminateProcess(GetCurrentProcess(),201);return 0;
}
static DWORD WINAPI resources(void *unused)
{
    (void)unused;
    for(unsigned i=0;i<256;i++){
        D3D11_BUFFER_DESC desc={.ByteWidth=65536,.Usage=D3D11_USAGE_DEFAULT,.BindFlags=D3D11_BIND_VERTEX_BUFFER};
        ID3D11Buffer *buffer=NULL;CHECK(ID3D11Device_CreateBuffer(device,&desc,NULL,&buffer));
        D3D11_BUFFER_DESC actual={0};ID3D11Buffer_GetDesc(buffer,&actual);
        if(actual.ByteWidth!=65536)return 2;
        ID3D11Buffer_Release(buffer);
    }
    return 0;
}
static int render_cycle(void)
{
    if(XInputGetState(0,NULL)!=0x1234)return 2;
    IDXGIFactory2 *factory=NULL;IDXGIAdapter1 *adapter=NULL;
    CHECK(CreateDXGIFactory1(&IID_IDXGIFactory2,(void **)&factory));
    CHECK(IDXGIFactory2_EnumAdapters1(factory,0,&adapter));
    IDXGIOutput *output=NULL;IDXGIOutput6 *output6=NULL;DXGI_OUTPUT_DESC1 desc={0};
    CHECK(IDXGIAdapter1_EnumOutputs(adapter,0,&output));
    CHECK(IDXGIOutput_QueryInterface(output,&IID_IDXGIOutput6,(void **)&output6));
    CHECK(IDXGIOutput6_GetDesc1(output6,&desc));
    if(desc.ColorSpace!=0||desc.BitsPerColor!=8)return 3;
    puts("PASS: SDR display capabilities");
    ID3D11DeviceContext *context=NULL;D3D_FEATURE_LEVEL level;
    CHECK(D3D11CreateDevice((IDXGIAdapter *)adapter,D3D_DRIVER_TYPE_UNKNOWN,NULL,0,NULL,0,D3D11_SDK_VERSION,&device,&level,&context));
    puts("PASS: DirectX 11 device created with ShaderToggler loaded");
    ID3D11Device3 *device3=NULL;
    HRESULT qi=ID3D11Device_QueryInterface(device,&IID_ID3D11Device3,(void **)&device3);
    printf("Device3 QI=%08lx\n",qi);
    D3D11_TEXTURE2D_DESC td={.Width=1,.Height=1,.MipLevels=1,.ArraySize=1,.Format=DXGI_FORMAT_R16_FLOAT,.SampleDesc={.Count=1},.Usage=D3D11_USAGE_DEFAULT,.BindFlags=D3D11_BIND_SHADER_RESOURCE};
    ID3D11Texture2D *empty=NULL;CHECK(ID3D11Device_CreateTexture2D(device,&td,NULL,&empty));
    ID3D11ShaderResourceView *legacyview=NULL;
    HRESULT legacy=ID3D11Device_CreateShaderResourceView(device,(ID3D11Resource *)empty,NULL,&legacyview);
    printf("Legacy SRV=%08lx\n",legacy);if(legacyview)ID3D11ShaderResourceView_Release(legacyview);
    if(device3){ID3D11ShaderResourceView1 *modern=NULL;
        HRESULT result=ID3D11Device3_CreateShaderResourceView1(device3,(ID3D11Resource *)empty,NULL,&modern);
        printf("Device3 SRV1=%08lx\n",result);if(modern)ID3D11ShaderResourceView1_Release(modern);ID3D11Device3_Release(device3);}
    ID3D11Texture2D_Release(empty);
    HANDLE workers[4];for(unsigned i=0;i<4;i++)workers[i]=CreateThread(NULL,0,resources,NULL,0,NULL);
    WaitForMultipleObjects(4,workers,TRUE,INFINITE);
    for(unsigned i=0;i<4;i++){DWORD status;GetExitCodeThread(workers[i],&status);CloseHandle(workers[i]);if(status)return 4;}
    puts("PASS: 1024 resource lifetimes across four threads");
    WNDCLASSW cls={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"FF7RemakeModProbe"};RegisterClassW(&cls);
    HWND window=CreateWindowW(cls.lpszClassName,L"FF7 Remake mod rendering test",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,480,270,NULL,NULL,cls.hInstance,NULL);
    if(!window)return 5;ShowWindow(window,SW_SHOWNOACTIVATE);
    DXGI_SWAP_CHAIN_DESC1 scdesc={.Width=480,.Height=270,.Format=DXGI_FORMAT_R8G8B8A8_UNORM,.SampleDesc={.Count=1},.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT,.BufferCount=2,.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD};
    IDXGISwapChain1 *swap=NULL;
    CHECK(IDXGIFactory2_CreateSwapChainForHwnd(factory,(IUnknown *)device,window,&scdesc,NULL,NULL,&swap));
    ID3D11Texture2D *target=NULL;ID3D11RenderTargetView *view=NULL;
    CHECK(IDXGISwapChain1_GetBuffer(swap,0,&IID_ID3D11Texture2D,(void **)&target));
    CHECK(ID3D11Device_CreateRenderTargetView(device,(ID3D11Resource *)target,NULL,&view));
    ID3DBlob *vsblob=NULL,*psblob=NULL,*errors=NULL;
    const char *shader=probe_shader;
    CHECK(D3DCompile(shader,strlen(shader),NULL,NULL,NULL,"VS","vs_5_0",0,0,&vsblob,&errors));
    CHECK(D3DCompile(shader,strlen(shader),NULL,NULL,NULL,"PS","ps_5_0",0,0,&psblob,&errors));
    ID3D11VertexShader *vs=NULL;ID3D11PixelShader *ps=NULL;
    CHECK(ID3D11Device_CreateVertexShader(device,ID3D10Blob_GetBufferPointer(vsblob),ID3D10Blob_GetBufferSize(vsblob),NULL,&vs));
    CHECK(ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(psblob),ID3D10Blob_GetBufferSize(psblob),NULL,&ps));
    D3D11_TEXTURE2D_DESC readback_desc;ID3D11Texture2D_GetDesc(target,&readback_desc);
    readback_desc.Usage=D3D11_USAGE_STAGING;readback_desc.BindFlags=0;readback_desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;readback_desc.MiscFlags=0;
    ID3D11Texture2D *readback=NULL;CHECK(ID3D11Device_CreateTexture2D(device,&readback_desc,NULL,&readback));
    for(unsigned frame=0;frame<60;frame++){
        MSG msg;while(PeekMessageW(&msg,window,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        ID3D11DeviceContext_OMSetRenderTargets(context,1,&view,NULL);
        D3D11_VIEWPORT viewport={0,0,480,270,0,1};ID3D11DeviceContext_RSSetViewports(context,1,&viewport);
        const FLOAT color[4]={.1f,.05f,.2f,1};ID3D11DeviceContext_ClearRenderTargetView(context,view,color);
        ID3D11DeviceContext_VSSetShader(context,vs,NULL,0);ID3D11DeviceContext_PSSetShader(context,ps,NULL,0);
        ID3D11DeviceContext_IASetPrimitiveTopology(context,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_Draw(context,3,0);
        if(frame==0||frame==59){
            ID3D11DeviceContext_CopyResource(context,(ID3D11Resource *)readback,(ID3D11Resource *)target);
            D3D11_MAPPED_SUBRESOURCE mapped={0};CHECK(ID3D11DeviceContext_Map(context,(ID3D11Resource *)readback,0,D3D11_MAP_READ,0,&mapped));
            unsigned char *pixel=(unsigned char *)mapped.pData+mapped.RowPitch*135+240*4;
            printf("PIXEL filter=%u frame=%u rgba=%u,%u,%u,%u\n",active_filter,frame,pixel[0],pixel[1],pixel[2],pixel[3]);
            unsigned green=pixel[1];ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)readback,0);
            if((active_filter&&green>25)||(!active_filter&&green<180)){fputs("FAIL: shader filtering did not survive reload\n",stderr);return 6;}
        }
        CHECK(IDXGISwapChain1_Present(swap,1,0));
        /* Drop shader references while submitted GPU work can still use them.
           Save transitions exercise this deferred cleanup rather than only
           releasing shaders after all frames have finished. */
        for(unsigned i=0;i<32;i++){
            ID3D11PixelShader *temporary=NULL;
            CHECK(ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(stress_shaders[i]),ID3D10Blob_GetBufferSize(stress_shaders[i]),NULL,&temporary));
            ID3D11DeviceContext_PSSetShader(context,temporary,NULL,0);
            ID3D11DeviceContext_Draw(context,3,0);
            ID3D11DeviceContext_PSSetShader(context,NULL,NULL,0);
            ID3D11PixelShader_Release(temporary);
        }
        ID3D11DeviceContext_Flush(context);
    }
    puts("PASS: shaders created and 60 frames drawn/presented");
    ID3D11DeviceContext_ClearState(context);ID3D11DeviceContext_Flush(context);
    ID3D11Texture2D_Release(readback);
    ID3D11VertexShader_Release(vs);ID3D11PixelShader_Release(ps);ID3D10Blob_Release(vsblob);ID3D10Blob_Release(psblob);
    ID3D11RenderTargetView_Release(view);ID3D11Texture2D_Release(target);IDXGISwapChain1_Release(swap);DestroyWindow(window);
    ID3D11DeviceContext_Release(context);ID3D11Device_Release(device);
    IDXGIOutput6_Release(output6);IDXGIOutput_Release(output);IDXGIAdapter1_Release(adapter);IDXGIFactory2_Release(factory);
    puts("PASS: runtime shutdown");return 0;
}

int main(void) {
 setbuf(stdout,NULL);setbuf(stderr,NULL);AddVectoredExceptionHandler(1,failed);
 CloseHandle(CreateThread(NULL,0,timeout,NULL,0,NULL));
 for(unsigned i=0;i<32;i++){
     char text[256];snprintf(text,sizeof(text),"float4 PS():SV_Target{return float4(%u.0/32.0,.5,.1,1);}",i);
     CHECK(D3DCompile(text,strlen(text),NULL,NULL,NULL,"PS","ps_5_0",0,0,&stress_shaders[i],NULL));
 }
 ID3DBlob *match=NULL;CHECK(D3DCompile(probe_shader,strlen(probe_shader),NULL,NULL,NULL,"PS","ps_5_0",0,0,&match,NULL));
 unsigned hash=crc32(ID3D10Blob_GetBufferPointer(match),ID3D10Blob_GetBufferSize(match));ID3D10Blob_Release(match);
 for(unsigned i=0;i<6;i++){active_filter=!(i&1);if(save_probe_config(hash))return 7;printf("LIFECYCLE %u begin filter=%u\n",i+1,active_filter);int result=render_cycle();if(result)return result;printf("LIFECYCLE %u complete\n",i+1);}
 for(unsigned i=0;i<32;i++)ID3D10Blob_Release(stress_shaders[i]);
 puts("PASS: six device/addon/runtime lifecycles");return 0;
}
