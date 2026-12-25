// remake_script_start_test: rtScriptGlobalStart (port/remake_script.h) on a script file made up here: numbers, lists,
// records, texts, and every start it must refuse. No remake file, name or number: the module is written byte by byte in
// the layout the reader reads.
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/remake_script.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

std::string gFile; // the made-up file, "" none (no linked copy)
int gReads, gBad;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAILED: %s\n", what);
    gBad++;
  }
}

// --- the writer
struct Out {
  std::string b;
  void u8(int v) { b += char(v); }
  void enc(int64_t v) { // (always the long form: 0x7F and eight bytes, bit 7 the sign)
    const uint64_t u = v < 0 ? uint64_t(-v) : uint64_t(v);
    u8(v < 0 ? 0xFF : 0x7F);
    for (int i = 7; i >= 0; i--) {
      u8(int(u >> (8 * i)) & 0xFF);
    }
  }
  void str(const std::string& s) {
    enc(int64_t(s.size()) << 1);
    b += s;
  }
};

// AngelScript 2.35's instructions used here (as_bytecode's numbers)
enum { PshC4 = 2, PSF = 4, RET = 10, CALLSYS = 61, SetV4 = 77, PGA = 98, ADDi = 115, SetG4 = 136,
       AllocMem = 189, PshListElmnt = 191 };
enum { T_INT = 68, T_FLOAT = 79, T_VOID = 80 };
struct I {
  int op;
  std::vector<int64_t> a;
};
struct G {
  std::string name;
  int type;
  std::vector<I> code;
};

void type(Out& o, int tok) {
  o.enc(0);
  o.enc(tok);
  o.u8(0);
}

// one function's head: name, returns void, no parameters, kind, no class, namespace
void head(Out& o, const std::string& name, int kind) {
  o.str(name);
  type(o, T_VOID);
  o.enc(0);
  o.enc(kind);
  o.u8(0);
  o.str("");
}

std::string module(const std::vector<G>& globals, const std::vector<std::string>& funcs,
                   const std::vector<std::string>& texts) {
  Out o;
  o.enc(1); // no debug info
  for (int i = 0; i < 4; i++) {
    o.enc(0); // enums, classes, function types, typedefs
  }
  o.enc(int64_t(globals.size()));
  for (const G& g : globals) {
    o.str(g.name);
    o.str("made");
    type(o, g.type);
    o.u8('f');
    head(o, "", 1);
    o.u8(0); // no flags
    o.enc(int64_t(g.code.size()));
    for (const I& i : g.code) {
      o.u8(i.op);
      for (int64_t a : i.a) {
        o.enc(a);
      }
    }
    o.enc(0); // variable space
  }
  for (int i = 0; i < 5; i++) {
    o.enc(0); // functions, global functions, binds, used types, type ids
  }
  o.enc(int64_t(funcs.size()));
  for (const std::string& f : funcs) {
    o.u8('m');
    head(o, f, 0);
  }
  o.enc(int64_t(globals.size()));
  for (const G& g : globals) {
    o.str(g.name);
    o.str("made");
    type(o, g.type);
    o.u8(0);
  }
  o.enc(int64_t(texts.size()));
  for (const std::string& t : texts) {
    o.str(t);
  }
  o.enc(0); // properties
  std::string file = std::string("ASF\0", 4);
  auto le = [&](uint32_t v) {
    for (int i = 0; i < 4; i++) {
      file += char(v >> (8 * i));
    }
  };
  le(16);
  le(uint32_t(o.b.size()));
  le(0);
  return file + o.b;
}

std::string key(const char* name) {
  char k[20];
  return rtNameKey(name, k);
}
int64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return int64_t(int32_t(u));
}

} // namespace

// --- what the reader stands on, made up here too
extern "C" {
void* rtRemakeReadFile(const char* rel, size_t* size) {
  *size = 0;
  if (gFile.empty() || std::strcmp(rel, "script/made/up.bin") != 0) {
    return nullptr;
  }
  gReads++;
  void* p = std::malloc(gFile.size());
  std::memcpy(p, gFile.data(), gFile.size());
  *size = gFile.size();
  return p;
}
void rtRemakeSetRoot(const char*) {}
uint64_t rtNameHash(const char* s, size_t n) {
  uint64_t h = 0xCBF29CE484222325ull;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ uint8_t(s[i])) * 0x100000001B3ull;
  }
  return h;
}
const char* rtNameKey(const char* name, char out[20]) {
  std::snprintf(out, 20, "#h%016llx", static_cast<unsigned long long>(rtNameHash(name, std::strlen(name))));
  return out;
}
int rtNameHasKey(const char* s) { return std::strncmp(s, "#h", 2) == 0; }
const char* rtNameOf(const char* s) { return s; }
int rtNameEq(const char* committed, const char* name) {
  char k[20];
  return std::strcmp(committed, rtNameHasKey(committed) ? rtNameKey(name, k) : name) == 0;
}
int rtNameEndsWith(const char*, const char*) { return 0; }
void rtNameSeen(const char*, size_t) {}
// (the reader's other parts, never asked here)
RtElf* rtElfLoad(const char*) { return nullptr; }
void rtElfFree(RtElf*) {}
const RtSym* rtElfSymSuffix(const RtElf*, const char*) { return nullptr; }
long rtElfNum(const RtElf*, const char*) { return -1; }
const char* rtElfStr(const RtElf*, const RtSym*, uint64_t) { return nullptr; }
int rtElfCheckTable(const char*, const RtSym*, uint64_t, long) { return 0; }
void rtRemakeFilesKey(const char* const*, int, char* out, size_t) { out[0] = '\0'; }
void rtMark(const char*, ...) {}
}

