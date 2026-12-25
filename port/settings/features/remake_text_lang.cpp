// Language > Text from the remake (port/include/port/remake_text_lang.h; GitHub #73).
// Off by default; greyed until a remake is linked (Your games > Link the remake).
#include "port/remake_text_lang.h"
#include "port/large_text.h"
#include "port/mod_host.h"
#include "port/mods.h"
#include "port/postgame_extra.h"
#include "port/remake_names.h"
#include "port/remake_text.h"
#include "port/remake_vivian.h"
#include "port/settings.h"
#include "port/tr.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

constexpr int kTextSize = 2048;
// a speech line's columns at most (as Paper Cut's own speech, battlex_aurora.c SPEECH_COLS); fewer where the game's
// font measures a line wider than the bubble (portMsgPagesOverflow, the page guard's measure), down to kSpeechColsMin
constexpr int kSpeechCols = 30;
constexpr int kSpeechColsMin = 18;
constexpr int kSpeechLines = 3;

int* sOn;
int sActiveLang = -1;
std::unordered_set<std::string> sMissed;
std::vector<std::string> sSetTags;
std::unordered_map<std::string, int> sCols; // a tag's columns as last found (its next look starts there)

// A value the script puts in a message: its kind. 'n' a number, 's' a name (an item's, a partner's...), 'p' a
// plural's ending, 'a' an article, 'A' an article and an item's name at once (the disc's <AN_ITEM>, <Ein_ITEM>...),
// 'x' one only the remake fills (a number it reads from the game's data itself). 0: none, a tag of the look.
struct Slot {
  std::string text; // the disc's own (%d, %s, <NUM>, <ITEM>, <S>...)
  char kind;
};

struct TagState {
  int dynamic = 0;
  std::vector<Slot> slots; // the disc's, in order
  size_t next = 0;         // the next of them to fill
  bool articleOpen = false; // (an 'A' slot written for the remake's article: its item's name is in it)
  bool mismatch = false;
  std::string remakeKinds; // (the log's)
  // the letters' look, as the remake's tags have it now (GitHub #73; each ends in the text's closing tags, closeLook)
  bool looks = true; // (false: its sizes left out, in a window the disc gives a size of its own)
  int size = 100;    // percent
  bool sized = false; // (a size anywhere in the text)
  bool colour = false, shake = false, wave = false, speed = false;
  bool darkPale = false; // (a colour made for the remake's dark window goes darker: remakeColour)
};

// the letters' colour (red, green, blue, opacity) as the game's tag: black, white and the greys are the window's own
// letters in the remake (black on a light window, white on a dark one), so the game's window keeps its own; a pale one,
// made for the dark window, is darkened to read on a light one (its hue kept) unless the disc's line has a pale one too
int remakeColour(TagState* st, const unsigned char* c, char* out, size_t outSize) {
  if (c[0] == c[1] && c[1] == c[2] && (c[0] < 0x20 || c[0] > 0xE0)) {
    const bool was = st->colour;
    st->colour = false;
    return was ? std::snprintf(out, outSize, "</col>") : 0;
  }
  float rgb[3] = {float(c[0]), float(c[1]), float(c[2])};
  const float luma = 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
  if (st->darkPale && luma > 150.0f) {
    const float low = std::min({rgb[0], rgb[1], rgb[2]});
    float after = 0.0f;
    for (float& v : rgb) {
      v = (v - low) * 255.0f / std::max(1.0f, 255.0f - low); // (its hue at full strength)
    }
    after = 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
    const float k = after > 90.0f ? 90.0f / after : 1.0f;
    for (float& v : rgb) {
      v *= k;
    }
  }
  st->colour = true;
  return std::snprintf(out, outSize, "<col %02x%02x%02xff>", unsigned(rgb[0]), unsigned(rgb[1]), unsigned(rgb[2]));
}

// the disc's text has a pale letter colour itself (its window is a dark one)
bool discPale(const char* original) {
  for (const char* p = original; p != nullptr && (p = std::strstr(p, "<col ")) != nullptr; p += 5) {
    unsigned c = 0;
    if (std::sscanf(p + 5, "%x", &c) == 1 &&
        0.299f * float(c >> 24) + 0.587f * float((c >> 16) & 0xFF) + 0.114f * float((c >> 8) & 0xFF) > 150.0f) {
      return true;
    }
  }
  return false;
}

// the disc text's values, in order: its % conversions and the item and number markers evt_msg.c fills
std::vector<Slot> discSlots(const char* original) {
  std::vector<Slot> out;
  for (const char* p = original; p != nullptr && *p != '\0'; p++) {
    if (*p == '%') {
      if (p[1] == '%') {
        p++;
        continue;
      }
      const char* q = p + 1;
      while (*q != '\0' && std::strchr("-+ #0123456789.lh", *q) != nullptr) {
        q++;
      }
      if (*q == '\0') {
        break;
      }
      out.push_back({std::string(p, static_cast<size_t>(q + 1 - p)), *q == 's' || *q == 'c' ? 's' : 'n'});
      p = q;
    } else if (*p == '<') {
      const char* end = std::strchr(p, '>');
      if (end == nullptr) {
        break;
      }
      const std::string name(p + 1, static_cast<size_t>(end - p - 1));
      const std::string whole(p, static_cast<size_t>(end + 1 - p));
      if (name == "NUM") {
        out.push_back({whole, 'n'});
      } else if (name == "S") {
        out.push_back({whole, 'p'});
      } else if (name == "AN") {
        out.push_back({whole, 'a'});
      } else if (name == "ITEM") {
        out.push_back({whole, 's'});
      } else if (name.size() > 5 && name.compare(name.size() - 5, 5, "_ITEM") == 0) {
        out.push_back({whole, 'A'});
      }
      p = end;
    }
  }
  return out;
}

// the remake's value tags (MSBT group.type): what each is
char remakeSlotKind(int group, int type) {
  if ((group == 7 && type == 0) || (group == 3 && (type == 0 || type == 15 || type == 16))) {
    return 'n';
  }
  if (group == 7 && type == 3) {
    return 'p';
  }
  if (group == 6 && type == 0) {
    return 'a';
  }
  if (group == 6 || (group == 3 && (type == 11 || type == 12 || type == 14))) {
    return 's';
  }
  if (group == 7 || (group == 3 && type == 13)) {
    return 'x';
  }
  return 0;
}

