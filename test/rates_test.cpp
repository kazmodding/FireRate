#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static void logf(const char* f, ...) { va_list a; va_start(a,f); vprintf(f,a); va_end(a); puts(""); }
struct Weapon { std::vector<uint32_t> hashes; };
#include "../src/rates.inc"
int wmain(int, wchar_t** v) {
    InitializeCriticalSection(&mem::g_lock);
    FILE* f=_wfopen(v[1],L"rb"); fseek(f,0,SEEK_END); long n=ftell(f); rewind(f);
    std::vector<uint8_t> o(n); fread(o.data(),1,n,f); fclose(f);
    auto* m=(uint8_t*)VirtualAlloc((void*)0x12C800000ull,n+64,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!m) { puts("alloc failed"); return 2; }
    memcpy(m,o.data(),n); memset(o.data(),0,0); // keep o
    std::vector<uint8_t> ref(m,m+n); SecureZeroMemory(o.data(),n);
    auto scan=[&]{ mem::startScan("test"); while(mem::g_busy) Sleep(5); };
    scan(); int bad=0;
    int inBlob=0; for(auto&x:mem::g_found) inBlob+= x.addr>=(uintptr_t)m && x.addr<(uintptr_t)m+n;
    printf("in the file copy: %d\n",inBlob); bad+= inBlob!=mem::kTableCount;
    for(int i=0;i<mem::kSlotCount;i++){ float b=0; std::vector<uint8_t> pre(m,m+n);
        auto r=mem::put(i,0.123f,&b); int diff=0,at=-1; for(long k=0;k<n;k++) if(pre[k]!=m[k]){diff++; if(at<0)at=k;}
        bool ok=r==mem::kWritten && b==mem::kSlots[i].vanilla && diff>0 && diff<=4; bad+=!ok;
        printf("slot %2d was %.4f changed %d byte(s) at 0x%x %s\n",i,b,diff,at,ok?"ok":"WRONG"); }
    scan(); bad+=mem::g_found.size()<(size_t)mem::kTableCount; printf("found again after changes: %zu\n",mem::g_found.size());
    mem::restoreAll(); bool same=!memcmp(m,ref.data(),n); printf("restored byte for byte: %s\n",same?"yes":"NO"); bad+=!same;
    m[0x43118-24]^=1; bad+=mem::put(0,0.2f,nullptr)!=mem::kNotFound; puts("damaged fingerprint refused");
    printf("%s\n",bad?"FAIL":"PASS"); return bad;
}
