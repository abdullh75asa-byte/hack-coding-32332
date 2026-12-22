#include <windows.h>
#include <TlHelp32.h>
#include <psapi.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#pragma comment(lib,"psapi.lib")
int main(){
  setvbuf(stdout,nullptr,_IONBF,0);
  DWORD pid=0; HANDLE s=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  PROCESSENTRY32W pe{}; pe.dwSize=sizeof(pe);
  if(Process32FirstW(s,&pe)){ do{ char n[260]={}; WideCharToMultiByte(CP_UTF8,0,pe.szExeFile,-1,n,260,0,0);
    if(strstr(n,"GTAProcess")){pid=pe.th32ProcessID;break;} }while(Process32NextW(s,&pe)); }
  CloseHandle(s);
  if(!pid){printf("yok\n");return 1;}
  HANDLE h=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
  HMODULE m[1024]; DWORD need=0; EnumProcessModules(h,m,sizeof m,&need);
  char nm[MAX_PATH];
  printf("modul sayisi=%lu\n", need/sizeof(HMODULE));
  for(int i=0;i<(int)(need/sizeof(HMODULE));i++){
    MODULEINFO mi{}; GetModuleInformation(h,m[i],&mi,sizeof(mi));
    GetModuleBaseNameA(h,m[i],nm,MAX_PATH);
    printf("[%d] %-38s base=0x%llX size=0x%X\n",i,nm,(unsigned long long)(uintptr_t)mi.lpBaseOfDll,mi.SizeOfImage);
  }
  // GTApoc isleminin .text sectionini oku
  uintptr_t base=0; DWORD sz=0;
  for(int i=0;i<(int)(need/sizeof(HMODULE));i++){
    MODULEINFO mi{}; GetModuleInformation(h,m[i],&mi,sizeof(mi));
    GetModuleBaseNameA(h,m[i],nm,MAX_PATH);
    if(strstr(nm,"GTAProcess")){base=(uintptr_t)mi.lpBaseOfDll; sz=mi.SizeOfImage;}
  }
  BYTE dos[64]; SIZE_T got=0;
  BOOL ok=ReadProcessMemory(h,(LPCVOID)base,dos,64,&got);
  printf("\nRPM PE hdr: ok=%d got=%lu e_magic=0x%X\n",ok,got,ok?*(WORD*)dos:0);
  if(ok){
    int32_t lf=*(int32_t*)(dos+0x3C);
    BYTE nt[300]; ReadProcessMemory(h,(LPCVOID)(base+lf),nt,300,&got);
    WORD ns=*(WORD*)(nt+6), so=*(WORD*)(nt+20);
    printf("sections=%u sizeOptHdr=%u\n",ns,so);
    for(WORD i=0;i<ns;i++){
      BYTE* sh=(BYTE*)(nt+24+so+i*40);
      char nmz[9]={}; memcpy(nmz,sh,8);
      DWORD ch=*(DWORD*)(sh+36), vs=*(DWORD*)(sh+8);
      printf("  %-8s VSz=0x%X ch=0x%X %s\n",nmz,vs,ch,(ch&0x20000000)?"EXEC":"");
    }
  }
  CloseHandle(h); return 0;
}