// a remake value tag: the disc's own in its place, when the disc's next one is of its kind (a plural's ending or an
// article the remake leaves out is passed over); else the text can't be filled as the script fills the disc's
int fillSlot(TagState* st, char kind, char* out, size_t outSize) {
  st->remakeKinds += kind;
  if (st->articleOpen && kind == 's') {
    st->articleOpen = false; // (the item's name: in the 'A' written for its article)
    return 0;
  }
  st->articleOpen = false;
  while (st->next < st->slots.size()) {
    const Slot& slot = st->slots[st->next];
    const bool fits = slot.kind == kind || (slot.kind == 'A' && (kind == 'a' || kind == 's'));
    if (fits) {
      st->articleOpen = slot.kind == 'A' && kind == 'a';
      st->next++;
      return std::snprintf(out, outSize, "%s", slot.text.c_str());
    }
    if (slot.kind == 'a' && kind == 's' && st->next + 1 < st->slots.size() && st->slots[st->next + 1].kind == 's') {
      // (the remake's item name with its article in it, "You got <item>": the disc's <AN> and <ITEM> both)
      const std::string both = slot.text + st->slots[st->next + 1].text;
      st->next += 2;
      return std::snprintf(out, outSize, "%s", both.c_str());
    }
    if (slot.kind == 'p' || slot.kind == 'a') {
      st->next++; // (the disc's plural ending or article, the remake's words without one)
      continue;
    }
    break;
  }
  st->mismatch = true;
  return 0;
}

int remakeTag(void* user, int close, int group, int type, const unsigned char* params, int size, char* out,
              size_t outSize) {
  auto* st = static_cast<TagState*>(user);
  if (close) {
    return 0;
  }
  if (const char kind = remakeSlotKind(group, type)) {
    return fillSlot(st, kind, out, outSize);
  }
  if (group == 1 && type == 0 && size >= 4) {
    const unsigned ms = params[0] | (params[1] << 8) | (params[2] << 16) | (static_cast<unsigned>(params[3]) << 24);
    return std::snprintf(out, outSize, "<wait %u>", ms);
  }
  if (group == 1 && type == 5) {
    return std::snprintf(out, outSize, "<k>");
  }
  if (group == 0 && type == 4) {
    // (the letters' pace ends with its page; size, colour, shaking and waving go on over it)
    const bool pace = st->speed;
    st->speed = false;
    return std::snprintf(out, outSize, pace ? "<p></speed>" : "<p>");
  }
  if (group == 0 && type == 2 && size >= 2) {
    const int percent = st->looks ? std::clamp(params[0] | (params[1] << 8), 25, 300) : 100;
    if (percent == st->size) {
      return 0;
    }
    st->size = percent;
    st->sized = true;
    return percent == 100 ? std::snprintf(out, outSize, "</scale>")
                          : std::snprintf(out, outSize, "<scale %.2f>", double(percent) / 100.0);
  }
  if (group == 0 && type == 3 && size >= 4) {
    return remakeColour(st, params, out, outSize);
  }
  if (group == 3 && (type == 9 || type == 10) && size >= 4) {
    bool& now = type == 9 ? st->shake : st->wave;
    const bool on = (params[0] | params[1] | params[2] | params[3]) != 0;
    if (on == now) {
      return 0;
    }
    now = on;
    return std::snprintf(out, outSize, "<%s%s>", on ? "" : "/", type == 9 ? "shake" : "wave");
  }
  if (group == 1 && type == 3 && size >= 4) {
    // milliseconds a letter: 0 all at once, below 0 back to the window's own pace
    const int ms = int(unsigned(params[0]) | (unsigned(params[1]) << 8) | (unsigned(params[2]) << 16) |
                       (unsigned(params[3]) << 24));
    if (ms < 0) {
      const bool was = st->speed;
      st->speed = false;
      return was ? std::snprintf(out, outSize, "</speed>") : 0;
    }
    st->speed = true;
    return std::snprintf(out, outSize, "<speed %d>", ms);
  }
  if (group == 3 && type == 7 && size >= 4) {
    float scale = 1.0f;
    std::memcpy(&scale, params, 4);
    if (scale > 1.01f && !st->dynamic) {
      st->dynamic = 1;
      return std::snprintf(out, outSize, "<dynamic 3>");
    }
    if (scale <= 1.01f && st->dynamic) {
      st->dynamic = 0;
      return std::snprintf(out, outSize, "</dynamic>");
    }
    return 0;
  }
  return 0;
}

// ---- the button pictures ----
//
// The remake writes a button as one private-use letter. The game draws its own <icon ...>, which follows the player's
// controller, keyboard or touch prompts. The disc's line for the same tag says which button does it HERE (the remake
// turns paper-thin with ZR, the game with R), so its icon is taken where it has one: the same button's; for a shoulder
// button also the line's next one that no letter names; a line whose disc text shows none takes the usual picture.
struct Button {
  unsigned code;
  const char* name;   // the game's icon
  const char* speech; // its size and place in a message window (the disc's usual)
  const char* menu;   // in the menus' text (fontmgr.c): the speech's drew a line low there
  bool shown;         // (false: only by the disc's own icon, nothing without one)
};
constexpr Button kButtons[] = {
    {0xE0E0, "PAD_A", "0.6 -20 34 -10", "0.6 1 2 6", true},
    {0xE0E1, "PAD_B", "0.6 -20 34 -10", "0.6 1 0 6", true},
    {0xE0E2, "PAD_X_ON", "0.5 -20 35 -10", "0.45 0 3 2", true},
    {0xE0E3, "PAD_Y_ON", "0.5 -20 35 -10", "0.45 0 3 2", true},
    {0xE0E4, "BUTTON_L", "0.5 -21 36 -10", "0.5 1 0 6", true},
    {0xE0E5, "BUTTON_R", "0.5 -21 36 -10", "0.5 1 0 6", true},
    {0xE0E6, "BUTTON_L", "0.5 -21 36 -10", "0.5 1 0 6", false},
    {0xE0E7, "PAD_Z_OFF", "0.5 -22 34 -10", "0.5 1 0 6", true},
    {0xE0F1, "ANM_PAD_START", "0.8 -21 34 -10", nullptr, true},
    {0xE101, "STICK", "0.6 -30 45 -10", "0.6 -4 12 -6", true},
    {0xE200, "AC_ON", "0.6 2 2 6", "0.6 2 2 6", false}, // (its picture isn't known: the disc's light in its place)
};