int main() {
  // (a global's pointer is its place in the used globals * 2 + 1, a text's its place in the texts * 2)
  const std::vector<G> globals = {
      {"whole", T_INT, {{SetG4, {1, -7}}, {RET, {0}}}},
      {"share", T_FLOAT, {{SetG4, {3, bits(0.25f)}}, {RET, {0}}}},
      {"plain", T_INT, {{AllocMem, {2, 24}}, {SetV4, {3, 10}}, {PshListElmnt, {2, 4}}, {SetV4, {3, 20}},
                        {PshListElmnt, {2, 8}}, {SetV4, {3, 30}}, {RET, {0}}}},
      {"records", T_INT, {{PGA, {7}}, {PshC4, {60}}, {PGA, {0}}, {CALLSYS, {0}}, {PshC4, {40}}, {PGA, {2}}, {CALLSYS, {0}},
                          {RET, {0}}}},
      {"rolled", T_INT, {{PshC4, {6}}, {CALLSYS, {1}}, {RET, {0}}}},
      {"summed", T_INT, {{SetV4, {1, 2}}, {SetV4, {2, 3}}, {ADDi, {1, 1, 2}}, {RET, {0}}}},
      {"other", T_INT, {{PGA, {1}}, {RET, {0}}}},
      {"long", T_INT, {{PGA, {4}}, {RET, {0}}}},
      {"empty", T_INT, {{PSF, {1}}, {RET, {0}}}},
  };
  const std::string whole = module(globals, {"$beh3", "roll"}, {"first", "second", std::string(64, 'x')});
  const char* rel = "script/made/up.bin";
  RtScriptStart v[8];
  std::memset(v, 0x55, sizeof(v));

  check(rtScriptGlobalStart(rel, key("whole").c_str(), 0, -9, 9, v, 8) == 0 && gReads == 0, "nothing without a linked copy");
  gFile = whole;
  check(rtScriptGlobalStart(rel, key("whole").c_str(), 0, -9, 9, v, 8) == 1 && v[0].i == -7 && v[0].f == -7.0f &&
            !v[0].isText && v[0].text[0] == '\0', "a whole number");
  check(rtScriptGlobalStart(rel, key("made::whole").c_str(), 0, -9, 9, v, 8) == 1, "by its full name's key");
  check(rtScriptGlobalStart(rel, key("share").c_str(), 1, 0, 1, v, 8) == 1 && v[0].f == 0.25f, "a float");
  check(rtScriptGlobalStart(rel, key("plain").c_str(), 0, 0, 100, v, 8) == 3 && v[0].i == 10 && v[1].i == 20 && v[2].i == 30,
        "a list of numbers");
  check(rtScriptGlobalStart(rel, key("plain").c_str(), 0, 0, 100, v, 3) == 3, "a list that just fits");
  check(rtScriptGlobalStart(rel, key("records").c_str(), 0, 0, 100, v, 8) == 4 && v[0].i == 60 && v[1].isText &&
            std::strcmp(v[1].text, "first") == 0 && v[2].i == 40 && std::strcmp(v[3].text, "second") == 0,
        "a list of records, number and text");
  std::memset(v, 0x55, sizeof(v));
  RtScriptStart before[8];
  std::memcpy(before, v, sizeof(v));
  check(rtScriptGlobalStart(rel, key("plain").c_str(), 0, 0, 25, v, 8) == 0, "a list with one number out of range");
  check(rtScriptGlobalStart(rel, key("plain").c_str(), 0, 0, 100, v, 2) == 0, "a list too long for the caller");
  check(rtScriptGlobalStart(rel, key("whole").c_str(), 1, -9, 9, v, 8) == 0, "a whole number asked for as a float");
  check(rtScriptGlobalStart(rel, key("share").c_str(), 0, 0, 1e12, v, 8) == 0, "a float asked for as a whole number");
  check(rtScriptGlobalStart(rel, key("rolled").c_str(), 0, 0, 100, v, 8) == 0, "a function's answer");
  check(rtScriptGlobalStart(rel, key("summed").c_str(), 0, 0, 100, v, 8) == 0, "a sum");
  check(rtScriptGlobalStart(rel, key("other").c_str(), 0, 0, 100, v, 8) == 0, "another global's value");
  check(rtScriptGlobalStart(rel, key("long").c_str(), 0, 0, 100, v, 8) == 0, "a text too long");
  check(rtScriptGlobalStart(rel, key("empty").c_str(), 0, 0, 100, v, 8) == 0, "no value");
  check(rtScriptGlobalStart(rel, key("nobody").c_str(), 0, 0, 100, v, 8) == 0, "no such global");
  check(rtScriptGlobalStart("script/made/down.bin", key("whole").c_str(), 0, -9, 9, v, 8) == 0, "no such file");
  check(rtScriptGlobalStart(rel, nullptr, 0, 0, 1, v, 8) == 0 && rtScriptGlobalStart(rel, "whole", 0, 0, 1, nullptr, 8) == 0,
        "nothing asked");
  for (size_t cut = 0; cut < whole.size(); cut++) { // (a damaged file: cut anywhere)
    gFile = whole.substr(0, cut);
    if (rtScriptGlobalStart(rel, "whole", 0, -9, 9, v, 8) != 0) {
      check(false, "a cut file");
      break;
    }
  }
  check(std::memcmp(before, v, sizeof(v)) == 0, "a refused start leaves the caller's list alone");
  std::printf(gBad == 0 ? "remake_script_start_test: OK\n" : "remake_script_start_test: %d failed\n", gBad);
  return gBad != 0;
}
