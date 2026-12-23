#pragma once
#include "Core.h"
#include <array>
#include <cstdint>
namespace correction {
enum class Mode : unsigned { Off=0, Enabled=1, Zero=2 };
struct Plan {
 bool eligible{}, substitute{}; std::uint32_t sideband{};
 const char* reason="correction disabled";
 std::array<std::uint32_t,84> words{};
};
inline std::uint32_t reconstruct(std::uint32_t packed,std::uint32_t sideband,unsigned i) {
 return (packed>>16)|(((sideband>>(2*i))&3u)<<16);
}
// Native records pack a start (high 16) and triangle count (low 16).
// A start counts index-buffer entries, not triangles or distinct vertices.
// Each triangle consumes three entries. Packing entry 65538 as 2 sends
// an otherwise correct cut into unrelated earlier triangles (often torso).
// The original count, flags and geometry stay untouched. Only missing
// start bits can be supplied, never larger counts or wider vertex IDs.
inline Plan prepare(Mode mode,const diag::Context& c,const std::array<std::uint32_t,84>& w) {
 Plan p{};p.words=w;
 if(mode==Mode::Off)return p;
 auto reject=[&](const char* s){p.reason=s;return p;};
 if(!c.valid||!c.rangesValid)return reject("unknown source mapping");
 if(c.childCount>12)return reject("source child count exceeds shader records");
 if(w[32]!=1||w[33]==0||w[33]>12||w[34]!=c.entries)return reject("constant header mismatch");
 bool high=false;
 for(unsigned i=0;i<w[33];++i) {
  auto r=c.ranges[i];
  if(!r.valid)return reject("unknown active record");
  if(r.start>0x3ffff)return reject("start exceeds 18 bits");
  if(r.triangles>0xffff)return reject("count exceeds 16 bits");
  if(r.start%3)return reject("unaligned source start");
  if(std::uint64_t(r.start)+3ull*r.triangles>c.entries)return reject("source range out of bounds");
  // Empty rows may retain their packed start or be cleared by the engine.
  const auto packed=w[36+4*i];
  if(packed!=((r.start<<16)|r.triangles) && !(r.triangles==0 && packed==0))
   return reject("packed record differs from source");
  // Preserve all three native flag words, including disabled/empty records.
  for(unsigned f=1;f<=3;++f)if(w[36+4*i+f]>1)return reject("unknown record flag");
  // A one-past-end empty row is legal but selects no data. Even a high
  // source start must neither force substitution nor contribute bits.
  if(!r.triangles)continue;
  p.sideband|=((r.start>>16)&3u)<<(2*i);high|=r.start>65535;
 }
 if(mode==Mode::Zero&&high)return reject("zero-sideband test requires native-representable starts");
 p.eligible=true;p.substitute=high||mode==Mode::Zero;
 p.reason=p.substitute?"eligible; awaiting shader/resource validation":"native-representable operation";
 // Word 35 is cb0[8].w, unused by the pinned program, immediately before
 // the 12 four-word records. Two bits per record use 24 bits total.
 // Only the corrected path uploads this private copy. Zero is a replay mode.
 p.words[35]=mode==Mode::Zero?0:p.sideband;
 return p;
}
}