const Button* buttonOf(unsigned code) {
  for (const Button& b : kButtons) {
    if (b.code == code) {
      return &b;
    }
  }
  return nullptr;
}

// what an icon stands for: 1 a button, 2 the stick, 3 the action command's light, 0 anything else (a heart, a key)
int iconKind(const std::string& name) {
  if (name.find("STICK") != std::string::npos) {
    return 2;
  }
  if (name == "AC_ON") {
    return 3;
  }
  return name.rfind("PAD_", 0) == 0 || name.rfind("BUTTON_", 0) == 0 || name.rfind("ANM_PAD_", 0) == 0 ? 1 : 0;
}

// a button's name without its picture's kind: "ANM_PAD_A", "PAD_A_ON" -> "PAD_A"; Start's two names one
std::string plainIcon(std::string name) {
  if (name.rfind("ANM_", 0) == 0) {
    name.erase(0, 4);
  }
  for (const char* end : {"_OFF", "_ON"}) {
    const size_t n = std::strlen(end);
    if (name.size() > n && name.compare(name.size() - n, n, end) == 0) {
      name.resize(name.size() - n);
    }
  }
  return name == "PAD_START" ? "PAD_ST" : name;
}

// the UTF-8 letter of three bytes at p in the private-use block, 0 for any other
unsigned privateLetter(const char* p) {
  const auto* u = reinterpret_cast<const unsigned char*>(p);
  if (!((u[0] == 0xEE || (u[0] == 0xEF && u[1] < 0xA4)) && u[1] >= 0x80 && u[2] >= 0x80)) {
    return 0;
  }
  return (unsigned(u[0] & 0x0F) << 12) | (unsigned(u[1] & 0x3F) << 6) | unsigned(u[2] & 0x3F);
}

// each button letter of the remake's text -> the icon tag it draws ("" none)
std::unordered_map<unsigned, std::string> buttonIcons(const char* text, const char* original, bool speech) {
  std::vector<std::pair<std::string, std::string>> disc; // (name, its whole tag), each once
  for (const char* p = original; p != nullptr && (p = std::strstr(p, "<icon ")) != nullptr; p++) {
    const char* end = std::strchr(p, '>');
    if (end == nullptr) {
      break;
    }
    const std::string whole(p, size_t(end + 1 - p));
    const std::string name = whole.substr(6, whole.find_first_of(" >", 6) - 6);
    if (iconKind(name) != 0 && std::none_of(disc.begin(), disc.end(), [&](const auto& d) { return d.first == name; })) {
      disc.emplace_back(name, whole);
    }
  }
  std::vector<const Button*> asked;
  for (const char* p = text; *p != '\0'; p++) {
    const Button* b = buttonOf(privateLetter(p));
    if (b != nullptr && std::find(asked.begin(), asked.end(), b) == asked.end()) {
      asked.push_back(b);
    }
  }
  std::unordered_map<unsigned, std::string> out;
  for (const bool same : {true, false}) { // (the same button's first, then what is left in order)
    for (const Button* b : asked) {
      if (out.count(b->code) != 0) {
        continue;
      }
      const auto it = std::find_if(disc.begin(), disc.end(), [&](const auto& d) {
        const bool any = (b->code >= 0xE0E4 && b->code <= 0xE0E7) || iconKind(b->name) != 1;
        return same ? plainIcon(d.first) == plainIcon(b->name) && b->shown
                    : any && iconKind(d.first) == iconKind(b->name);
      });
      if (it != disc.end()) {
        out[b->code] = it->second;
        disc.erase(it);
      }
    }
  }
  for (const Button* b : asked) {
    if (out.count(b->code) == 0) {
      const char* place = speech ? b->speech : b->menu;
      const char* name = !speech && b->code == 0xE0F1 ? "PAD_ST_OFF" : b->name;
      out[b->code] = b->shown ? std::string("<icon ") + name + " " + (place != nullptr ? place : "0.45 0 3 2") + ">" : "";
    }
  }
  return out;
}

// the remake's text as the game's letters: its buttons and symbols in, its line breaks spaces (laid out again after).
// speech: a message window's text (msgdrv.c: its key waits and pages); the menus' is fontmgr.c's
std::string tidy(const char* in, const char* original, bool cjk, bool speech) {
  const std::unordered_map<unsigned, std::string> icons = buttonIcons(in, original, speech);
  std::string out;
  for (const char* p = in; *p != '\0';) {
    if (const unsigned code = privateLetter(p); code != 0) {
      if (const auto it = icons.find(code); it != icons.end()) {
        out += it->second;
      } else if (code == 0xE201) {
        out += "\xC3\x97"; // (the multiply sign)
      } else if (!cjk && (code == 0xE202 || code == 0xE203)) {
        out += code == 0xE202 ? "\xC2\xA4" : "\xC3\x9E"; // (the disc's own symbols: its font has them at A4 and DE)
      }
      p += 3;
      continue;
    }
    if (*p == '\n') {
      p++;
      if (!cjk && !out.empty() && out.back() != ' ') {
        out += ' ';
      }
      continue;
    }
    if (*p == ' ' && !out.empty() && out.back() == ' ') {
      p++;
      continue;
    }
    out += *p++;
  }
  while (!out.empty() && out.back() == ' ') {
    out.pop_back();
  }
  return out;
}

// the look's tags out again: the menus' text (fontmgr.c) knows none of them
void dropLooks(std::string& text) {
  static const char* const kLook[] = {"<scale ", "</scale>", "<shake>", "</shake>", "<wave>",
                                      "</wave>", "<speed ",  "</speed>", "<col ",   "</col>"};
  for (const char* tag : kLook) {
    for (size_t at = 0; (at = text.find(tag, at)) != std::string::npos;) {
      const size_t end = text.find('>', at);
      text.erase(at, end == std::string::npos ? std::string::npos : end + 1 - at);
    }
  }
}

