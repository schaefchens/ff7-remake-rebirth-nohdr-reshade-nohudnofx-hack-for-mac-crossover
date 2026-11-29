#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define WIDL_C_INLINE_WRAPPERS
#include <windows.h>
#include <stdio.h>
#include <initguid.h>
#include <dxgi1_6.h>
#include <d3d12.h>
#include <d3dcompiler.h>

__declspec(dllimport) DWORD WINAPI XInputGetState(DWORD,void *);
static LONG CALLBACK failed(EXCEPTION_POINTERS *p)
{
    if(p->ExceptionRecord->ExceptionCode==0xe06d7363)return EXCEPTION_CONTINUE_SEARCH;
    fprintf(stderr,"EXCEPTION %08lx at %p\n",p->ExceptionRecord->ExceptionCode,(void *)p->ContextRecord->Rip);
    TerminateProcess(GetCurrentProcess(),200);return EXCEPTION_CONTINUE_SEARCH;
}
static DWORD WINAPI timeout(void *unused)
{
    (void)unused;Sleep(45000);fputs("FAIL: timeout\n",stderr);
    TerminateProcess(GetCurrentProcess(),201);return 0;
}
#define CHECK(call) do {HRESULT result=(call);if(FAILED(result)){fprintf(stderr,"FAIL line %d: %s = %08lx\n",__LINE__,#call,result);return 1;}}while(0)
static ID3D12Device *device;
static DWORD WINAPI stress_resources(void *unused)
{
    (void)unused;
    for(unsigned i=0;i<256;i++){
        D3D12_HEAP_PROPERTIES heap={.Type=D3D12_HEAP_TYPE_UPLOAD};
        D3D12_RESOURCE_DESC desc={.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER,.Width=65536,.Height=1,.DepthOrArraySize=1,.MipLevels=1,.SampleDesc={.Count=1},.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
        ID3D12Resource *resource=NULL;
        CHECK(ID3D12Device_CreateCommittedResource(device,&heap,0,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,NULL,&IID_ID3D12Resource,(void **)&resource));
        D3D12_RESOURCE_DESC actual=ID3D12Resource_GetDesc(resource);
        if(actual.Width!=65536)return 2;
        void *data=NULL;CHECK(ID3D12Resource_Map(resource,0,NULL,&data));
        memset(data,i,4096);ID3D12Resource_Unmap(resource,0,NULL);
        ID3D12Resource_Release(resource);
    }
    return 0;
}
int main(void)
{
    setbuf(stdout,NULL);setbuf(stderr,NULL);
    AddVectoredExceptionHandler(1,failed);CloseHandle(CreateThread(NULL,0,timeout,NULL,0,NULL));
    if(XInputGetState(0,NULL)!=0x1234)return 2;
    IDXGIFactory4 *factory=NULL;IDXGIAdapter1 *adapter=NULL;
    CHECK(CreateDXGIFactory1(&IID_IDXGIFactory4,(void **)&factory));
    CHECK(IDXGIFactory4_EnumAdapters1(factory,0,&adapter));
    CHECK(D3D12CreateDevice((IUnknown *)adapter,D3D_FEATURE_LEVEL_11_0,&IID_ID3D12Device,(void **)&device));
    puts("PASS: device created");
    HANDLE threads[4];
    for(unsigned i=0;i<4;i++)threads[i]=CreateThread(NULL,0,stress_resources,NULL,0,NULL);
    WaitForMultipleObjects(4,threads,TRUE,INFINITE);
    for(unsigned i=0;i<4;i++){DWORD code;GetExitCodeThread(threads[i],&code);CloseHandle(threads[i]);if(code)return 3;}
    puts("PASS: 1024 resources created, mapped, and destroyed across four threads");
    D3D12_COMMAND_QUEUE_DESC qdesc={.Type=D3D12_COMMAND_LIST_TYPE_DIRECT};
    ID3D12CommandQueue *queue=NULL;
    CHECK(ID3D12Device_CreateCommandQueue(device,&qdesc,&IID_ID3D12CommandQueue,(void **)&queue));
    WNDCLASSW cls={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"FF7ModProbe"};
    RegisterClassW(&cls);
    HWND window=CreateWindowW(cls.lpszClassName,L"FF7 mod rendering test",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,480,270,NULL,NULL,cls.hInstance,NULL);
    if(!window)return 4;ShowWindow(window,SW_SHOWNOACTIVATE);
    DXGI_SWAP_CHAIN_DESC1 scdesc={.Width=480,.Height=270,.Format=DXGI_FORMAT_R8G8B8A8_UNORM,.SampleDesc={.Count=1},.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT,.BufferCount=2,.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD};
    IDXGISwapChain1 *swap=NULL;IDXGISwapChain3 *swap3=NULL;
    CHECK(IDXGIFactory4_CreateSwapChainForHwnd(factory,(IUnknown *)queue,window,&scdesc,NULL,NULL,&swap));
    CHECK(IDXGISwapChain1_QueryInterface(swap,&IID_IDXGISwapChain3,(void **)&swap3));
    CHECK(IDXGISwapChain3_SetColorSpace1(swap3,DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709));
    D3D12_DESCRIPTOR_HEAP_DESC hd={.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV,.NumDescriptors=2};
    ID3D12DescriptorHeap *rtv=NULL;
    CHECK(ID3D12Device_CreateDescriptorHeap(device,&hd,&IID_ID3D12DescriptorHeap,(void **)&rtv));
    D3D12_CPU_DESCRIPTOR_HANDLE handles[2];
    handles[0]=ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtv);
    handles[1].ptr=handles[0].ptr+ID3D12Device_GetDescriptorHandleIncrementSize(device,D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    ID3D12Resource *targets[2]={NULL,NULL};
    for(unsigned i=0;i<2;i++){
        CHECK(IDXGISwapChain3_GetBuffer(swap3,i,&IID_ID3D12Resource,(void **)&targets[i]));
        ID3D12Device_CreateRenderTargetView(device,targets[i],NULL,handles[i]);
    }
    ID3DBlob *rootblob=NULL,*errors=NULL,*vs=NULL,*ps=NULL;
    D3D12_ROOT_SIGNATURE_DESC rd={.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    CHECK(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&rootblob,&errors));
    ID3D12RootSignature *root=NULL;
    CHECK(ID3D12Device_CreateRootSignature(device,0,ID3D10Blob_GetBufferPointer(rootblob),ID3D10Blob_GetBufferSize(rootblob),&IID_ID3D12RootSignature,(void **)&root));
    const char *shader="float4 VS(uint id:SV_VertexID):SV_Position{float2 p[3]={float2(0,.7),float2(.7,-.7),float2(-.7,-.7)};return float4(p[id],0,1);} float4 PS():SV_Target{return float4(.9,.5,.1,1);}";
    CHECK(D3DCompile(shader,strlen(shader),NULL,NULL,NULL,"VS","vs_5_0",0,0,&vs,&errors));
    CHECK(D3DCompile(shader,strlen(shader),NULL,NULL,NULL,"PS","ps_5_0",0,0,&ps,&errors));
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd={0};
    pd.pRootSignature=root;pd.VS.pShaderBytecode=ID3D10Blob_GetBufferPointer(vs);pd.VS.BytecodeLength=ID3D10Blob_GetBufferSize(vs);
    pd.PS.pShaderBytecode=ID3D10Blob_GetBufferPointer(ps);pd.PS.BytecodeLength=ID3D10Blob_GetBufferSize(ps);
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
    pd.BlendState.RenderTarget[0].SrcBlend=D3D12_BLEND_ONE;pd.BlendState.RenderTarget[0].DestBlend=D3D12_BLEND_ZERO;
    pd.BlendState.RenderTarget[0].BlendOp=D3D12_BLEND_OP_ADD;pd.BlendState.RenderTarget[0].SrcBlendAlpha=D3D12_BLEND_ONE;
    pd.BlendState.RenderTarget[0].DestBlendAlpha=D3D12_BLEND_ZERO;pd.BlendState.RenderTarget[0].BlendOpAlpha=D3D12_BLEND_OP_ADD;pd.BlendState.RenderTarget[0].LogicOp=D3D12_LOGIC_OP_NOOP;
    pd.SampleMask=UINT_MAX;pd.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;pd.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;pd.RasterizerState.DepthClipEnable=TRUE;
    pd.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;pd.DepthStencilState.StencilReadMask=255;pd.DepthStencilState.StencilWriteMask=255;
    pd.DepthStencilState.FrontFace=(D3D12_DEPTH_STENCILOP_DESC){D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_COMPARISON_FUNC_ALWAYS};pd.DepthStencilState.BackFace=pd.DepthStencilState.FrontFace;
    pd.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;pd.NumRenderTargets=1;pd.RTVFormats[0]=scdesc.Format;pd.SampleDesc.Count=1;
    ID3D12PipelineState *pipeline=NULL;
    CHECK(ID3D12Device_CreateGraphicsPipelineState(device,&pd,&IID_ID3D12PipelineState,(void **)&pipeline));
    ID3D12CommandAllocator *allocator=NULL;ID3D12GraphicsCommandList *commands=NULL;
    CHECK(ID3D12Device_CreateCommandAllocator(device,D3D12_COMMAND_LIST_TYPE_DIRECT,&IID_ID3D12CommandAllocator,(void **)&allocator));
    CHECK(ID3D12Device_CreateCommandList(device,0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator,pipeline,&IID_ID3D12GraphicsCommandList,(void **)&commands));
    CHECK(ID3D12GraphicsCommandList_Close(commands));
    ID3D12Fence *fence=NULL;CHECK(ID3D12Device_CreateFence(device,0,0,&IID_ID3D12Fence,(void **)&fence));
    HANDLE done=CreateEventW(NULL,FALSE,FALSE,NULL);
    for(unsigned frame=0;frame<60;frame++){
        MSG msg;while(PeekMessageW(&msg,window,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        UINT index=IDXGISwapChain3_GetCurrentBackBufferIndex(swap3);
        CHECK(ID3D12CommandAllocator_Reset(allocator));CHECK(ID3D12GraphicsCommandList_Reset(commands,allocator,pipeline));
        D3D12_RESOURCE_BARRIER barrier={.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION,.Transition={.pResource=targets[index],.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,.StateBefore=D3D12_RESOURCE_STATE_PRESENT,.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET}};
        ID3D12GraphicsCommandList_ResourceBarrier(commands,1,&barrier);
        const float color[4]={.05f,.1f,.2f,1};ID3D12GraphicsCommandList_ClearRenderTargetView(commands,handles[index],color,0,NULL);
        ID3D12GraphicsCommandList_OMSetRenderTargets(commands,1,&handles[index],TRUE,NULL);
        ID3D12GraphicsCommandList_SetGraphicsRootSignature(commands,root);
        D3D12_VIEWPORT viewport={0,0,480,270,0,1};D3D12_RECT rect={0,0,480,270};
        ID3D12GraphicsCommandList_RSSetViewports(commands,1,&viewport);ID3D12GraphicsCommandList_RSSetScissorRects(commands,1,&rect);
        ID3D12GraphicsCommandList_IASetPrimitiveTopology(commands,D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ID3D12GraphicsCommandList_DrawInstanced(commands,3,1,0,0);
        barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_RENDER_TARGET;barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_PRESENT;
        ID3D12GraphicsCommandList_ResourceBarrier(commands,1,&barrier);CHECK(ID3D12GraphicsCommandList_Close(commands));
        ID3D12CommandList *submit=(ID3D12CommandList *)commands;ID3D12CommandQueue_ExecuteCommandLists(queue,1,&submit);
        CHECK(IDXGISwapChain3_Present(swap3,1,0));CHECK(ID3D12CommandQueue_Signal(queue,fence,frame+1));
        CHECK(ID3D12Fence_SetEventOnCompletion(fence,frame+1,done));if(WaitForSingleObject(done,5000)!=WAIT_OBJECT_0)return 5;
    }
    puts("PASS: graphics pipeline and 60 drawn/presented frames");
    CloseHandle(done);ID3D12Fence_Release(fence);ID3D12GraphicsCommandList_Release(commands);ID3D12CommandAllocator_Release(allocator);
    ID3D12PipelineState_Release(pipeline);ID3D12RootSignature_Release(root);ID3D10Blob_Release(vs);ID3D10Blob_Release(ps);ID3D10Blob_Release(rootblob);
    ID3D12Resource_Release(targets[0]);ID3D12Resource_Release(targets[1]);ID3D12DescriptorHeap_Release(rtv);
    IDXGISwapChain3_Release(swap3);IDXGISwapChain1_Release(swap);DestroyWindow(window);
    ID3D12CommandQueue_Release(queue);ID3D12Device_Release(device);IDXGIAdapter1_Release(adapter);IDXGIFactory4_Release(factory);
    puts("PASS: render runtime shut down cleanly");return 0;
}
