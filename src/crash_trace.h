/* Diagnostic-only first-chance tracing. Never handles or suppresses a fault.
 * Record Windows register state and module offsets when Unreal writes no dump.
 */
static PVOID crash_trace_handler;
static LONG trace_busy;
static LONG trace_cpp_count;
static LONG CALLBACK trace_remake_fault(EXCEPTION_POINTERS *exception)
{
    DWORD code=exception->ExceptionRecord->ExceptionCode;
    int cpp=code==0xe06d7363;
    if(cpp){if(InterlockedIncrement(&trace_cpp_count)>8)return EXCEPTION_CONTINUE_SEARCH;}
    else if(code!=EXCEPTION_ACCESS_VIOLATION&&code!=EXCEPTION_ILLEGAL_INSTRUCTION&&code!=0x40000015&&code!=0xc0000409)
        return EXCEPTION_CONTINUE_SEARCH;
    if(InterlockedCompareExchange(&trace_busy,1,0))return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT *c=exception->ContextRecord;
    logmsg("DIAGNOSTIC exception=%08lx thread=%lu rip=%p rsp=%p rax=%p rcx=%p rdx=%p rbx=%p rsi=%p rdi=%p",
        code,GetCurrentThreadId(),(void *)c->Rip,(void *)c->Rsp,(void *)c->Rax,(void *)c->Rcx,(void *)c->Rdx,(void *)c->Rbx,(void *)c->Rsi,(void *)c->Rdi);
    if(exception->ExceptionRecord->NumberParameters>=2)
        logmsg("DIAGNOSTIC exception parameters: %llx %llx",
            (unsigned long long)exception->ExceptionRecord->ExceptionInformation[0],
            (unsigned long long)exception->ExceptionRecord->ExceptionInformation[1]);
    /* A null indirect call leaves the exact caller at the top of the stack.
       Raw stack candidates also remain useful across native D3DMetal frames. */
    MEMORY_BASIC_INFORMATION memory;
    if(VirtualQuery((void *)c->Rsp,&memory,sizeof(memory))&&memory.State==MEM_COMMIT&&
       !(memory.Protect&(PAGE_NOACCESS|PAGE_GUARD))){
        ULONG_PTR end=(ULONG_PTR)memory.BaseAddress+memory.RegionSize;
        for(unsigned i=0;i<96&&c->Rsp+(i+1)*8<=end;i++){
            ULONG_PTR value=((ULONG_PTR *)c->Rsp)[i];HMODULE module=NULL;
            if(value&&GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)value,&module)){
                char path[MAX_PATH];path[0]=0;GetModuleFileNameA(module,path,MAX_PATH);
                char *name=strrchr(path,'\\');name=name?name+1:path;
                logmsg("DIAGNOSTIC stack+%03x: %s+%llx (%p)",i*8,name,(unsigned long long)(value-(ULONG_PTR)module),(void *)value);
            }else if(i<8)logmsg("DIAGNOSTIC stack+%03x: %p",i*8,(void *)value);
        }
    }
    InterlockedExchange(&trace_busy,0);
    return EXCEPTION_CONTINUE_SEARCH;
}