// the key waits among the tags a page's text ends with, out (the layout puts its own): "<k></shake>" -> "</shake>"
void dropEndKeys(std::string& text) {
  size_t at = text.size();
  while (at > 0) {
    if (text[at - 1] == ' ' || text[at - 1] == '\n') {
      at--;
      continue;
    }
    const size_t open = text[at - 1] == '>' ? text.rfind('<', at - 1) : std::string::npos;
    if (open == std::string::npos || text.compare(open, 6, "<icon ") == 0) {
      break;
    }
    if (text.compare(open, at - open, "<k>") == 0) {
      text.erase(open, at - open);
    }
    at = open;
  }
}

// A line's end in a message window: the game skips a line break right after a tag (it is the tag's own: the disc
// writes "you<dynamic 3>?!?\n</dynamic>\n<o>"), so a line that ends with one takes two. With one, the next line ran
// on in this one: Text from the remake's "you?!" and the badge shop's next text, "you?!What kind of badges interest",
// in one line past the balloon's edge (0.7.1 review F1).
const char* lineEnd(const std::string& line) {
  return !line.empty() && line.back() == '>' ? "\n\n" : "\n";
}

// the widest line's width in a message window, its sizes counted (the page guard's measure, portMsgPagesOverflow,
// leaves a text with sizes alone): the letters as the game's font has them and the window's 2 between two
constexpr float kSpeechRoom = 470.0f; // (msgdrv.c PORT_PAGE_ROOM)
float widestSized(const std::string& text) {
  float most = 0.0f, line = 0.0f, size = 1.0f;
  std::string run;
  int letters = 0;
  const auto flush = [&]() {
    if (!run.empty()) {
      line += size * (float(portModsMessageWidth(run.c_str())) + 2.0f * float(letters));
    }
    run.clear();
    letters = 0;
  };
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == '<') {
      const size_t end = text.find('>', i);
      if (end == std::string::npos) {
        break;
      }
      if (text.compare(i, 7, "<scale ") == 0) {
        flush();
        size = std::strtof(text.c_str() + i + 7, nullptr);
      } else if (text.compare(i, 8, "</scale>") == 0) {
        flush();
        size = 1.0f;
      } else if (text.compare(i, 6, "<icon ") == 0) {
        flush();
        line += 40.0f;
      }
      i = end;
      continue;
    }
    if (text[i] == '\n') {
      flush();
      most = std::max(most, line);
      line = 0.0f;
      continue;
    }
    run += text[i];
    letters += (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80 ? 1 : 0;
  }
  flush();
  return std::max(most, line);
}

// The words of a text: split at its spaces, a tag's own spaces not counted (<wait 250>, <dynamic 3>), each tag kept
// with the word it touches. (portGameLayout takes a tag for a word of its own and joins words with a space: the
// remake's "badges<dynamic 3>!</dynamic>" read "badges !" and "What?! <wait 250>EVE?!" "What?!<wait 250> EVE?!")
//
// A size (<scale 1.5>) is put round each word of its own, so a line's width and height can be told from its words
// alone wherever it is broken; joinSizes takes the needless ones out of the finished lines. A tag alone between
// spaces goes with the word after it.
std::vector<std::string> words(const std::string& text) {
  std::vector<std::string> out;
  std::string cur, size; // (size: the tag open now, "" none)
  bool letters = false;
  const auto flush = [&]() {
    if (letters) {
      out.push_back(size.empty() ? cur : cur + "</scale>");
      cur = size;
      letters = false;
    }
  };
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == '<') {
      const size_t end = text.find('>', i);
      const std::string tag = text.substr(i, end == std::string::npos ? std::string::npos : end + 1 - i);
      if (tag.rfind("<scale ", 0) == 0) {
        size = tag;
      } else if (tag == "</scale>") {
        size.clear();
        if (!letters && cur.rfind("<scale ", 0) == 0 && cur.find('>') + 1 == cur.size()) {
          cur.clear(); // (a size with no letter left in it)
          i += tag.size() - 1;
          continue;
        }
      }
      letters = letters || tag.rfind("<icon ", 0) == 0;
      cur += tag;
      i += tag.size() - 1;
      continue;
    }
    if (text[i] == ' ') {
      flush();
      continue;
    }
    cur += text[i];
    letters = true;
  }
  if (letters) {
    flush();
  } else if (!out.empty() && cur != size) {
    out.back() += cur; // (tags alone at the end: the last word's)
  } else if (out.empty() && !cur.empty()) {
    out.push_back(cur);
  }
  return out;
}

// "</scale> <scale 1.5>" between two words of one size: the space alone (as wide as its size)
std::string joinSizes(const std::string& text) {
  std::string out, open;
  for (size_t i = 0; i < text.size();) {
    if (text.compare(i, 7, "<scale ") == 0) {
      const size_t end = text.find('>', i);
      open = text.substr(i, end + 1 - i);
      out += open;
      i = end + 1;
    } else if (!open.empty() && text.compare(i, 9 + open.size(), "</scale> " + open) == 0) {
      out += ' ';
      i += 9 + open.size();
    } else {
      if (text.compare(i, 8, "</scale>") == 0) {
        open.clear();
        out += "</scale>";
        i += 8;
        continue;
      }
      out += text[i++];
    }
  }
  return out;
}

float sizeAt(const std::string& s, size_t tag) { return std::strtof(s.c_str() + tag + 7, nullptr); }

// a line's height in the window's lines: its largest letters' size (msgdrv.c moves on by it)
float lineHeight(const std::string& line) {
  float now = 1.0f, most = 0.0f;
  for (size_t i = 0; i < line.size(); i++) {
    if (line[i] == '<') {
      if (line.compare(i, 7, "<scale ") == 0) {
        now = sizeAt(line, i);
      } else if (line.compare(i, 8, "</scale>") == 0) {
        now = 1.0f;
      }
      const size_t end = line.find('>', i);
      if (end == std::string::npos) {
        break;
      }
      i = end;
      continue;
    }
    if (line[i] != ' ') {
      most = std::max(most, now);
    }
  }
  return most > 0.0f ? most : 1.0f;
}

float pageHeight(const std::vector<std::string>& lines) {
  float h = 0.0f;
  for (const std::string& l : lines) {
    h += lineHeight(l);
  }
  return h;
}

// a letter's columns: the narrow ones (a dot, a comma, an apostrophe, an i...) half (the game's font is proportional)
float letterColumns(char c) {
  return std::strchr(".,':;!|il", c) != nullptr ? 0.5f : 1.0f;
}

