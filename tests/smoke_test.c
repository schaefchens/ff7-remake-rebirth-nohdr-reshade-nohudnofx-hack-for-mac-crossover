#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <initguid.h>
#include <dxgi1_6.h>
#include <d3d12.h>

__declspec(dllimport) DWORD WINAPI XInputGetState(DWORD, void *);
__declspec(dllimport) DWORD WINAPI XInputSetState(DWORD, void *);
int main(void)
{
#ifndef REBIRTH_NO_XINPUT
    if(XInputGetState(0,NULL)!=0x1234 || XInputSetState(0,NULL)!=0x5678) {
        puts("FAIL: XInput chaining"); return 1;
    }
    puts("PASS: XInput calls reach original library");
#endif
    IDXGIFactory1 *factory=NULL;
    HRESULT hr=CreateDXGIFactory1(&IID_IDXGIFactory1,(void **)&factory);
    if(FAILED(hr)||!factory) {printf("FAIL: CreateDXGIFactory1 %08lx\n",(unsigned long)hr);return 2;}
    IDXGIAdapter1 *adapter=NULL;
    hr=IDXGIFactory1_EnumAdapters1(factory,0,&adapter);
    if(FAILED(hr)||!adapter)return 3;
    IDXGIOutput *output=NULL;
    hr=IDXGIAdapter1_EnumOutputs(adapter,0,&output);
    if(FAILED(hr)||!output)return 4;
    IDXGIOutput6 *output6=NULL;
    hr=IDXGIOutput_QueryInterface(output,&IID_IDXGIOutput6,(void **)&output6);
    if(FAILED(hr)||!output6)return 5;
    DXGI_OUTPUT_DESC1 d={0};
    hr=IDXGIOutput6_GetDesc1(output6,&d);
    printf("Output GetDesc1: hr=%08lx colorSpace=%u bits=%u\n",(unsigned long)hr,d.ColorSpace,d.BitsPerColor);
    int ok=SUCCEEDED(hr)&&d.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709&&d.BitsPerColor==8;
    ID3D12Device *device=NULL;
    hr=D3D12CreateDevice((IUnknown *)adapter,D3D_FEATURE_LEVEL_11_0,&IID_ID3D12Device,(void **)&device);
    printf("D3D12CreateDevice with hooked adapter: hr=%08lx\n",(unsigned long)hr);
    if(FAILED(hr)||!device)ok=0;
    if(device)ID3D12Device_Release(device);
    IDXGIOutput6_Release(output6);
    IDXGIOutput_Release(output);
    IDXGIAdapter1_Release(adapter);
    IDXGIFactory1_Release(factory);
    puts(ok?"PASS: early DXGI hook reports SDR":"FAIL: SDR capability hook");
    return ok?0:6;
}
