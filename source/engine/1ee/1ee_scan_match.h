#pragma once
namespace ff_input {
// Primary virtual bindings accept the extended/non-extended alias;
// parallel bindings match the exact tick-assigned scan code.
inline bool live_scan_matches(unsigned short raw,unsigned char scan,bool aliases) {
  if(!raw || !scan) return false;
  const unsigned char code=(raw&127)|((raw&0xff00)?128:0);
  return aliases?(code&127)==(scan&127):code==scan;
}
}