// the columns a piece of text takes: its letters outside tags (UTF-8: one a letter), an icon three
float columns(const std::string& s) {
  float n = 0.0f, size = 1.0f;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '<') {
      const size_t end = s.find('>', i);
      if (end == std::string::npos) {
        break;
      }
      n += s.compare(i, 6, "<icon ") == 0 ? 3.0f : 0.0f;
      size = s.compare(i, 7, "<scale ") == 0 ? sizeAt(s, i) : s.compare(i, 8, "</scale>") == 0 ? 1.0f : size;
      i = end;
      continue;
    }
    if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
      n += letterColumns(s[i]) * size;
    }
  }
  return n;
}

// a word longer than a line, broken in even pieces of at most cols columns (its tags whole): the remake's row of 54
// dots, "......", as two of 27, not 46 and 8
std::vector<std::string> splitLong(const std::string& w, int cols) {
  std::vector<std::string> out;
  std::string cur;
  const float total = columns(w);
  const int pieces = static_cast<int>(total / static_cast<float>(cols)) + 1;
  const float piece = total / static_cast<float>(pieces) + 0.01f;
  float n = 0.0f, size = 1.0f;
  std::string open; // (its size's tag: each piece has its own)
  for (size_t i = 0; i < w.size(); i++) {
    if (w[i] == '<') {
      const size_t end = w.find('>', i);
      const size_t stop = end == std::string::npos ? w.size() - 1 : end;
      cur.append(w, i, stop + 1 - i);
      if (w.compare(i, 7, "<scale ") == 0) {
        open = w.substr(i, stop + 1 - i);
        size = sizeAt(w, i);
      } else if (w.compare(i, 8, "</scale>") == 0) {
        open.clear();
        size = 1.0f;
      }
      i = stop;
      continue;
    }
    const bool lead = (static_cast<unsigned char>(w[i]) & 0xC0) != 0x80;
    const float wc = lead ? letterColumns(w[i]) * size : 0.0f;
    if (lead && n + wc > piece && !cur.empty()) {
      out.push_back(open.empty() ? cur : cur + "</scale>");
      cur = open;
      n = 0.0f;
    }
    cur += w[i];
    n += wc;
  }
  if (!cur.empty()) {
    out.push_back(cur);
  }
  return out;
}

// the lines of text in at most cols columns (CJK: the game's layout, its lines break between any two letters)
std::vector<std::string> wrap(const std::string& text, int cols, bool cjk) {
  std::vector<std::string> lines;
  if (cjk) {
    const char* laid = portGameLayout(text.c_str(), cols, 0);
    const char* ls = laid;
    while (*ls != '\0') {
      const char* nl = std::strchr(ls, '\n');
      size_t ll = nl != nullptr ? static_cast<size_t>(nl - ls) : std::strlen(ls);
      while (ll > 0 && ls[ll - 1] == ' ') {
        ll--;
      }
      if (ll > 0) {
        lines.emplace_back(ls, ll);
      }
      ls = nl != nullptr ? nl + 1 : ls + std::strlen(ls);
    }
    return lines;
  }
  std::string cur;
  float n = 0.0f;
  for (const std::string& word : words(text)) {
    std::vector<std::string> parts;
    const float wn = columns(word);
    if (wn > static_cast<float>(cols)) {
      parts = splitLong(word, cols);
    } else {
      parts.push_back(word);
    }
    for (const std::string& part : parts) {
      const float pn = columns(part);
      if (!cur.empty() && n + 1.0f + pn > static_cast<float>(cols)) {
        lines.push_back(cur);
        cur.clear();
        n = 0.0f;
      }
      if (!cur.empty()) {
        cur += ' ';
        n += 1.0f;
      }
      cur += part;
      n += pn;
    }
  }
  if (!cur.empty()) {
    lines.push_back(cur);
  }
  return lines;
}

// a word that ends a sentence: its last letter (past closing tags and quotes) . ! ? or a Japanese or Chinese stop
bool endsSentence(const std::string& w) {
  bool letter = false; // (a word of dots alone, the remake's "......", ends none)
  for (size_t i = 0; i < w.size() && !letter; i++) {
    if (w[i] == '<') {
      const size_t end = w.find('>', i);
      i = end == std::string::npos ? w.size() : end;
      continue;
    }
    letter = std::isalnum(static_cast<unsigned char>(w[i])) != 0 || static_cast<unsigned char>(w[i]) >= 0x80;
  }
  if (!letter) {
    return false;
  }
  size_t e = w.size();
  while (e > 0) {
    if (w[e - 1] == '>') {
      const size_t open = w.rfind('<', e - 1);
      if (open == std::string::npos) {
        break;
      }
      e = open;
    } else if (w[e - 1] == '"' || w[e - 1] == ')' || w[e - 1] == '\'') {
      e--;
    } else {
      break;
    }
  }
  if (e == 0) {
    return false;
  }
  const char c = w[e - 1];
  if (c == '.' || c == '!' || c == '?') {
    return true;
  }
  // (UTF-8: 。 ！ ？ and the fullwidth ones)
  return e >= 3 && (w.compare(e - 3, 3, "\xE3\x80\x82") == 0 || w.compare(e - 3, 3, "\xEF\xBC\x81") == 0 ||
                    w.compare(e - 3, 3, "\xEF\xBC\x9F") == 0);
}

// The sentences of a page's text, in order (CJK: split after its stops; else after a word that ends one)
std::vector<std::string> sentences(const std::string& text, bool cjk) {
  std::vector<std::string> out;
  if (cjk) {
    std::string cur;
    for (size_t i = 0; i < text.size(); i++) {
      cur += text[i];
      if (i + 1 < text.size() && endsSentence(cur) && text[i + 1] != '<' &&
          (static_cast<unsigned char>(text[i + 1]) & 0xC0) != 0x80) {
        out.push_back(cur);
        cur.clear();
      }
    }
    if (!cur.empty()) {
      out.push_back(cur);
    }
    return out;
  }
  std::string cur;
  int count = 0;
  for (const std::string& w : words(text)) {
    cur += cur.empty() ? "" : " ";
    cur += w;
    count++;
    // (a sentence of one short word, "So!", "Welcome!", "Oh...", goes with the next: the disc's pages keep
    // "So! What can I do for you?!?" together)
    if (endsSentence(w)) {
      if (!(count == 1 && columns(w) <= 9.0f)) {
        out.push_back(cur);
        cur.clear();
      }
      count = 0; // (the words since the last sentence's end)
    }
  }
  if (!cur.empty()) {
    out.push_back(cur);
  }
  return out;
}

