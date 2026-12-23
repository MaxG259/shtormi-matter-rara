#include "PatchFile.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace rara {
std::optional<SampleStateValues> readMatter(const std::filesystem::path& path){
  try{
    std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return {};
    const auto n=in.tellg();if(n<=0||std::uint64_t(n)>sampleStateCap)return {};
    SampleState data(static_cast<std::size_t>(n));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),std::streamsize(data.size()))||in.peek()!=std::char_traits<char>::eof())return {};
    return decodeSampleState(data,false);
  }catch(...){return {};}
}
bool writeMatter(const std::filesystem::path& path,std::span<const std::uint8_t> bytes){
  if(path.empty()||bytes.empty()||bytes.size()>sampleStateCap)return false;
#ifdef _WIN32
  // Save dialog owns the chosen path and overwrite consent. Use a unique exclusive
  // sibling temporary file and atomic replacement; never truncate the destination on failure.
  try{
    static std::atomic<unsigned> sequence{0};std::filesystem::path temporary;HANDLE h=INVALID_HANDLE_VALUE;
    for(unsigned attempt=0;attempt<8&&h==INVALID_HANDLE_VALUE;++attempt){
      temporary=path;temporary+=L".rara-tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(sequence.fetch_add(1));
      h=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
      if(h==INVALID_HANDLE_VALUE&&GetLastError()!=ERROR_FILE_EXISTS&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    }
    if(h==INVALID_HANDLE_VALUE)return false;
    std::size_t pos=0;bool ok=true;
    while(pos<bytes.size()){
      DWORD n=0,want=DWORD(std::min<std::size_t>(bytes.size()-pos,1024u*1024u));
      if(!WriteFile(h,bytes.data()+pos,want,&n,nullptr)||!n||n>want){ok=false;break;}pos+=n;
    }
    if(ok)ok=FlushFileBuffers(h)!=0;CloseHandle(h);
    if(ok)ok=MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileW(temporary.c_str()); // only the file exclusively created by this call
    return ok;
  }catch(...){return false;}
#else
  // Application currently targets Windows only; do not pretend unsafe non-atomic export works.
  return false;
#endif
}
} // namespace rara
