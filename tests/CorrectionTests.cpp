#include "ShaderTransform.h"
#include "Correction.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
#include <source_location>
unsigned checks{};
void check(bool v,std::source_location at=std::source_location::current()){++checks;if(!v){std::cerr<<"FAIL "<<checks<<" "<<at.file_name()<<":"<<at.line()<<"\n";std::exit(1);}}
#include "ShaderReplay.h"
// Issue #2, srchnfnd's observed arm segment and a small mixed shape.
void emptySubsegments(){
 using namespace correction;
 diag::Context c{};c.valid=c.rangesValid=true;c.entries=139959;c.childCount=4;
 c.ranges[0]={111726,3525,true};c.ranges[1]={122301,3583,true};
 c.ranges[2]={133050,2303,true};c.ranges[3]={139959,0,true};
 std::array<std::uint32_t,84>w{};w[32]=1;w[33]=4;w[34]=c.entries;
 w[36]=0xB46E0DC5;w[40]=0xDDBD0DFF;w[44]=0x07BA08FF;
 auto plan=[&]{return prepare(Mode::Enabled,c,w);};
 for(auto word:{0u,139959u<<16}){
  w[48]=word;w[51]=1;
  auto p=plan();check(p.eligible&&p.substitute&&p.sideband==0x25);
  auto expected=w;expected[35]=0x25;check(p.words==expected);
  for(unsigned i=0;i<3;++i)check(reconstruct(w[36+i*4],p.sideband,i)==c.ranges[i].start);
  for(unsigned i=49;i<=51;++i){auto old=w[i];w[i]=2;check(!plan().eligible);w[i]=old;}
 }
 for(auto word:{1u,139956u<<16,(139959u<<16)|1u}){w[48]=word;check(!plan().eligible);}
 w[48]=0;
 for(auto row:{diag::Range{139959,0,false},diag::Range{139958,0,true},
               diag::Range{139962,0,true},diag::Range{262146,0,true}}){
  c.ranges[3]=row;check(!plan().eligible);
 }
 c.ranges[3]={139959,0,true};
 w[44]=0;check(!plan().eligible);w[44]=0x07BA08FE;check(!plan().eligible);
 w[44]=0x07BA0900;c.ranges[2].triangles=2304;check(!plan().eligible);
 c.ranges[0]={0,162,true};w[36]=162;c.ranges[1]={486,0,true};w[40]=0;
 c.ranges[2]={486,54,true};w[44]=(486u<<16)|54;
 for(unsigned end:{139959u,648u}){
  w[34]=c.entries=end;c.ranges[3]={end,0,true};
  for(auto word:{0u,end<<16}){
   w[48]=word;auto p=plan();check(p.eligible&&!p.substitute&&!p.sideband&&p.words==w);
  }
 }
}
int main(){
 emptySubsegments();
 using namespace correction;
 diag::Context c{};c.valid=c.rangesValid=true;c.entries=400000;
 std::array<std::uint32_t,84>w{};w[32]=1;w[33]=12;w[34]=c.entries;w[35]=0xdeadc0de;
 std::array<unsigned,12> starts{0,58020,64488,65535,65538,66309,67983,95535,101898,196608,262140,262143};
 for(unsigned i=0;i<12;++i){c.ranges[i]={starts[i],1,true};w[36+4*i]=(starts[i]<<16)|1;w[38+4*i]=i%2;}
 auto p=prepare(Mode::Enabled,c,w);check(p.eligible&&p.substitute);
 for(unsigned i=0;i<12;++i)check(reconstruct(w[36+4*i],p.sideband,i)==starts[i]);
 for(unsigned i=0;i<84;++i)if(i!=35)check(p.words[i]==w[i]);
 check(!prepare(Mode::Off,c,w).eligible);check(!prepare(Mode::Zero,c,w).eligible);
 c.ranges[0].start=262144;check(!prepare(Mode::Enabled,c,w).eligible);c.ranges[0]={0,65536,true};check(!prepare(Mode::Enabled,c,w).eligible);
 c.ranges[0]={1,1,true};check(!prepare(Mode::Enabled,c,w).eligible);
 c.ranges[0]={0,1,false};check(!prepare(Mode::Enabled,c,w).eligible);
 c.ranges[0]={399999,1,true};check(!prepare(Mode::Enabled,c,w).eligible);
 c.ranges[0]={0,0,true};w[36]=0;check(prepare(Mode::Enabled,c,w).eligible);
 w[33]=1;auto low=prepare(Mode::Enabled,c,w);check(low.eligible&&!low.substitute);
 auto zero=prepare(Mode::Zero,c,w);check(zero.eligible&&zero.substitute&&zero.words[35]==0);
 w[33]=13;check(!prepare(Mode::Enabled,c,w).eligible);w[33]=1;
 w[37]=2;check(!prepare(Mode::Enabled,c,w).eligible);w[37]=0;
 std::ifstream f("validation/shader/native.dxbc",std::ios::binary);std::vector<unsigned char>b{std::istreambuf_iterator<char>(f),{}},v;
 check(transform(b,v));check(shaderContract(b,false));check(shaderContract(v,true));
 DWORD h[4]{};CalculateDXBCChecksum(b.data(),b.size(),h);check(memcmp(h,b.data()+4,16)==0);
 CalculateDXBCChecksum(v.data(),v.size(),h);check(memcmp(h,v.data()+4,16)==0);
 auto bad=b;bad[90]^=1;std::vector<unsigned char>rejected;check(!transform(bad,rejected));
 // Every original instruction byte is retained; only temp declaration/length change.
 auto restored=v;restored.erase(restored.begin()+84+478*4,restored.begin()+84+478*4+144);
 put(restored,24,b.size());put(restored,80,89548);put(restored,88,22387);put(restored,84+41*4,73);
 memcpy(restored.data()+4,b.data()+4,16);check(restored==b);
 std::ofstream("validation/shader/corrected.dxbc",std::ios::binary).write((char*)v.data(),v.size());
 Com<ID3DBlob> asmBlob;check(SUCCEEDED(D3DDisassemble(v.data(),v.size(),0,nullptr,asmBlob.put())));
 std::ofstream("validation/shader/corrected.asm").write((char*)asmBlob.p->GetBufferPointer(),asmBlob.p->GetBufferSize());
 Com<ID3D11Device>device;Com<ID3D11DeviceContext>context;D3D_FEATURE_LEVEL level{};
 HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.put(),&level,context.put());
 check(SUCCEEDED(hr));Com<ID3D11ComputeShader> original,corrected;
 check(SUCCEEDED(device.p->CreateComputeShader(b.data(),b.size(),nullptr,original.put())));
 check(SUCCEEDED(device.p->CreateComputeShader(v.data(),v.size(),nullptr,corrected.put())));
 differential(device.p,context.p,original.p,corrected.p,b);
 std::ofstream("validation/shader-validation.json")<<"{\"checks\":"<<checks<<",\"native_sha256\":\""<<sha256(b.data(),b.size())
  <<"\",\"variant_sha256\":\""<<sha256(v.data(),v.size())<<"\",\"variant_bytes\":"<<v.size()
  <<",\"stock_instructions_preserved\":true,\"checksum_validated\":true,\"d3d11_warp_creation_passed\":true,\"gameplay\":false}\n";
 std::cout<<"PASS "<<checks<<" correction/shader checks; native + corrected shaders created on D3D11 WARP\n";
}