// The remake's text as the window's pages: each of its pages (a <p>) laid out in lines of at most cols columns, and
// one that takes more than the window's three lines split into pages between its sentences, as the disc's are (a
// sentence too long for one page split between its lines, evenly). The badge shop's greeting, one paragraph in the
// remake, ended with "for you?!" alone on the choice's page; now "So! What can I do for you?!" stands there whole.
std::string speechPages(const char* text, int cols, bool cjk) {
  std::vector<std::vector<std::string>> pages;
  const char* p = text;
  while (*p != '\0') {
    const char* brk = std::strstr(p, "<p>");
    const size_t len = brk != nullptr ? static_cast<size_t>(brk - p) : std::strlen(p);
    std::string seg(p, len);
    p = brk != nullptr ? brk + 3 : p + len;
    dropEndKeys(seg);
    while (!seg.empty() && seg.front() == ' ') {
      seg.erase(seg.begin());
    }
    while (!seg.empty() && seg.back() == ' ') {
      seg.pop_back();
    }
    if (seg.empty()) {
      continue;
    }
    std::string page;
    auto flush = [&]() {
      if (page.empty()) {
        return;
      }
      std::vector<std::string> lines = wrap(page, cols, cjk);
      // (its lines evened out: the narrowest width that keeps their count, "Welcome! So! What / can I do for you?!",
      // not "...What can I do for / you?!")
      for (int c = cols - 1; c >= cols / 2 && lines.size() > 1; c--) {
        std::vector<std::string> even = wrap(page, c, cjk);
        if (even.size() != lines.size()) {
          break;
        }
        lines = even;
      }
      if (pageHeight(lines) != static_cast<float>(lines.size())) {
        // (letters of other sizes: as many lines a page as its height has room for)
        std::vector<std::string> one;
        for (const std::string& l : lines) {
          if (!one.empty() && pageHeight(one) + lineHeight(l) > kSpeechLines + 0.05f) {
            pages.push_back(one);
            one.clear();
          }
          one.push_back(l);
        }
        pages.push_back(one);
        page.clear();
        return;
      }
      const int count = static_cast<int>(lines.size());
      const int n = (count + kSpeechLines - 1) / kSpeechLines;
      const int base = count / n, extra = count % n;
      int k = 0;
      for (int i = 0; i < n; i++) {
        std::vector<std::string> one;
        for (int j = 0; j < base + (i < extra ? 1 : 0) && k < count; j++) {
          one.push_back(lines[k++]);
        }
        pages.push_back(one);
      }
      page.clear();
    };
    for (const std::string& sentence : sentences(seg, cjk)) {
      const std::string more = page.empty() ? sentence : page + (cjk ? "" : " ") + sentence;
      if (page.empty() || pageHeight(wrap(more, cols, cjk)) <= kSpeechLines + 0.05f) {
        page = more;
      } else {
        flush();
        page = sentence;
      }
    }
    flush();
  }
  std::string out;
  for (const std::vector<std::string>& lines : pages) {
    if (!out.empty()) {
      out += "<p>\n";
    }
    for (const std::string& line : lines) {
      out += joinSizes(line);
      out += lineEnd(line);
    }
    out += "<k>\n";
  }
  while (!out.empty() && out.back() == '\n') {
    out.pop_back();
  }
  return out;
}

// a tag's name at p (just past its '<'): its letters up to a space or the '>'
std::string tagName(const char* p) {
  std::string name;
  while (*p != '\0' && *p != ' ' && *p != '>') {
    name += *p++;
  }
  return name;
}

bool isSpace(char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }

// The window's markup of the disc's text, on the remake's (GitHub #139): the remake's text has its own words and
// pages but none of the game's markup, and every text it turns into speech pages ends with <k>. A question before a
// choice ends with <o> on the disc (its window stays open under the choice, and the script's text after the pick
// goes on in it); with <k> in its place the window closed once read, before the choice, and the text after it was
// lost. So the remake's text starts with the tags the disc's start with that make its window (the system window's
// <system>, a small bubble's <small> and <scale>, a continued text's <p>, ...) and ends as the disc's ends (<k>,
// <o>, <k> <o>, a <wait>, or nothing: left open for the script).
std::string fitMarkup(const std::string& remake, const char* original, std::string* headOut, std::string* tailOut) {
  static const char* const kHead[] = {"p",      "system", "small", "boss",  "majo",   "kanban", "plate", "housou",
                                      "diary",  "tec",    "clear", "keyxon", "wpos",  "pos",    "noise", "scale"};
  static const char* const kTail[] = {"k", "key", "o", "once_stop", "p", "wait"};
  if (original == nullptr) {
    return remake;
  }
  const bool scaleClosed = std::strstr(original, "</scale") != nullptr;
  // the disc's leading tags that make its window
  std::string head;
  const char* p = original;
  while (true) {
    while (isSpace(*p)) {
      p++;
    }
    if (*p != '<') {
      break;
    }
    const char* end = std::strchr(p, '>');
    if (end == nullptr) {
      break;
    }
    const std::string name = tagName(p + 1);
    for (const char* k : kHead) {
      if (name == k && !(name == "scale" && scaleClosed)) {
        head.append(p, static_cast<size_t>(end + 1 - p));
        head += '\n';
        break;
      }
    }
    p = end + 1;
  }
  // the disc's trailing key waits, stops and pauses
  size_t tailAt = std::strlen(original);
  while (tailAt > 0) {
    size_t at = tailAt;
    while (at > 0 && isSpace(original[at - 1])) {
      at--;
    }
    if (at == 0 || original[at - 1] != '>') {
      tailAt = at;
      break;
    }
    size_t open = at - 1;
    while (open > 0 && original[open] != '<') {
      open--;
    }
    if (original[open] != '<' || original[open + 1] == '/') {
      tailAt = at;
      break;
    }
    const std::string name = tagName(original + open + 1);
    bool known = false;
    for (const char* k : kTail) {
      known = known || name == k;
    }
    if (!known) {
      tailAt = at;
      break;
    }
    tailAt = open;
  }
  std::string tail;
  for (const char* q = original + tailAt; *q != '\0'; q++) {
    tail += *q;
  }
  while (!tail.empty() && isSpace(tail.back())) {
    tail.pop_back();
  }
  while (!tail.empty() && isSpace(tail.front())) {
    tail.erase(tail.begin());
  }
  // the remake's own ending (its pages' last <k>) off, the disc's on
  std::string body = remake;
  dropEndKeys(body);
  while (!body.empty() && isSpace(body.back())) {
    body.pop_back();
  }
  // (a <p> it starts with already is the disc's too)
  std::string start = body;
  while (!start.empty() && isSpace(start.front())) {
    start.erase(start.begin());
  }
  if (start.compare(0, 3, "<p>") == 0 && head.find("<p>") != std::string::npos) {
    body = start.substr(3);
  }
  *headOut = head;
  *tailOut = tail;
  std::string out = head + body;
  if (!tail.empty()) {
    out += lineEnd(body); // (the last line's end: <o> or <k> on the line under it, as the disc's)
    out += tail;
  }
  return out;
}

void clearCached() {
  for (const std::string& tag : sSetTags) {
    portModsSetMessage(tag.c_str(), nullptr);
  }
  sSetTags.clear();
  sMissed.clear();
  sCols.clear();
  sActiveLang = -1;
}

const bool sAdded = [] {
  sOn = portSettingsDeclare(PORT_REMAKE_TEXT_LANG_KEY, 0, 0, 1);
  portSettingsAddToggle("Language", "Text from the remake",
                        "Shows the game's dialogue and text from your own linked Switch remake, in the game's "
                        "text language. Needs your remake linked under Your games.",
                        0, PORT_REMAKE_TEXT_LANG_KEY, "remake text language msbt dialogue switch translation");
  portSettingsSetShown(PORT_REMAKE_TEXT_LANG_KEY, portRemakeVivianLinked);
  return true;
}();

} // namespace

extern "C" const char* portRemakeTextLangWhyLocked(const int* value) {
  if (value != nullptr && value == portSettingsFind(PORT_REMAKE_TEXT_LANG_KEY) && !portRemakeVivianLinked()) {
    return "Needs your own remake: link it under Your games.";
  }
  return nullptr;
}

extern "C" int portRemakePlaceText(const char* label, int lang, char* out, size_t outSize) {
  if (label == nullptr || out == nullptr || outSize < 2 || !portRemakeVivianLinked() || !rtNamesReady() ||
      portRemakeTextLangFolder(lang) == nullptr) {
    return 0;
  }
  const int n = portRemakeTextGet(lang, nullptr, label, PORT_REMAKE_TAGS_DROP, out, outSize);
  if (n <= 0 || n >= static_cast<int>(outSize)) {
    return 0;
  }
  // (one line, trimmed: a name's control codes and ends out)
  size_t w = 0;
  for (size_t i = 0; out[i] != '\0'; i++) {
    if (static_cast<unsigned char>(out[i]) >= 0x20) {
      out[w++] = out[i];
    }
  }
  while (w > 0 && out[w - 1] == ' ') {
    w--;
  }
  out[w] = '\0';
  return static_cast<int>(w);
}

extern "C" int portRemakeTextLangActive(void) {
  if (sOn == nullptr || *sOn == 0 || !portRemakeVivianLinked() || !rtNamesReady()) {
    if (!sSetTags.empty() || !sMissed.empty()) {
      clearCached();
    }
    return 0;
  }
  static bool sSaid;
  if (!sSaid) {
    sSaid = true;
    std::printf("[remake text] on: the game's text from the linked remake\n");
    std::fflush(stdout);
  }
  return 1;
}

// (a partner's hint asked: its words whatever the switch is set to)
static bool sHint;

extern "C" int portRemakeTextHint(const char* label, const char* langDir, int lang, char* out, unsigned size) {
  sHint = true;
  // (as a line of the disc's that ends on a key wait: a talk's lines and pages)
  const char* text = portRemakeTextLangMsg(label, langDir, lang, "-\n<k>");
  sHint = false;
  const int n = text != nullptr ? std::snprintf(out, size, "%s", text) : 0;
  if (sOn != nullptr && *sOn == 0) {
    clearCached(); // (nothing of it kept for the game's own lines)
  }
  return n > 0 && n < static_cast<int>(size);
}

extern "C" const char* portRemakeTextLangMsg(const char* tag, const char* langDir, int lang, const char* original) {
  if (original != nullptr && std::strstr(original, "<select") != nullptr) {
    return nullptr; // a choice's rows: the disc's, always (#139)
  }
  // Lines whose scene waits on a page of its own: the script's message callback acts on page N (curPage == N:
  // Bowser's fire on page 1 of kpa_stg4_018, ...), and the remake's text, laid out again, may have fewer pages, so
  // the scene never went on (Rogueport's Bowser interlude stood still). The disc's pages, always. (Every callback
  // in rels/ that reads curPage, with the line it is given to.)
  static const char* const kPaged[] = {"kpa_stg4_018", "mac_3_016",      "kuji_bomb_055", "irai_12_008",
                                       "kpa_stg1_008", "kpa_stg1_014_2", "kpa_stg1_036",  "kpa_stg6_014",
                                       "irai_29_15",   "kpa_stg5_009_7"};
  if (tag != nullptr) {
    for (const char* p : kPaged) {
      if (std::strcmp(tag, p) == 0) {
        return nullptr;
      }
    }
  }
  if (tag == nullptr || sOn == nullptr || (*sOn == 0 && !sHint) || !portRemakeVivianLinked() || !rtNamesReady()) {
    if (!sSetTags.empty() || !sMissed.empty()) {
      clearCached();
    }
    return nullptr;
  }
  if (portRemakeTextLangFolder(lang) == nullptr) {
    if (!sSetTags.empty() || !sMissed.empty()) {
      clearCached();
    }
    return nullptr;
  }
  if (sActiveLang != lang) {
    clearCached();
    sActiveLang = lang;
  }
  if (sMissed.count(tag)) {
    return nullptr;
  }
  char raw[kTextSize];
  TagState st;
  st.slots = discSlots(original);
  st.looks = lang != PORT_REMAKE_LANG_JA && lang != PORT_REMAKE_LANG_ZH_CN && lang != PORT_REMAKE_LANG_ZH_TW &&
             (original == nullptr || std::strstr(original, "<scale") == nullptr ||
              std::strstr(original, "</scale") != nullptr);
  st.darkPale = !discPale(original);
  const int n = portRemakeTextGetEx(lang, nullptr, tag, PORT_REMAKE_TAGS_DROP, remakeTag, &st, raw, sizeof(raw) - 16);
  if (n <= 0 || n >= static_cast<int>(sizeof(raw) - 16)) {
    sMissed.emplace(tag);
    return nullptr;
  }
  {
    // the values the script puts in: each of the remake's in the disc's place, every one the disc's has that matters
    // (a plural's ending or an article may go); else the disc's text (the remake's "to power up <partner>?" read
    // "to power up ?": the script fills no name there, the disc's line has none)
    bool left = false;
    for (size_t i = st.next; i < st.slots.size(); i++) {
      left = left || (st.slots[i].kind != 'p' && st.slots[i].kind != 'a');
    }
    if (st.mismatch || left) {
      std::string disc;
      for (const Slot& slot : st.slots) {
        disc += slot.kind;
      }
      std::printf("[remake text] %s: the remake's values (%s) don't fit the disc's (%s): the disc's text\n", tag,
                  st.remakeKinds.empty() ? "none" : st.remakeKinds.c_str(), disc.empty() ? "none" : disc.c_str());
      std::fflush(stdout);
      sMissed.emplace(tag);
      return nullptr;
    }
    static std::unordered_set<std::string> sFilledSaid;
    if (!st.remakeKinds.empty() && sFilledSaid.size() < 4096 && sFilledSaid.emplace(tag).second) {
      std::printf("[remake text] %s: the remake's values (%s) in the disc's places\n", tag, st.remakeKinds.c_str());
      std::fflush(stdout);
    }
  }
  std::string text(raw);
  // (every look still on ends with the text: what the script adds to the window after it starts plain)
  text += st.dynamic ? "</dynamic>" : "";
  text += st.shake ? "</shake>" : "";
  text += st.wave ? "</wave>" : "";
  text += st.colour ? "</col>" : "";
  text += st.speed ? "</speed>" : "";
  text += st.size != 100 ? "</scale>" : "";
  static const int sRawLog = std::getenv("TTYD_REMAKE_TEXT_RAW") != nullptr; // (tests: each text before and after)
  if (sRawLog) {
    std::string one(text);
    for (char& c : one) {
      c = c == '\n' ? '|' : c;
    }
    std::printf("[remake text] raw %s: %s\n", tag, one.c_str());
    std::fflush(stdout);
  }
  // a message window's text (speech, a sign, the system window): the disc's has a key wait, a stop or a page (<k>,
  // <o>, <p>), or the remake's has. Laid out as the window's lines and pages; the remake's own text may have none (the
  // badge shop's greeting is one paragraph there), and as one line the page guard cut it where it overflowed:
  // the choice's question stood alone as "you?!" (0.7.1 review F1)
  const bool window = text.find("<p>") != std::string::npos || text.find("<k>") != std::string::npos ||
                      (original != nullptr && (std::strstr(original, "<k>") != nullptr ||
                                               std::strstr(original, "<o>") != nullptr ||
                                               std::strstr(original, "<p>") != nullptr));
  if (!window) {
    dropLooks(text);
  }
  const bool cjk =
      lang == PORT_REMAKE_LANG_JA || lang == PORT_REMAKE_LANG_ZH_CN || lang == PORT_REMAKE_LANG_ZH_TW;
  const std::string tidied = tidy(text.c_str(), original, cjk, window);
  if (tidied.empty()) {
    sMissed.emplace(tag);
    return nullptr;
  }
  std::string head, tail;
  bool pages = false;
  auto build = [&](int cols) {
    std::string laid = window ? speechPages(tidied.c_str(), cols, cjk) : tidied;
    pages = laid.find("<k>") != std::string::npos;
    return fitMarkup(laid, original, &head, &tail);
  };
  // The lines as the game's font measures them (the page guard's measure, msgdrv.c): a line wider than the bubble or a
  // page of more than three is laid out again in fewer columns, until it fits. Never one past the balloon's edge.
  const auto known = sCols.find(tag);
  int cols = known != sCols.end() ? known->second : kSpeechCols;
  std::string formatted = build(cols);
  const char* shown = nullptr;
  int over = 0;
  while (true) {
    if (!portModsSetMessage(tag, formatted.c_str())) {
      sMissed.emplace(tag);
      return nullptr;
    }
    shown = portModMsgSearch(tag, langDir);
    over = window && shown != nullptr ? portMsgPagesOverflow(shown) : 0;
    if (over < 0 && window && shown != nullptr && st.sized) {
      over = widestSized(formatted) > kSpeechRoom ? 1 : 0;
    }
    if (over != 1 || cols <= kSpeechColsMin) {
      break;
    }
    cols--;
    formatted = build(cols);
  }
  if (sCols.size() < 8192) {
    sCols[tag] = cols;
  }
  if (std::find(sSetTags.begin(), sSetTags.end(), std::string(tag)) == sSetTags.end()) {
    sSetTags.emplace_back(tag);
  }
  static std::unordered_set<std::string> sLogged; // (the log, once a tag: the tests' checks)
  if (sLogged.size() < 4096 && sLogged.emplace(tag).second) {
    if (over == 1) {
      std::printf("[remake text] %s: wider than the bubble even in %d columns: the page guard pages it\n", tag, cols);
    } else if (cols < kSpeechCols) {
      std::printf("[remake text] %s: laid out in %d columns (the game's font measured a line past the bubble)\n", tag,
                  cols);
    }
    // a speech whose window is other than a plain speech page's
    if (pages && original != nullptr && (!head.empty() || tail != "<k>")) {
      for (char& c : head) {
        c = c == '\n' ? ' ' : c;
      }
      for (char& c : tail) {
        c = c == '\n' ? ' ' : c;
      }
      std::printf("[remake text] %s: the disc's window kept: start '%s', end '%s'\n", tag, head.c_str(), tail.c_str());
    }
    if (sRawLog) {
      std::string one(formatted);
      for (char& c : one) {
        c = c == '\n' ? '|' : c;
      }
      std::printf("[remake text] laid %s (%d columns): %s\n", tag, cols, one.c_str());
    }
    std::fflush(stdout);
  }
  return shown;
}
