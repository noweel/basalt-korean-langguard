// the answer's language guard (see lang_guard.hpp).
#include "lang_guard.hpp"

#include "basalt/core/diag.hpp"
#include "basalt/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>

namespace basalt::program::serve {

namespace {

bool is_han(uint32_t c) {
    return (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
           (c >= 0x20000 && c <= 0x3FFFF) || c == 0x3005;   // (々 repeats the Han before it)
}
bool is_kana(uint32_t c) {   // hiragana, katakana (with its middle dot U+30FB), phonetic extensions, half-width katakana
    return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x31F0 && c <= 0x31FF) || (c >= 0xFF66 && c <= 0xFF9F);
}
bool is_safe(uint32_t c) {   // what a strict redraw may write: Hangul, ASCII, punctuation, common symbols, emoji
    return c == '\n' || c == '\t' || (c >= 0x20 && c < 0x7F) || c == 0xB7 || c == 0xD7 ||
           (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0x3131 && c <= 0x318E) || (c >= 0x2010 && c <= 0x206F) ||
           (c >= 0x2190 && c <= 0x21FF) || (c >= 0x2200 && c <= 0x22FF) || (c >= 0x2460 && c <= 0x24FF) ||
           (c >= 0x2500 && c <= 0x27BF) || (c >= 0x3000 && c <= 0x3003) || (c >= 0x3008 && c <= 0x3011) ||
           (c >= 0xFF01 && c <= 0xFF0F) || (c >= 0x1F000 && c <= 0x1FAFF) || c == 0xFE0F;
}
bool is_hangul(uint32_t c) {
    return (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F);
}
uint8_t cls(uint32_t c) { return is_han(c) ? 1 : is_hangul(c) ? 2 : 0; }
bool is_latin(uint32_t c) { return ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') || (c >= 0xC0 && c <= 0x2AF && c != 0xD7 && c != 0xF7); }
bool is_foreign_letter(uint32_t c) {   // the alphabets and scripts other than Latin below the CJK blocks
    return c >= 0x370 && c <= 0x1FFF && !(c >= 0x1100 && c <= 0x11FF);
}
// Vietnamese letters, and the scripts from Cyrillic on (not Greek, Hangul jamo, phonetic signs, the Latin extensions):
// up to Georgian and from Ethiopic to Vedic; Glagolitic to Cyrillic Extended-A (not Latin Extended-C); bopomofo; Yi to
// Bamum, Syloti Nagri to Rejang, Javanese to Ethiopic Extended-A, Cherokee and Meetei Mayek (the rows between hold Latin
// Extended-D and -E and the Hangul jamo extension); the Hebrew and Arabic presentation forms; the old and rare scripts
// of the first supplementary plane (not its kana, music, mathematical letters nor emoji). The vocabulary has no whole
// token for the rows past U+1CFF: the model spells them in byte pieces ("금ꤌ요의", U+A90C, for 금궤요략).
bool is_other(uint32_t c) {
    return c == 0x102 || c == 0x103 || c == 0x110 || c == 0x111 || c == 0x128 || c == 0x129 || c == 0x168 || c == 0x169 ||
           c == 0x1A0 || c == 0x1A1 || c == 0x1AF || c == 0x1B0 || (c >= 0x1EA0 && c <= 0x1EF9) ||
           (c >= 0x400 && c <= 0x10FF) || (c >= 0x1200 && c <= 0x1CFF) || (c >= 0x2C00 && c <= 0x2C5F) ||
           (c >= 0x2C80 && c <= 0x2DFF) || (c >= 0x3100 && c <= 0x312F) || (c >= 0x31A0 && c <= 0x31BF) ||
           (c >= 0xA000 && c <= 0xA6FF) || (c >= 0xA800 && c <= 0xA95F) || (c >= 0xA980 && c <= 0xAB2F) ||
           (c >= 0xAB70 && c <= 0xABFF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFE) ||
           (c >= 0x10000 && c <= 0x1AFFF) || (c >= 0x1E000 && c <= 0x1EFFF);
}
// (qc_lang_latin) A Latin letter with a mark that a word of another language holds ("doğru", "güçlü", "modèle", "chú"):
// Latin-1 and Latin Extended-A and -B, but for the marks a romanization alone writes (the macron of pinyin, Hepburn and
// Sanskrit, pinyin's caron, the acute s of "śūnyatā").
bool is_marked(uint32_t c) {
    if (c < 0xC0 || c > 0x24F || c == 0xD7 || c == 0xF7) return false;
    if (c == 0x100 || c == 0x101 || c == 0x112 || c == 0x113 || c == 0x12A || c == 0x12B || c == 0x14C || c == 0x14D || c == 0x16A ||
        c == 0x16B || c == 0x11A || c == 0x11B || c == 0x15A || c == 0x15B || (c >= 0x1CD && c <= 0x1DC))
        return false;
    return true;
}
// (qc_lang_latin) A letter a romanization alone writes: the macron and caron vowels of pinyin and Hepburn ("mā", "mǎ", "Tōkyō").
bool is_roman_mark(uint32_t c) {
    return c == 0x100 || c == 0x101 || c == 0x112 || c == 0x113 || c == 0x12A || c == 0x12B || c == 0x14C || c == 0x14D || c == 0x16A ||
           c == 0x16B || c == 0x11A || c == 0x11B || (c >= 0x1CD && c <= 0x1DC);
}
// A lower-case Latin letter (past Latin-1 the pairs alternate: close enough for a word's first letter).
bool is_lower_latin(uint32_t c) {
    if (c >= 'a' && c <= 'z') return true;
    if (c >= 0xDF && c <= 0xFF) return c != 0xF7;
    if (c >= 0x100 && c <= 0x24F) return (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E) ? (c & 1) == 0 : (c & 1) == 1;
    return false;
}
// (qc_lang_latin) A lower-case word that reads as one pinyin syllable with its tone written as an acute or a grave
// ("má", "bù", "wèn", "yí", "mài": an answer about Chinese writes them in the running text, "불 bù + 4성"). The macron and
// the caron are a romanization's alone and never counted (is_marked()).
bool pinyin_syllable(std::string_view w) {
    char p[8];
    int n = 0, tones = 0;
    for (size_t i = 0; i < w.size();) {
        if (n >= 7) return false;
        const uint8_t b = (uint8_t) w[i];
        if (b >= 'a' && b <= 'z') { p[n++] = (char) b; ++i; continue; }
        if (b != 0xC3 || i + 1 >= w.size()) return false;
        switch (0xC0u | ((uint8_t) w[i + 1] & 0x3F)) {
            case 0xE0: case 0xE1: p[n++] = 'a'; ++tones; break;
            case 0xE8: case 0xE9: p[n++] = 'e'; ++tones; break;
            case 0xEC: case 0xED: p[n++] = 'i'; ++tones; break;
            case 0xF2: case 0xF3: p[n++] = 'o'; ++tones; break;
            case 0xF9: case 0xFA: p[n++] = 'u'; ++tones; break;
            case 0xFC: p[n++] = 'v'; break;   // ü
            default: return false;
        }
        i += 2;
    }
    if (tones != 1) return false;
    const std::string_view s(p, (size_t) n);
    static constexpr std::string_view kInit[] = {"zh", "ch", "sh", "b", "p", "m", "f", "d", "t", "n", "l", "g", "k", "h", "j", "q", "x", "r", "z", "c", "s", "y", "w"};
    static constexpr std::string_view kFinal[] = {"a", "o", "e", "i", "u", "v", "ai", "ei", "ui", "ao", "ou", "iu", "ie", "ve", "ue", "er", "an", "en", "in", "un", "vn",
                                                  "ang", "eng", "ing", "ong", "ia", "iao", "ian", "iang", "iong", "ua", "uo", "uai", "uan", "uang"};
    std::string_view init;
    for (const std::string_view k : kInit)
        if (s.substr(0, k.size()) == k) { init = k; break; }
    const std::string_view fin = s.substr(init.size());
    if (std::find(std::begin(kFinal), std::end(kFinal), fin) == std::end(kFinal)) return false;
    const char f0 = fin.front();
    if (init.empty()) return f0 == 'a' || f0 == 'o' || f0 == 'e';   // ("ài", "ér": i, u and ü take y or w)
    if (init == "g" || init == "k" || init == "h") return f0 != 'i' && f0 != 'v';
    if (init == "j" || init == "q" || init == "x") return f0 == 'i' || f0 == 'u' || f0 == 'v';
    return true;
}
// The vowels with a mark that Vietnamese shares with French, Portuguese or pinyin, as their plain letter; 0 for another letter.
// `mark`: 1 grave, 2 acute, 3 tilde, 4 circumflex. (é and è are left out: "thé", "né" are French more often.)
char shared_vowel(uint32_t c, int& mark) {
    switch (c) {
        case 0xE0: mark = 1; return 'a'; case 0xE1: mark = 2; return 'a'; case 0xE2: mark = 4; return 'a'; case 0xE3: mark = 3; return 'a';
        case 0xEA: mark = 4; return 'e'; case 0xEC: mark = 1; return 'i'; case 0xED: mark = 2; return 'i';
        case 0xF2: mark = 1; return 'o'; case 0xF3: mark = 2; return 'o'; case 0xF4: mark = 4; return 'o'; case 0xF5: mark = 3; return 'o';
        case 0xF9: mark = 1; return 'u'; case 0xFA: mark = 2; return 'u'; case 0xFD: mark = 2; return 'y';
        default: return 0;
    }
}
/// A lower-case word that is one Vietnamese syllable (onset, one to three vowels with one mark, coda) and not a pinyin one:
/// a letter (â ã ê ô õ ý), an onset (ph th tr v...) or a coda (m nh, or c ch p t, which take an acute) pinyin does not have.
/// "â" ends no syllable, and "ê" "ô" at the end are French word starts too ("tê" + "te"): those need such an onset.
bool viet_syllable(std::string_view w) {
    char p[16];        // the plain letters
    int n = 0, at = -1, mark = 0;
    for (size_t i = 0; i < w.size() && n < 12;) {
        const uint8_t b = (uint8_t) w[i];
        if (b >= 'a' && b <= 'z') { p[n++] = (char) b; ++i; continue; }
        if (b != 0xC3 || i + 1 >= w.size()) return false;
        int m = 0;
        const char v = shared_vowel(0xC0u | ((uint8_t) w[i + 1] & 0x3F), m);
        if (v == 0 || at >= 0) return false;
        at = n;
        mark = m;
        p[n++] = v;
        i += 2;
        if (n >= 12) return false;
    }
    if (at < 0 || n < 2) return false;
    const std::string_view s(p, (size_t) n);
    const auto vowel = [](char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y'; };
    size_t a = 0;      // the onset's length ("gi" and "qu" take their vowel letter when another vowel follows)
    while (a < s.size() && !vowel(s[a])) ++a;
    if (a == 1 && a + 1 < s.size() && (int) a != at && ((s[0] == 'g' && s[1] == 'i') || (s[0] == 'q' && s[1] == 'u')) && vowel(s[2])) a = 2;
    const std::string_view on = s.substr(0, a);
    static constexpr std::string_view kOwn[] = {"ngh", "nh", "gh", "gi", "kh", "ph", "th", "tr", "v"};
    static constexpr std::string_view kPlain[] = {"", "ng", "ch", "qu", "b", "c", "d", "g", "h", "k", "l", "m", "n", "p", "r", "s", "t", "x"};
    const bool own = std::find(std::begin(kOwn), std::end(kOwn), on) != std::end(kOwn);
    if (!own && std::find(std::begin(kPlain), std::end(kPlain), on) == std::end(kPlain)) return false;
    size_t e = a;
    while (e < s.size() && vowel(s[e])) ++e;
    if (e == a || e - a > 3 || at < (int) a || at >= (int) e) return false;
    const std::string_view coda = s.substr(e);
    const bool stop = coda == "c" || coda == "ch" || coda == "p" || coda == "t";
    if (!coda.empty() && !stop && coda != "m" && coda != "n" && coda != "ng" && coda != "nh") return false;
    if (stop) return mark == 2;
    const bool last = at + 1 == n;
    if (mark == 4 && last) return s[(size_t) at] != 'a' && own;
    return own || mark >= 3 || s[(size_t) at] == 'y' || coda == "m" || coda == "nh";
}
// The units and their like written right after Hangul with lower-case letters ("수km", "몇kg").
bool is_unit(std::string_view w) {
    static constexpr std::string_view kUnits[] = {"km", "cm", "mm", "nm", "kg", "mg", "ml", "ms", "ns", "px", "pt", "cc", "ha", "kcal", "ppm",
                                                  "rpm", "fps", "mol", "dpi", "bps", "kHz", "kWh", "mAh", "mmHg", "kbps", "Mbps"};
    return std::find(std::begin(kUnits), std::end(kUnits), w) != std::end(kUnits);
}
void put_utf8(char* out, uint8_t& n, uint32_t c) {   // appends c to the buffer while it fits (24 bytes)
    char b[4];
    int len = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    if (len == 1) b[0] = (char) c;
    else if (len == 2) { b[0] = (char) (0xC0 | (c >> 6)); b[1] = (char) (0x80 | (c & 0x3F)); }
    else if (len == 3) { b[0] = (char) (0xE0 | (c >> 12)); b[1] = (char) (0x80 | ((c >> 6) & 0x3F)); b[2] = (char) (0x80 | (c & 0x3F)); }
    else { b[0] = (char) (0xF0 | (c >> 18)); b[1] = (char) (0x80 | ((c >> 12) & 0x3F)); b[2] = (char) (0x80 | ((c >> 6) & 0x3F)); b[3] = (char) (0x80 | (c & 0x3F)); }
    if (n + len > 24) return;
    for (int k = 0; k < len; ++k) out[n++] = b[k];
}

/// Walks the UTF-8 characters of `s`: calls `f(c)` for each whole one and `bad()` for a byte that does not start one;
/// returns the length of an unfinished character at the end (0 if none).
template <class F, class B>
size_t walk(const std::string& s, F&& f, B&& bad) {
    size_t i = 0;
    while (i < s.size()) {
        const uint8_t b = (uint8_t) s[i];
        const int len = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
        if (len == 0) { bad(); ++i; continue; }
        if (i + (size_t) len > s.size()) {   // unfinished: whole if its bytes so far are lead + continuation
            bool cont = true;
            for (size_t k = i + 1; k < s.size(); ++k) cont = cont && ((uint8_t) s[k] >> 6) == 2;
            if (cont) return s.size() - i;
            bad();
            ++i;
            continue;
        }
        uint32_t c = len == 1 ? b : len == 2 ? (b & 0x1F) : len == 3 ? (b & 0x0F) : (b & 0x07);
        bool ok = true;
        for (int k = 1; k < len && ok; ++k) {
            const uint8_t x = (uint8_t) s[i + (size_t) k];
            ok = (x >> 6) == 2;
            c = (c << 6) | (x & 0x3F);
        }
        if (!ok) { bad(); ++i; continue; }
        f(c);
        i += (size_t) len;
    }
    return 0;
}

bool hex_letters(std::string_view s) {   // (qc_hex_guard)
    return std::all_of(s.begin(), s.end(), [](char ch) { return (ch | 0x20) >= 'a' && (ch | 0x20) <= 'f'; });
}

/// The script of a character a token leaves unfinished, from its first bytes: 1 Han, 3 kana, 4 is_other, 0 none of them or
/// not known.
int partial_script(const std::string& s, size_t left) {
    if (left == 0) return 0;
    const uint8_t b0 = (uint8_t) s[s.size() - left], b1 = left > 1 ? (uint8_t) s[s.size() - left + 1] : 0;
    if (b0 >= 0xE4 && b0 <= 0xE9) return 1;                                   // U+4000..U+9FFF
    if (b0 == 0xE3 && b1 >= 0x81 && b1 <= 0x83) return 3;                     // U+3040..U+30FF
    if (b0 == 0xE3 && b1 >= 0x90) return 1;                                   // U+3400..U+3FFF
    if (b0 == 0xEF && b1 >= 0xA4 && b1 <= 0xAB) return 1;                     // U+F900..U+FAFF
    if (b0 == 0xEF && (b1 == 0xBD || b1 == 0xBE)) return 3;                   // U+FF40..U+FFBF: half-width katakana
    if (b0 == 0xF0 && b1 >= 0xA0 && b1 <= 0xBF) return 1;                     // U+20000..U+3FFFF
    if ((b0 >= 0xD0 && b0 <= 0xDF) || b0 == 0xE0) return 4;                   // U+0400..U+0FFF
    if (b0 == 0xE1 && (b1 == 0xBA || b1 == 0xBB)) return 4;                   // U+1E80..U+1EFF
    // (a lone 0xE1, 0xE2, 0xEA or 0xEF says nothing: Hangul, punctuation and Latin share them; so do the second bytes
    // left out here, and the piece that finishes the character decides)
    if (b0 == 0xE1 && ((b1 >= 0x80 && b1 <= 0x83) || (b1 >= 0x88 && b1 <= 0xB3))) return 4;   // U+1000..10FF, U+1200..1CFF
    if (b0 == 0xE2 && (b1 == 0xB0 || (b1 >= 0xB2 && b1 <= 0xB7))) return 4;   // U+2C00..2C3F, U+2C80..2DFF
    if (b0 == 0xEA && ((b1 >= 0x80 && b1 <= 0x9B) || (b1 >= 0xA0 && b1 <= 0xA4) || (b1 >= 0xA6 && b1 <= 0xAB) ||
                       b1 == 0xAE || b1 == 0xAF))
        return 4;                                                             // U+A000..A6FF, A800..A93F, A980..AAFF, AB80..ABFF
    if (b0 == 0xEF && ((b1 >= 0xAD && b1 <= 0xB7) || b1 == 0xBA)) return 4;   // U+FB40..FDFF, U+FE80..FEBF
    if (b0 == 0xF0 && ((b1 >= 0x90 && b1 <= 0x9A) || b1 == 0x9E)) return 4;   // U+10000..1AFFF, U+1E000..1EFFF
    return 0;
}

/// The scripts (1 Han, 2 kana, 4 another script's letter, not Greek) of the token's characters outside parentheses, the
/// token starting outside one or inside one (qc_lang_paren).
uint8_t outside_scripts(const std::string& s, bool inside) {
    int depth = inside ? 1 : 0;
    uint8_t r = 0;
    const size_t left = walk(s, [&](uint32_t c) {
        if (c == '(' || c == 0xFF08) { ++depth; return; }
        if (c == ')' || c == 0xFF09) { depth = std::max(0, depth - 1); return; }
        if (c == '\n') depth = 0;
        if (depth > 0) return;
        if (is_han(c)) r |= 1;
        if (is_kana(c)) r |= 2;
        if (is_other(c)) r |= 4;
    }, [] {});
    if (depth == 0) {   // the first bytes of a character the next token finishes
        if (const int p = partial_script(s, left); p == 1) r |= 1;
        else if (p == 3) r |= 2;
        else if (p == 4) r |= 4;
    }
    return r;
}

uint32_t token_flags(const std::string& s) {
    uint32_t f = 0;
    bool word = false, whole = true;   // ASCII letters, and nothing else but a space before them
    bool blank = !s.empty(), lead = true, safe = !s.empty();
    int pair = 0;   // 1: an opening parenthesis with spaces alone after it
    uint8_t prev = 0;
    int run = 0;
    bool first = true;
    int lead_word = 0;   // (qc_lang_latin) 0 before the token's first word, 1 inside it, 2 past it or none
    const size_t left = walk(s, [&](uint32_t c) {
        if (lead_word < 2) {
            if (is_latin(c)) {
                if (lead_word == 0 && is_lower_latin(c)) f |= LangMask::kLeadLower;
                if (is_marked(c)) f |= LangMask::kMark;
                lead_word = 1;
            } else if (lead_word == 1 || c != ' ') {
                lead_word = 2;
            }
        }
        if (is_kana(c)) f |= LangMask::kKana;
        if (is_foreign_letter(c)) f |= LangMask::kForeign;
        if (is_latin(c)) f |= LangMask::kLatin;
        if (is_other(c)) f |= LangMask::kOther;
        if (is_latin(c) || is_hangul(c) || is_han(c) || is_kana(c) || is_foreign_letter(c) || (c >= '0' && c <= '9')) f |= LangMask::kContent;
        if (int mk = 0; shared_vowel(c, mk) != 0) f |= LangMask::kAccent;
        if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') word = true;
        else if (c != ' ' || word) whole = false;
        if (c == '(' || c == 0xFF08) f |= LangMask::kOpen;
        if (c == ')' || c == 0xFF09) f |= LangMask::kClose;
        if (!is_safe(c)) safe = false;
        if (c != ' ' && c != '\t') {
            blank = false;
            if (lead) {
                if (is_hangul(c)) f |= LangMask::kLeadHangul;
                if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') f |= LangMask::kLeadLatin;
                if (c == ')' || c == 0xFF09) f |= LangMask::kLeadClose;
                if (c == '\n') f |= LangMask::kLeadNewline;
            }
            lead = false;
        }
        if (c == '(' || c == 0xFF08) pair = 1;
        else if (pair == 1 && (c == ')' || c == 0xFF09)) f |= LangMask::kEmptyPair;
        else if (c != ' ') pair = 0;
        const uint8_t k = cls(c);
        if (k == 1) f |= LangMask::kHan;
        if (first && k == 1) f |= LangMask::kLeadHan;
        first = false;
        run = k == 1 ? run + 1 : 0;
        if (run >= 2) f |= LangMask::kRun;
        if (k == 1 && prev == 2) f |= LangMask::kGlued;
        prev = k;
    }, [&] { run = 0; prev = 0; first = false; blank = false; lead = false; pair = 0; safe = false; whole = false; lead_word = 2; });
    if (word && whole && left == 0) f |= LangMask::kWord;
    if ((f & LangMask::kAccent) && viet_syllable(std::string_view(s).substr(s.front() == ' ' ? 1 : 0))) f |= LangMask::kViet;
    if (blank) f |= LangMask::kBlank;
    if (safe && left == 0) f |= LangMask::kSafe;
    if (!s.empty() && ((uint8_t) s.front() >> 6) == 2) f |= LangMask::kPiece;
    // a sign that ties what follows to the word before it ("고" + "_" + "extend", "구조를" + "/" + "bind", "의" + ".ease")
    if (!s.empty() && (std::string_view("_/\\@#~^").find(s.front()) != std::string_view::npos ||
                       (s.front() == '.' && s.size() > 1 && ((s[1] | 0x20) >= 'a' && (s[1] | 0x20) <= 'z'))))
        f |= LangMask::kJoin;
    // the first bytes of a character the next token finishes: Han or kana as the character will be
    if (const int p = partial_script(s, left); p == 3) {
        f |= LangMask::kKana;
    } else if (p == 4) {
        f |= LangMask::kOther;
    } else if (p == 1) {
        f |= LangMask::kHan;
        if (first) f |= LangMask::kLeadHan;
        if (prev == 1) f |= LangMask::kRun;
        if (prev == 2) f |= LangMask::kGlued;
    }
    return f;
}

}  // namespace

/// QC_LANG_PROBE: the linear probe on a row's head input (lang_guard.hpp).
struct LangProbe {
    std::vector<float> w;
    float b = 0.0f;
};

namespace {

const LangProbe* lang_probe() {
    static const std::unique_ptr<LangProbe> probe = []() -> std::unique_ptr<LangProbe> {
        const char* path = std::getenv("QC_LANG_PROBE");
        if (path == nullptr || *path == '\0') return nullptr;
        std::FILE* f = std::fopen(path, "rb");
        auto p = std::make_unique<LangProbe>();
        char magic[4] = {};
        int32_t n = 0;
        bool ok = f != nullptr && std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "QCLP", 4) == 0 &&
                  std::fread(&n, 4, 1, f) == 1 && n > 0 && n <= (1 << 20);
        if (ok) {
            p->w.resize((size_t) n);
            ok = std::fread(p->w.data(), 4, (size_t) n, f) == (size_t) n && std::fread(&p->b, 4, 1, f) == 1;
        }
        if (f != nullptr) std::fclose(f);
        if (!ok) {
            basalt::log::info("basalt serve", "language guard: QC_LANG_PROBE=%s is not a probe file (\"QCLP\", int32 n, n float32, "
                              "a float32): no probe", path);
            return nullptr;
        }
        basalt::log::info("basalt serve", "language guard: probe of %d weights from %s; a strict answer's gloss opened by a "
                          "window's last pick is left out over %g (--exp qc_lang_probe_thr), its parentheses penalized by %g "
                          "(--exp qc_lang_probe_pen)", (int) n, path, basalt::core::exp_flag("qc_lang_probe_thr", 0),
                          basalt::core::exp_flag("qc_lang_probe_pen", (double) lang_delta_default(true)));
        return p;
    }();
    return probe.get();
}

}  // namespace

float lang_delta_default(bool strict) {
    static const float lenient = (float) basalt::core::exp_flag("qc_lang_delta", 5);
    static const float hard = (float) basalt::core::exp_flag("qc_lang_strict_delta", 100);
    return strict ? hard : lenient;
}

const LangMask* lang_mask(const basalt::program::grammar::PackVocab& pv) {
    if (!pv.vocab) return nullptr;
    static std::mutex mu;
    static std::map<uint64_t, std::unique_ptr<LangMask>> built;
    std::lock_guard<std::mutex> lk(mu);
    auto& slot = built[pv.vocab->id()];
    if (!slot) {
        auto m = std::make_unique<LangMask>();
        const size_t n = pv.vocab->size();
        m->flags.assign(n, 0);
        m->text.resize(n);
        m->outside.assign(n, 0);
        m->think_open = pv.think_open;
        m->think_close = pv.think_close;
        for (size_t i = 0; i < n; ++i) {
            m->text[i] = pv.vocab->bytes((int32_t) i);
            if (m->text[i] == "<tool_call>") m->call_open = (int32_t) i;
            else if (m->text[i] == "</tool_call>") m->call_close = (int32_t) i;
            const uint32_t f = token_flags(m->text[i]);
            m->flags[i] = f;
            m->outside[i] = (uint8_t) (outside_scripts(m->text[i], false) | outside_scripts(m->text[i], true) << 4);
            if (const std::string& s = m->text[i]; !s.empty() && s.size() <= 6 && hex_letters(s)) m->hex_letters.emplace(s, (int32_t) i);
            m->run_tokens += (f & (LangMask::kRun | LangMask::kKana)) != 0;
            m->kana_tokens += (f & LangMask::kKana) != 0;
            m->han_tokens += (f & LangMask::kHan) != 0;
        }
        basalt::log::info("basalt serve", "language guard: %zu tokens with 2+ Han in a row or kana (%zu with kana), %zu with "
                          "Han, of %zu; penalty %g lenient, %g strict (--exp qc_lang_delta, qc_lang_strict_delta); tool "
                          "calls %d..%d left alone", m->run_tokens, m->kana_tokens, m->han_tokens, n,
                          (double) lang_delta_default(false), (double) lang_delta_default(true), m->call_open, m->call_close);
        slot = std::move(m);
    }
    return slot.get();
}

LangGuard::LangGuard(const LangMask& m, float delta, bool strict, const int64_t* ids, size_t n, bool other_ok, int args, int latin)
    : args_(strict && (args >= 0 ? args != 0 : basalt::core::exp_flag("qc_lang_args", 0) != 0)),
      m_(m), delta_(delta), strict_(strict), other_(strict && !other_ok && basalt::core::exp_flag("qc_lang_other", 1) != 0),
      fill_(strict && basalt::core::exp_flag("qc_lang_gloss_fill", 0) != 0),
      loop_((int) basalt::core::exp_flag("qc_lang_loop", 12)),
      loop_think_(basalt::core::exp_flag("qc_lang_loop_think", 1) != 0),
      loop_lines_((int) basalt::core::exp_flag("qc_lang_loop_lines", 5)),
      glue_(strict ? (int) basalt::core::exp_flag("qc_lang_glue", 2) : 0),
      gloss_ko_(basalt::core::exp_flag("qc_lang_gloss_ko", 1) != 0), repick_(strict && basalt::core::exp_flag("qc_lang_repick", 1) != 0),
      utf8_(strict && basalt::core::exp_flag("qc_lang_utf8", 1) != 0) {
    hold_ = basalt::core::exp_flag("qc_lang_gloss_hold", 0) != 0;
    probe_ = strict && !hold_ && !fill_ ? lang_probe() : nullptr;
    probe_thr_ = (float) basalt::core::exp_flag("qc_lang_probe_thr", 0);
    probe_pen_ = (float) basalt::core::exp_flag("qc_lang_probe_pen", (double) delta);
    open_pen_ = (float) basalt::core::exp_flag("qc_lang_open_pen", (double) delta);
    paren_ = strict && basalt::core::exp_flag("qc_lang_paren", 0) != 0;
    paren_len_ = (int) basalt::core::exp_flag("qc_lang_paren_len", 80);
    paren_glue_ = paren_ && basalt::core::exp_flag("qc_lang_paren_glue", 0) != 0;
    hyphen_ = glue_ > 0 ? (int) basalt::core::exp_flag("qc_lang_hyphen", 0) : 0;
    latin_mark_ = other_ && (latin >= 0 ? latin != 0 : basalt::core::exp_flag("qc_lang_latin", 0) != 0);
    bash_ = args_ && basalt::core::exp_flag("qc_lang_bash", 0) != 0;
    hex_ = (int) basalt::core::exp_flag("qc_hex_guard", 0);
    size_t from = 0;
    for (size_t i = n; i-- > 0;)
        if (ids[i] == m_.think_close || ids[i] == m_.think_open) {
            ctx_.answer = ids[i] == m_.think_close;
            from = i + 1;
            break;
        }
    // the context of the reply's start: the tokens after the tag (a reply this request continues), the last 64
    if (n - from > 64) from = n - 64;
    for (size_t i = from; i < n; ++i)
        if (ids[i] >= 0 && (size_t) ids[i] < m_.flags.size()) step(ctx_, (int32_t) ids[i]);
}

uint32_t LangGuard::line_end(const Ctx& c, int32_t t) const {
    if (c.answer || c.code || c.call || t < 0 || (size_t) t >= m_.text.size() || m_.text[(size_t) t].find('\n') == std::string::npos) return 0;
    if (c.line_tok + 1 < kLineMin || !(c.line_content || (m_.flags[(size_t) t] & LangMask::kContent))) return 0;
    const uint32_t h = (c.line_h ^ (uint32_t) t) * 16777619u;
    return h != 0 ? h : 1;
}

int LangGuard::cycle(const Ctx& c, int32_t t) const {
    const auto back = [&](int k) { return c.ring[(size_t) ((c.ring_at + kRing - k) % kRing)]; };   // the k-th last pick
    const int most = !c.answer && loop_think_ ? kUnitThink : kUnit;   // the thinking: two or three lines too
    for (int p = 1; p <= most; ++p) {
        if (c.ring_n < p || back(p) != t) continue;
        bool content = (m_.flags[(size_t) t] & LangMask::kContent) != 0;
        for (int k = 1; k < p && !content; ++k) content = (m_.flags[(size_t) back(k)] & LangMask::kContent) != 0;
        // (a longer unit, a line or a sentence: half as often; signs alone: a table's lines and a ruler repeat too)
        const int times = (p <= 8 ? loop_ : p <= kUnit ? std::max(2, loop_ / 2) : std::max(2, loop_ / 3)) * (content ? 3 : 8) / 3;
        if (p * times - 1 > c.ring_n) continue;
        bool same = true;   // the pick and the picks before it, each the one a period earlier
        for (int j = 1; j < p * (times - 1) && same; ++j) same = back(j) == back(j + p);
        if (same) return p;
    }
    return 0;
}

bool LangGuard::repeats(const Ctx& c, int32_t t) const {
    const std::string_view word(c.gloss_word, c.gloss_word_n);
    std::string_view s = m_.text[(size_t) t];
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    if (s.empty() || !(m_.flags[(size_t) t] & LangMask::kLeadHangul)) return false;
    return s.size() <= word.size() ? word.compare(0, s.size(), s) == 0 : s.compare(0, word.size(), word) == 0;
}

int LangGuard::completes(const Ctx& c, int32_t t) const {
    if (c.pend_n == 0 || t < 0 || (size_t) t >= m_.text.size()) return 0;
    const std::string& tok = m_.text[(size_t) t];
    if (tok.empty() || ((uint8_t) tok[0] >> 6) != 2) return 0;   // no continuation byte: the character stays unfinished
    std::string s(c.pend, c.pend_n);
    s.append(tok, 0, std::min<size_t>(tok.size(), 3));
    const uint8_t b = (uint8_t) s[0];
    const size_t len = (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
    if (len == 0) return 0;
    if (s.size() < len) return partial_script(s, s.size());   // still unfinished: its first bytes say
    uint32_t ch = len == 2 ? (b & 0x1F) : len == 3 ? (b & 0x0F) : (b & 0x07);
    for (size_t k = 1; k < len; ++k) {
        const uint8_t x = (uint8_t) s[k];
        if ((x >> 6) != 2) return 0;
        ch = (ch << 6) | (x & 0x3F);
    }
    return is_han(ch) ? 1 : is_kana(ch) ? 3 : is_other(ch) ? 4 : 0;
}

bool LangGuard::viet(const Ctx& c, int32_t t) const {
    const uint32_t f = m_.flags[(size_t) t];
    if (!(f & LangMask::kAccent)) return false;
    const std::string& s = m_.text[(size_t) t];
    if (!c.latin || s.front() == ' ') return (f & LangMask::kViet) != 0;
    if (c.lat_n > sizeof c.lat) return false;
    return viet_syllable(std::string(c.lat, c.lat_n) + s);   // ("ri" + "êng")
}

bool LangGuard::marked(const Ctx& c, int32_t t) const {
    if (!latin_mark_ || c.code || c.inline_code || c.pend_n > 0) return false;
    const uint32_t f = m_.flags[(size_t) t];
    if (!(f & LangMask::kMark)) return false;
    const std::string& s = m_.text[(size_t) t];
    const bool on = c.latin && s.front() != ' ';   // the word goes on ("do" + "ğru")
    if (on ? !c.lat_ko : !((c.prev == 2 || c.ko_sp) && (f & LangMask::kLeadLower))) return false;
    // the word so far: a pinyin syllable with its tone is left alone ("불 bù", "원 w" + "én")
    size_t a = 0, e;
    while (a < s.size() && s[a] == ' ') ++a;
    for (e = a; e < s.size() && ((((uint8_t) s[e] | 0x20) >= 'a' && ((uint8_t) s[e] | 0x20) <= 'z') || (uint8_t) s[e] >= 0x80); ++e) {}
    if (on && c.lat_n > sizeof c.lat) return true;
    if (!c.roman) return true;   // no romanization in the reply so far: "자기 chú의", "구조물의 hài hòa" are not pinyin
    return !pinyin_syllable((on ? std::string(c.lat, c.lat_n) : std::string()) + s.substr(a, e - a));
}

int LangGuard::joins(const Ctx& c, int32_t t) const {
    const std::string& tok = m_.text[(size_t) t];
    if (tok.empty()) return 1;
    std::string s(c.pend, c.pend_n);
    s += tok;
    bool bad = false, safe = true;
    walk(s, [&](uint32_t ch) { safe = safe && is_safe(ch); }, [&] { bad = true; });
    return bad ? 0 : safe ? 1 : 2;
}

bool LangGuard::broken(const Ctx& c, int32_t t) const {
    return utf8_ && (c.pend_n > 0 || (m_.flags[(size_t) t] & LangMask::kPiece)) && joins(c, t) == 0;
}

bool LangGuard::glued(const Ctx& c, int32_t t, bool hyphen_only) const {
    if (glue_ <= 0 || c.code || c.inline_code || c.pend_n > 0) return false;
    // (qc_lang_hyphen) a run that starts after Hangul and a hyphen: the hyphen picked before, or the token's first byte
    const std::string& tok = m_.text[(size_t) t];
    const bool hy_lead = hyphen_ > 0 && c.prev == 2 && !tok.empty() && tok.front() == '-';
    const bool hy = hyphen_ > 0 && (c.hy || hy_lead);
    if (hyphen_only ? !hy && !(c.glue_n > 0 && c.glue_hy) : (c.prev != 2 && c.glue_n == 0 && !hy)) return false;
    const bool on = c.prev != 2 && !hy;   // the run goes on (its letters so far are the Latin word the context holds)
    int n = on ? c.glue_n : 0, low = on ? c.glue_low : 0, own = 0;
    char w[8];
    size_t wn = on && c.lat_n <= sizeof w ? c.lat_n : 0;
    bool fits = !on || c.lat_n <= sizeof w;
    std::copy(c.lat, c.lat + wn, w);
    for (const char ch : std::string_view(tok).substr(hy_lead ? 1 : 0)) {
        if ((ch | 0x20) < 'a' || (ch | 0x20) > 'z') break;
        ++n;
        ++own;
        low += ch >= 'a';
        if (wn < sizeof w) w[wn++] = ch;
        else fits = false;
    }
    if (own == 0 || n < glue_ || low < 2) return false;
    return !(fits && is_unit(std::string_view(w, wn)));
}

bool LangGuard::penalized(const Ctx& c, int32_t t) const {
    if (off(c) || t < 0 || (size_t) t >= m_.flags.size()) return false;
    if (c.call && c.arg == 2) return code_glued(c, t);   // (qc_lang_args) a code file's text; a document's: the answer's rules
    if (paren_ && c.depth > 0) {   // inside a parenthesis the text is left as it is; what the token holds after its end is not
        if (broken(c, t)) return true;
        if (paren_glue_ && (paren_glued(c, t) || glued(c, t))) return true;   // (qc_lang_paren_glue) "(… 값도同样是 …)", "(…만counting)"
        if (hyphen_ > 0 && glued(c, t, true)) return true;   // (qc_lang_hyphen) "(…에서-found된)"
        const uint8_t s = (uint8_t) (m_.outside[(size_t) t] >> 4);
        return (s & 3) != 0 || (other_ && (s & 4) != 0);
    }
    if (const int done = completes(c, t); done == 4) {
        if (other_) return true;
    } else if (done != 0) {   // the token finishes a Han or kana character
        if (strict_) return true;
        if (done == 3) return c.line_hangul;
        return c.gloss ? c.prev == 2 : c.prev != 0;
    }
    uint32_t f = m_.flags[(size_t) t];
    if (paren_) {   // the token's scripts are those of its characters outside a parenthesis ("(元" holds none)
        const uint8_t s = m_.outside[(size_t) t] & 15;
        f = (f & ~(uint32_t) (LangMask::kHan | LangMask::kKana | LangMask::kOther)) | ((s & 1) ? (uint32_t) LangMask::kHan : 0u) |
            ((s & 2) ? (uint32_t) LangMask::kKana : 0u) | ((s & 4) ? (uint32_t) LangMask::kOther : 0u);
    }
    if (other_ && ((f & LangMask::kOther) || viet(c, t))) return true;
    if (marked(c, t)) return true;   // (qc_lang_latin) "수행도 doğru 방향으로", "사업 modèle에"
    if (broken(c, t) || glued(c, t)) return true;
    if (strict_) {   // Han, kana, and an empty gloss or one that starts the word again: "()", "기(기)"
        if ((f & (LangMask::kKana | LangMask::kHan)) != 0 || ((f & LangMask::kEmptyPair) && c.prev_ns == 2)) return true;
        if (!(c.gloss && c.gloss_empty)) return false;
        if (f & LangMask::kLeadClose) return true;
        return c.gloss_word_n > 0 && repeats(c, t);
    }
    if (f & LangMask::kKana) return c.line_hangul;   // lenient: a line without Hangul is Japanese
    if (!(f & LangMask::kHan)) return false;
    const bool lead_after = (f & LangMask::kLeadHan) && c.pend_n == 0;
    const bool glued = (f & LangMask::kGlued) || (lead_after && c.prev == 2);
    if (c.gloss) return glued;
    return (f & (LangMask::kRun | LangMask::kGlued)) || (lead_after && c.prev != 0);
}

void LangGuard::step(Ctx& c, int32_t t) const {
    if (t == m_.think_close) { c = Ctx{}; c.answer = true; return; }
    if (t == m_.think_open) { c = Ctx{}; c.answer = false; return; }
    if (t >= 0 && t == m_.call_open) {
        c.call = true;
        c.ring_n = 0;
        if (args_ || hex_ > 0) {   // (qc_lang_args, qc_hex_guard) the call's markup state starts empty
            c.arg = c.path_kind = c.fn_n = c.pa_n = c.cl_n = c.tl_n = 0;
            c.in_val = c.path_text = c.path_shell = c.path_seen = false;
            hex_reset(c);
        }
        return;
    }
    if (t >= 0 && t == m_.call_close) {
        if (args_ && c.arg != 0) value_reset(c);
        c.call = false;
        c.arg = 0;
        c.in_val = false;
        c.prev = c.prev_ns = 0; c.glue_n = c.glue_low = 0; c.glue_hy = c.hy = false; c.line_blank = true;
        hex_reset(c);
        return;
    }
    if (t < 0 || (size_t) t >= m_.text.size() || (c.call && !args_ && hex_ <= 0)) return;
    const std::string& tok = m_.text[(size_t) t];
    if (tok.empty()) return;
    if (c.call && !args_) {   // (qc_hex_guard) the call's markup alone: where a value is, and its path
        walk(tok, [&](uint32_t ch) { (void) call_char(c, ch); }, [] {});
        hex_step(c, tok);
        return;
    }
    const bool was_code = c.code;
    // kept through the redraw (a scan stops at a penalized pick before stepping), or lenient kana on a line without
    // Hangul (a Japanese line)
    if (penalized(c, t) || (!strict_ && !off(c) && !c.line_hangul && (m_.flags[(size_t) t] & LangMask::kKana)))
        c.free = true;
    std::string s;
    const std::string* src = &tok;
    if (c.pend_n > 0) {
        s.assign(c.pend, c.pend_n);
        s += tok;
        src = &s;
    }
    const auto on_char = [&](uint32_t ch) {
        if (ch == '`') {
            if (c.ticks == 0) c.fence_ok = c.line_blank;
            if (++c.ticks == 3 && c.fence_ok) { c.code = !c.code; c.inline_code = false; }
            return;
        }
        if ((c.ticks == 1 || c.ticks == 2) && !c.code) c.inline_code = !c.inline_code;
        c.ticks = 0;
        if (ch == '\n') {
            c.line_blank = true;
            c.inline_code = false;
        } else if (ch != ' ' && ch != '\t') {
            c.line_blank = false;
        }
        if (is_hangul(ch)) {   // the Hangul word so far
            if (c.prev != 2) c.word_n = 0;
            put_utf8(c.word, c.word_n, ch);
        }
        // the parentheses open on this line, for paren_len_ characters at most (qc_lang_paren)
        if (ch == '(' || ch == 0xFF08) {
            if (c.depth == 0) c.paren_n = 0;
            if (c.depth < 3) ++c.depth;
        } else if (ch == ')' || ch == 0xFF09) {
            if (c.depth > 0) --c.depth;
        } else if (ch == '\n') {
            c.depth = 0;
        }
        if (c.depth > 0 && (int) ++c.paren_n > paren_len_) c.depth = 0;
        if (ch == '(' || ch == 0xFF08) {
            c.gloss = c.gloss_empty = c.prev_ns == 2;
            if (c.gloss) {
                c.gloss_word_n = c.word_n;
                std::copy(c.word, c.word + c.word_n, c.gloss_word);
            }
        } else {
            if (ch != ' ') c.gloss_empty = false;
            if (c.gloss && !(is_han(ch) || ch == ' ' || ch == ',' || ch == 0xFF0C || ch == 0x3001 || ch == 0xB7 ||
                             ch == 0x30FB))
                c.gloss = false;   // a closing parenthesis, a line, or text other than Han: the gloss is over
        }
        // the ASCII letters written right after Hangul with nothing between ("붓" + "otle")
        if ((ch | 0x20) < 'a' || (ch | 0x20) > 'z') {
            c.glue_n = c.glue_low = 0;
            c.glue_hy = false;
        } else if (c.prev == 2 || c.hy) {
            c.glue_n = 1;
            c.glue_low = ch >= 'a';
            c.glue_hy = c.hy;
        } else if (c.glue_n > 0 && c.glue_n < 200) {
            ++c.glue_n;
            c.glue_low = (uint8_t) (c.glue_low + (ch >= 'a'));
        }
        c.hy = hyphen_ > 0 && ch == '-' && c.prev == 2;   // (qc_lang_hyphen)
        const bool after_ko = c.prev == 2 || c.ko_sp;   // (qc_lang_latin) right after Hangul, or the spaces after it
        const bool was_latin = c.latin;
        c.ko_sp = ch == ' ' && after_ko;
        if (is_roman_mark(ch)) c.roman = true;
        c.prev = cls(ch);
        c.latin = is_latin(ch) || (ch >= 0x1E00 && ch <= 0x1EFF);
        if (c.latin && !was_latin) c.lat_ko = after_ko && is_lower_latin(ch);
        if (!c.latin) {
            c.lat_n = 0;
        } else if (c.lat_n <= sizeof c.lat) {
            char b[24];
            uint8_t n = 0;
            put_utf8(b, n, ch);
            if (c.lat_n + n > sizeof c.lat) {
                c.lat_n = 255;
            } else {
                std::copy(b, b + n, c.lat + c.lat_n);
                c.lat_n = (uint8_t) (c.lat_n + n);
            }
        }
        // emphasis and quotes between a word and its gloss do not count
        if (!(ch == ' ' || ch == '*' || ch == '_' || ch == '\'' || ch == '"' || (ch >= 0x2018 && ch <= 0x201D) ||
              (ch >= 0x300C && ch <= 0x300F)))
            c.prev_ns = c.prev;
        if (c.prev == 2 || ch == '\n') { c.free = false; c.strikes = 0; }
        if (c.prev == 2) c.line_hangul = true;
        else if (ch == '\n') c.line_hangul = false;
    };
    const auto on_bad = [&] { c.prev = c.prev_ns = 0; c.latin = false; c.ko_sp = c.lat_ko = false; c.lat_n = 0; c.glue_n = c.glue_low = 0; c.glue_hy = c.hy = false; c.ticks = 0; c.line_blank = false; };
    // (qc_lang_args) inside a tool call the markup is read, and the text context steps over a judged value's characters alone
    const size_t left = !c.call ? walk(*src, on_char, on_bad)
                                : walk(*src, [&](uint32_t ch) { if (call_char(c, ch)) on_char(ch); }, [&] { if (c.arg != 0) on_bad(); });
    if (hex_ > 0) {
        if (c.code != was_code) {   // a block's state starts empty, with its language
            hex_reset(c);
            if (c.code) {
                c.hx_info = 1;
                const size_t at = tok.rfind("```");
                hex_step(c, at != std::string::npos ? tok.substr(at + 3) : std::string());
            }
        } else {
            hex_step(c, tok);
        }
    }
    // backticks that end the token settle now: the next pick is judged inside or outside inline code (a fence was
    // settled at its third)
    if ((c.ticks == 1 || c.ticks == 2) && !c.code) c.inline_code = !c.inline_code;
    c.ticks = 0;
    c.pend_n = (uint8_t) std::min<size_t>(left, 3);
    for (size_t k = 0; k < c.pend_n; ++k) c.pend[k] = (*src)[src->size() - c.pend_n + k];
    // the thinking's lines: a line's hash is kept when the line ends, outside code
    if (!c.answer) {
        if (const uint32_t h = line_end(c, t)) {
            c.lines[c.lines_at] = h;
            c.lines_at = (uint16_t) ((c.lines_at + 1) % kLines);
            if (c.lines_n < kLines) ++c.lines_n;
        }
        if (c.code || tok.find('\n') != std::string::npos) {
            c.line_h = 2166136261u;
            c.line_tok = 0;
            c.line_content = false;
        } else {
            c.line_h = (c.line_h ^ (uint32_t) t) * 16777619u;
            if (c.line_tok < 65535) ++c.line_tok;
            c.line_content = c.line_content || (m_.flags[(size_t) t] & LangMask::kContent) != 0;
        }
    }
    // the picks a repetition is looked for in: none of them code's (the thinking's inline code is looked at)
    if ((c.call && c.arg != 1) || c.code || (c.inline_code && (c.answer || !loop_think_))) {   // (a tool call: a document's argument alone)
        c.ring_n = 0;
    } else {
        c.ring[c.ring_at] = t;
        c.ring_at = (uint16_t) ((c.ring_at + 1) % kRing);
        if (c.ring_n < kRing) ++c.ring_n;
    }
    if (c.ban_left > 0) --c.ban_left;
    if (c.unglossed_left > 0) --c.unglossed_left;
}

namespace {
// (qc_lang_args): the arguments whose values write text, "tool.arg" (QC_LANG_ARGS, else the pi tools')
const std::vector<std::string>& judged_args() {
    static const std::vector<std::string> v = [] {
        const char* e = std::getenv("QC_LANG_ARGS");
        const std::string s = e != nullptr && *e != '\0' ? e : "write.content,replace.text,insert.text,replace_match.replacement";
        std::vector<std::string> out;
        size_t at = 0;
        while (at <= s.size()) {
            const size_t end = std::min(s.find(',', at), s.size());
            std::string one = s.substr(at, end - at);
            while (!one.empty() && one.front() == ' ') one.erase(0, 1);
            while (!one.empty() && one.back() == ' ') one.pop_back();
            if (!one.empty()) out.push_back(one);
            at = end + 1;
        }
        return out;
    }();
    return v;
}

// a path's kind: 1 a document (its extension one of a text's), 2 another file
uint8_t path_kind_of(std::string_view p) {
    while (!p.empty() && (p.back() == ' ' || p.back() == '\r')) p.remove_suffix(1);
    const size_t slash = p.find_last_of("/\\");
    const std::string_view name = slash == std::string_view::npos ? p : p.substr(slash + 1);
    const size_t dot = name.rfind('.');
    if (dot == std::string_view::npos || dot + 1 >= name.size() || name.size() - dot > 10) return 2;
    std::string ext(name.substr(dot + 1));
    for (char& ch : ext) ch = (char) ((ch >= 'A' && ch <= 'Z') ? ch + 32 : ch);
    static const char* const docs[] = {"md", "markdown", "html", "htm", "txt", "rst", "adoc", "tex"};
    for (const char* d : docs)
        if (ext == d) return 1;
    return 2;
}

bool is_alpha(char ch) { return (ch | 0x20) >= 'a' && (ch | 0x20) <= 'z'; }
bool is_digit(char ch) { return ch >= '0' && ch <= '9'; }
bool is_hex(char ch) { return is_digit(ch) || ((ch | 0x20) >= 'a' && (ch | 0x20) <= 'f'); }
std::string lower(std::string_view s) {
    std::string r(s);
    for (char& ch : r) ch = (char) ((ch >= 'A' && ch <= 'Z') ? ch + 32 : ch);
    return r;
}
std::string ext_of(std::string_view p) {   // a path's extension, lower case ("": none)
    while (!p.empty() && (p.back() == ' ' || p.back() == '\r')) p.remove_suffix(1);
    const size_t dot = p.rfind('.');
    return dot == std::string_view::npos || p.size() - dot > 10 ? std::string() : lower(p.substr(dot + 1));
}
// (qc_hex_guard) a file of text, not of code (HTML is code here)
bool text_path(std::string_view p) {
    static constexpr std::string_view k[] = {"md", "markdown", "txt", "rst", "adoc", "tex"};
    return std::find(std::begin(k), std::end(k), ext_of(p)) != std::end(k);
}
// ... of commands, or of a program's output: words follow values there
bool shell_path(std::string_view p) {
    static constexpr std::string_view k[] = {"sh", "bash", "zsh", "fish", "ps1", "bat", "cmd", "log", "out", "csv", "tsv"};
    return std::find(std::begin(k), std::end(k), ext_of(p)) != std::end(k);
}
bool shell_lang(std::string_view l) {   // ... a block's language
    static constexpr std::string_view k[] = {"sh", "bash", "zsh", "fish", "shell", "console", "terminal", "powershell", "ps1", "bat", "cmd",
                                             "text", "txt", "plaintext", "log", "output", "csv", "md", "markdown"};
    return std::find(std::begin(k), std::end(k), l) != std::end(k);
}
// the words that may follow a value after a space: the operators and keywords of the usual languages
bool after_value(std::string_view w) {
    static constexpr std::string_view k[] = {"and", "as", "between", "div", "do", "downto", "else", "end", "for", "from", "group", "having",
                                             "if", "in", "instanceof", "into", "is", "join", "limit", "mod", "not", "of", "on", "or", "order",
                                             "satisfies", "shl", "shr", "step", "then", "to", "union", "unless", "until", "upto", "ushr",
                                             "when", "where", "while", "with", "xor"};
    const std::string l = lower(w);
    return std::find(std::begin(k), std::end(k), l) != std::end(k);
}
// the letters that may end a literal: C's, C#'s, JavaScript's and Rust's suffixes (or their first token)
bool literal_suffix(std::string_view w) {
    static constexpr std::string_view k[] = {"u", "l", "ul", "lu", "ll", "ull", "llu", "z", "uz", "n", "i", "us", "is", "usize", "isize",
                                             "u8", "u16", "u32", "u64", "u128", "i8", "i16", "i32", "i64", "i128"};
    const std::string l = lower(w);
    return std::find(std::begin(k), std::end(k), l) != std::end(k);
}

bool lead_kana(const std::string& s) {   // the token's first character is kana (three bytes in UTF-8)
    if (s.size() < 3 || ((uint8_t) s[0] >> 4) != 14) return false;
    const uint32_t ch = ((uint32_t) ((uint8_t) s[0] & 0x0F) << 12) | ((uint32_t) ((uint8_t) s[1] & 0x3F) << 6) | ((uint8_t) s[2] & 0x3F);
    return is_kana(ch);
}
}  // namespace

bool LangGuard::call_char(Ctx& c, uint32_t ch) const {
    if (!c.in_val) {   // the markup: "<function=NAME>" and "<parameter=NAME>" lines
        if (ch == '\n') {
            const std::string_view l(c.cl, c.cl_n < sizeof c.cl ? c.cl_n : 0);
            if (l.size() > 11 && l.compare(0, 10, "<function=") == 0 && l.back() == '>' && l.size() - 11 <= sizeof c.fn) {
                c.fn_n = (uint8_t) (l.size() - 11);
                std::copy(l.begin() + 10, l.end() - 1, c.fn);
                c.path_kind = 0;
            } else if (l.size() > 12 && l.compare(0, 11, "<parameter=") == 0 && l.back() == '>' && l.size() - 12 <= sizeof c.pa) {
                c.pa_n = (uint8_t) (l.size() - 12);
                std::copy(l.begin() + 11, l.end() - 1, c.pa);
                c.in_val = true;
                c.tl_n = 0;
                const std::string name = std::string(c.fn, c.fn_n) + "." + std::string(c.pa, c.pa_n);
                const auto& judged = judged_args();
                const bool bash = bash_ && name == "bash.command";   // (qc_lang_bash) judged as a code file's text
                const bool on = args_ && (bash || std::find(judged.begin(), judged.end(), name) != judged.end());
                hex_reset(c);
                const std::string_view pa(c.pa, c.pa_n);
                const bool shell = c.path_shell || pa == "command" || pa == "cmd" || pa == "commands" || pa == "args";
                c.arg = on ? (bash || c.path_kind == 2 ? 2 : 1) : 0;   // (no path yet: a document, as the answer)
                if (on) value_reset(c);
                c.hx_shell = shell;
                c.hx_named = c.path_seen && !shell;
            }
            c.cl_n = 0;
        } else if (c.cl_n < sizeof c.cl) {
            if (ch < 0x80) c.cl[c.cl_n++] = (char) ch;
            else c.cl_n = sizeof c.cl;   // not markup
        }
        return false;
    }
    // inside a value: its last bytes, for its end and a path's extension
    char b[24];
    uint8_t n = 0;
    put_utf8(b, n, ch);
    for (uint8_t k = 0; k < n; ++k) {
        if (c.tl_n == sizeof c.tl) {
            std::copy(c.tl + 1, c.tl + sizeof c.tl, c.tl);
            --c.tl_n;
        }
        c.tl[c.tl_n++] = b[k];
    }
    static constexpr std::string_view kEnd = "</parameter>";
    const std::string_view tail(c.tl, c.tl_n);
    if (tail.size() >= kEnd.size() && tail.compare(tail.size() - kEnd.size(), kEnd.size(), kEnd) == 0) {
        if (std::string_view(c.pa, c.pa_n) == "path") {   // the path: what came before "\n</parameter>"
            std::string_view p = tail.substr(0, tail.size() - kEnd.size());
            if (!p.empty() && p.back() == '\n') p.remove_suffix(1);
            c.path_kind = path_kind_of(p);
        }
        if (const std::string_view a(c.pa, c.pa_n); a == "path" || a == "file_path" || a == "filePath") {   // (qc_hex_guard)
            std::string_view p = tail.substr(0, tail.size() - kEnd.size());
            if (!p.empty() && p.back() == '\n') p.remove_suffix(1);
            c.path_text = text_path(p);
            c.path_shell = shell_path(p);
            c.path_seen = true;
        }
        const bool was = c.arg != 0;
        c.in_val = false;
        c.arg = 0;
        c.cl_n = 0;
        if (was) value_reset(c);
        return false;
    }
    return c.arg != 0;
}

void LangGuard::hex_reset(Ctx& c) const {
    c.hx = c.hx_blk = 0;
    c.hx_letter = c.hx_word = c.hx_cmt = false;
    c.hx_blank = true;
    c.hx_p1 = c.hx_p2 = c.hx_p3 = 0;
    c.hx_ns = c.hx_ns2 = c.hx_q = 0;
    c.hx_sign = c.hx_esc = c.hx_shell = c.hx_named = false;
    c.hx_info = c.hx_lang_n = 0;
}

void LangGuard::hex_step(Ctx& c, const std::string& tok) const {
    for (const char ch : tok) {
        if (c.hx_info != 0) {   // the fence's line: "```js title=..."
            if (ch == '\n') {
                c.hx_shell = shell_lang(std::string_view(c.hx_lang, c.hx_lang_n));
                c.hx_named = c.hx_lang_n > 0 && !c.hx_shell;
                c.hx_info = 0;
            } else if (c.hx_info == 1 && (is_alpha(ch) || is_digit(ch)) && c.hx_lang_n < sizeof c.hx_lang) {
                c.hx_lang[c.hx_lang_n++] = (char) (ch | 0x20);
            } else if (c.hx_lang_n > 0) {
                c.hx_info = 2;
            }
            continue;
        }
        const bool word = is_alpha(ch) || is_digit(ch) || ch == '_';
        if (c.hx >= 2 && is_hex(ch)) {
            if (c.hx < 11) ++c.hx;
            c.hx_letter = is_alpha(ch);
        } else if (c.hx == 1 && (ch == 'x' || ch == 'X')) {
            c.hx = 2;
        } else {
            c.hx = ch == '0' && !c.hx_word ? 1 : 0;
            if (c.hx == 1)   // ("a=0x10 b" is a shell's as often as a program's)
                c.hx_sign = c.hx_ns == '=' ? c.hx_named || c.hx_p1 == ' ' || c.hx_p2 == ' '
                                           : c.hx_ns != 0 && std::string_view("[,(:{|&+-?").find(c.hx_ns) != std::string_view::npos;
        }
        c.hx_word = word;
        if (ch == '\n') {
            c.hx_cmt = false;
            c.hx_blank = true;
            c.hx_p1 = c.hx_p2 = c.hx_p3 = 0;
            c.hx_q = 0;
            c.hx_esc = false;
            continue;
        }
        const char p1 = c.hx_p1, p2 = c.hx_p2;
        if (c.hx_blk == 1) {
            if (p1 == '*' && ch == '/') c.hx_blk = 0;
        } else if (c.hx_blk == 2) {
            if (p2 == '-' && p1 == '-' && ch == '>') c.hx_blk = 0;
        } else if (!c.hx_cmt) {
            const bool quote = p2 == '"' || p2 == '\'' || p2 == '`';   // a string that starts like a comment: "//cdn", '/*'
            if (p1 == '/' && ch == '/' && p2 != ':' && !quote) c.hx_cmt = true;                      // (not "https://")
            else if (p1 == '/' && ch == '*' && !is_alpha(p2) && !is_digit(p2) && !quote) c.hx_blk = 1;   // (not "image/*")
            else if (c.hx_p3 == '<' && p2 == '!' && p1 == '-' && ch == '-') c.hx_blk = 2;            // (not "!--i")
            else if (p1 == '#' && ch == ' ' && (p2 == 0 || p2 == ' ' || p2 == '\t')) c.hx_cmt = true;
            else if (ch == '*' && c.hx_blank) c.hx_cmt = true;                    // (a doc comment's line)
        }
        if (c.hx_cmt || c.hx_blk != 0) {
            if (c.hx_ns == '/' || c.hx_ns == '#') { c.hx_ns = c.hx_ns2; c.hx_ns2 = 0; }   // the comment's own first character
        } else {
            if (c.hx_esc) c.hx_esc = false;
            else if (c.hx_q != 0 && ch == '\\') c.hx_esc = true;
            else if (c.hx_q != 0) { if (ch == c.hx_q) c.hx_q = 0; }
            else if (ch == '"' || ch == '\'' || ch == '`') c.hx_q = ch;
            if (ch != ' ' && ch != '\t') { c.hx_ns2 = c.hx_ns; c.hx_ns = ch; }
        }
        if (ch != ' ' && ch != '\t') c.hx_blank = false;
        c.hx_p3 = p2;
        c.hx_p2 = p1;
        c.hx_p1 = ch;
    }
}

bool LangGuard::hex_bad(const Ctx& c, int32_t t) const {
    if (c.hx < 2 + 1 || c.hx > 2 + 5 || t < 0 || (size_t) t >= m_.text.size() || !hex_on(c)) return false;
    const bool placed = c.hx_sign && c.hx_q == 0 && !c.hx_shell;   // where a program writes a value
    if (!c.hx_letter && !placed) return false;
    const bool no_length = c.hx == 2 + 3 || c.hx == 2 + 5;   // no value has 3 or 5 digits
    const std::string_view s = m_.text[(size_t) t];
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    if (i == s.size()) return false;
    size_t e = i;
    if (i > 0) {
        while (e < s.size() && is_alpha(s[e])) ++e;
        if (c.hx_letter && e == s.size() && hex_letters(s.substr(i))) return true;   // a space inside the value
        if (e == i) return placed && (uint8_t) s[i] >= 0x80;
        return (placed || no_length) && !after_value(s.substr(i, e - i));
    }
    if (!c.hx_letter || !no_length) return false;
    while (i < s.size() && is_hex(s[i])) ++i;
    e = i;
    while (e < s.size() && (is_alpha(s[e]) || is_digit(s[e]))) ++e;
    return e > i && !literal_suffix(s.substr(i, e - i));
}

int32_t LangGuard::hex_join(const Ctx& c, int32_t t) const {
    if (t < 0 || (size_t) t >= m_.text.size()) return -1;
    std::string_view s = m_.text[(size_t) t];
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    const size_t n = (size_t) (c.hx - 2) + s.size();
    if (s.empty() || s.size() == m_.text[(size_t) t].size() || (n > 6 && n != 8)) return -1;
    const auto it = m_.hex_letters.find(std::string(s));
    return it != m_.hex_letters.end() ? it->second : -1;
}

void LangGuard::value_reset(Ctx& c) const {
    Ctx fresh;
    fresh.answer = c.answer;
    fresh.call = c.call;
    fresh.arg = c.arg;
    fresh.in_val = c.in_val;
    fresh.path_kind = c.path_kind;
    fresh.path_text = c.path_text;
    fresh.path_shell = c.path_shell;
    fresh.path_seen = c.path_seen;
    fresh.fn_n = c.fn_n;
    fresh.pa_n = c.pa_n;
    fresh.cl_n = c.cl_n;
    fresh.tl_n = c.tl_n;
    std::copy(c.fn, c.fn + sizeof c.fn, fresh.fn);
    std::copy(c.pa, c.pa + sizeof c.pa, fresh.pa);
    std::copy(c.cl, c.cl + sizeof c.cl, fresh.cl);
    std::copy(c.tl, c.tl + sizeof c.tl, fresh.tl);
    c = fresh;
}

bool LangGuard::paren_glued(const Ctx& c, int32_t t) const {
    const uint32_t f = m_.flags[(size_t) t];
    if (f & LangMask::kGlued) return true;   // "도同" in one token
    if (c.pend_n > 0 || c.prev != 2) return false;
    return (f & LangMask::kLeadHan) || lead_kana(m_.text[(size_t) t]);
}

bool LangGuard::code_glued(const Ctx& c, int32_t t) const {
    if (broken(c, t)) return true;
    if (hyphen_ >= 2 && glued(c, t, true)) return true;   // (qc_lang_hyphen=2) "마감에서-found" in a comment or a string
    if (paren_ && c.depth > 0) return paren_glue_ && paren_glued(c, t);   // (qc_lang_paren_glue) a call's string: "test(\"…순위가后经에도\")"
    if (paren_ && !(m_.outside[(size_t) t] & 3)) return false;   // no Han or kana outside one
    const uint32_t f = m_.flags[(size_t) t];
    if (f & LangMask::kGlued) return true;   // "용자名" in one token
    if (c.pend_n > 0 || c.prev != 2) return false;
    return (f & LangMask::kLeadHan) || lead_kana(m_.text[(size_t) t]);
}

int LangGuard::peek(const int32_t* out, int rows, int first) const {
    Ctx c = ctx_;
    open_row_ = tail_open_ = probe_row_ = -1;
    other_hit_ = glue_hit_ = mend_hit_ = probe_hit_ = false;
    word_row_ = soft_row_ = glue_row_ = loop_row_ = hex_row_ = -1;
    int opener = -1;   // the row whose pick left a gloss just opened
    int head = -1;     // the row whose pick started the Latin word the context is in
    for (int i = first; i < rows; ++i) {
        // the thinking: a line its last lines hold loop_lines_ - 1 times already
        if (loop_ > 0 && loop_think_ && loop_lines_ > 0 && !c.answer) {
            if (const uint32_t h = line_end(c, out[i]); h != 0 && std::count(c.lines, c.lines + c.lines_n, h) >= loop_lines_ - 1) {
                loop_new_ = true;
                loop_force_ = m_.think_close;
                loop_ban_n_ = 0;
                return loop_row_ = i;
            }
        }
        // a repetition (the thinking's too), or a token of one broken a moment ago
        if (loop_ > 0 && (!c.call || c.arg == 1) && !c.code && !(c.inline_code && (c.answer || !loop_think_)) && out[i] >= 0 &&
            (size_t) out[i] < m_.flags.size()) {
            const int p = cycle(c, out[i]);
            if (p > 0) {
                loop_new_ = true;
                // (inside a tool call's argument a redraw alone: an ended reply would leave the call unclosed)
                loop_force_ = !c.answer ? m_.think_close : loops_answer_ >= 2 && !c.call ? end_ : -1;
                // what the redraw leaves out: the repeated tokens that hold a letter or a digit, or all of them but spaces
                int32_t unit[kUnitThink];
                for (int k = 0; k < p; ++k) unit[k] = k == 0 ? out[i] : c.ring[(size_t) ((c.ring_at + kRing - k) % kRing)];
                bool content = false, solid = false;
                for (int k = 0; k < p; ++k) {
                    content = content || (m_.flags[(size_t) unit[k]] & LangMask::kContent) != 0;
                    solid = solid || !(m_.flags[(size_t) unit[k]] & (LangMask::kBlank | LangMask::kLeadNewline));
                }
                loop_ban_n_ = 0;
                for (int k = 0; k < p; ++k) {
                    const uint32_t f = m_.flags[(size_t) unit[k]];
                    const bool take = content ? (f & LangMask::kContent) != 0 : !solid || !(f & (LangMask::kBlank | LangMask::kLeadNewline));
                    if (take && loop_ban_n_ < kBan && std::find(loop_ban_, loop_ban_ + loop_ban_n_, unit[k]) == loop_ban_ + loop_ban_n_)
                        loop_ban_[loop_ban_n_++] = unit[k];
                }
                return loop_row_ = i;
            }
            if (c.ban_left > 0 && std::find(c.ban, c.ban + c.ban_n, out[i]) != c.ban + c.ban_n) {
                loop_new_ = false;
                loop_force_ = -1;
                loop_ban_n_ = c.ban_n;
                std::copy(c.ban, c.ban + c.ban_n, loop_ban_);
                return loop_row_ = i;
            }
        }
        if (hex_bad(c, out[i])) return hex_row_ = i;   // a word in the middle of a hex value (qc_hex_guard)
        if (penalized(c, out[i])) {
            const uint32_t f = out[i] >= 0 && (size_t) out[i] < m_.flags.size() ? m_.flags[(size_t) out[i]] : 0;
            other_hit_ = !(f & (LangMask::kHan | LangMask::kKana)) && ((f & LangMask::kOther) || completes(c, out[i]) == 4 || (other_ && viet(c, out[i])) || marked(c, out[i]));
            if (other_hit_) {   // inside a Latin word started in this window (" ti" + "ềm"): the word's start
                const bool inside = c.latin && !m_.text[(size_t) out[i]].empty() && m_.text[(size_t) out[i]].front() != ' ';
                if (inside && !fill_ && head >= first) return head;
                if (inside) word_row_ = i;
                return i;
            }
            if (!(f & (LangMask::kHan | LangMask::kKana)) && completes(c, out[i]) == 0) {
                // an English piece glued to Hangul, its start in this window ("때나" + "s" + "pecial"): from the start
                if ((glue_hit_ = glued(c, out[i]))) return glue_row_ = c.glue_n > 0 && !fill_ && head >= first ? head : i;
                if ((mend_hit_ = broken(c, out[i]))) return i;
            }
            if (!fill_ && c.gloss && c.gloss_empty && opener >= first) {
                open_row_ = opener;
                return opener;
            }
            return i;
        }
        // an English word started on a Korean line by the window's last pick, the one the draft did not have: picked
        // again, the likeliest token with nothing but the guard's own penalties
        if (repick_ && i == rows - 1 && !off(c) && c.arg != 2 && !c.code && !c.inline_code && c.line_hangul && out[i] >= 0 &&
            (size_t) out[i] < m_.flags.size() && (m_.flags[(size_t) out[i]] & LangMask::kWord) &&
            (m_.text[(size_t) out[i]].front() == ' ' ? m_.text[(size_t) out[i]].size() >= 3   // (two letters or more)
                                                     : !c.latin && c.prev != 2 && m_.text[(size_t) out[i]].size() >= 2)) {
            soft_row_ = i;
            soft_tok_ = out[i];
            return i;
        }
        const bool was = c.latin;
        step(c, out[i]);
        const uint32_t g = out[i] >= 0 && (size_t) out[i] < m_.flags.size() ? m_.flags[(size_t) out[i]] : 0;
        if (!(g & LangMask::kWord)) head = -1;
        else if (!was || m_.text[(size_t) out[i]].front() == ' ') head = i;   // (else the word goes on: its start stays)
        if (!(c.gloss && c.gloss_empty)) opener = -1;
        else if (out[i] >= 0 && (size_t) out[i] < m_.flags.size() && (m_.flags[(size_t) out[i]] & LangMask::kOpen))
            opener = i;   // spaces after it keep it
    }
    // the window ends on a gloss's parenthesis: its first pick is the next window's (tail_opener())
    if (strict_ && hold_ && !fill_ && opener == rows - 1 && opener >= first && !off(c) && c.unglossed_left == 0) tail_open_ = opener;
    if (probe_ != nullptr && opener == rows - 1 && opener >= first && !off(c)) probe_row_ = opener;   // (probe_row())
    return -1;
}

bool LangGuard::probe_take(int row, const float* h, int64_t n, float* score) {
    if (probe_ == nullptr || row < 0 || row != probe_row_ || h == nullptr || n != (int64_t) probe_->w.size()) return false;
    double s = (double) probe_->b;
    for (int64_t i = 0; i < n; ++i) s += (double) probe_->w[(size_t) i] * (double) h[i];
    if (score != nullptr) *score = (float) s;
    if (!(s > (double) probe_thr_)) return false;
    open_row_ = row;
    probe_hit_ = true;
    return true;
}

const std::vector<float>& LangGuard::bias_at(const int32_t* out, int first, int row, const std::vector<float>& user) {
    const bool hex = row >= 0 && row == hex_row_;
    if (!hex && row != loop_row_) return bias_lang(out, first, row, user);
    if (!hex && loop_force_ >= 0) return only(loop_force_);   // the thinking is closed, or the answer ended
    Ctx c = ctx_;
    for (int i = first; i < row; ++i) step(c, out[i]);
    if (hex)
        if (const int32_t j = hex_join(c, out[row]); j >= 0) return only(j);   // the letters the model meant, no space before them
    const bool lang = !off(c);
    loop_bias_.resize(m_.flags.size());
    for (size_t i = 0; i < loop_bias_.size(); ++i)
        loop_bias_[i] = (user.size() == loop_bias_.size() ? user[i] : 0.0f) + (lang && penalized(c, (int32_t) i) ? -delta_ : 0.0f);
    if (hex) {   // the value goes on or ends: no word
        for (size_t i = 0; i < loop_bias_.size(); ++i)
            if (hex_bad(c, (int32_t) i)) loop_bias_[i] = -1000.0f;
        return loop_bias_;
    }
    for (int k = 0; k < loop_ban_n_; ++k) loop_bias_[(size_t) loop_ban_[k]] = -1000.0f;
    return loop_bias_;
}

const std::vector<float>& LangGuard::bias_lang(const int32_t* out, int first, int row, const std::vector<float>& user) {
    Ctx c = ctx_;
    for (int i = first; i < row; ++i) step(c, out[i]);
    if (off(c)) return user;
    if (row == soft_row_) {   // the pick is the model's own again, without the sample
        soft_.resize(m_.flags.size());
        for (size_t i = 0; i < soft_.size(); ++i)   // (right after Hangul, no sign that ties English to it: "마_period")
            soft_[i] = penalized(c, (int32_t) i) || (c.prev == 2 && (m_.flags[i] & LangMask::kJoin)) ? -delta_ : 0.0f;
        if (user.size() != soft_.size()) return soft_;
        joined_.resize(soft_.size());
        for (size_t i = 0; i < soft_.size(); ++i) joined_[i] = user[i] + soft_[i];
        return joined_;
    }
    // what penalized() reads of the context (a character left unfinished: its bytes too, so no cache)
    fresh_.clear();
    const uint32_t key = (uint32_t) c.gloss | (uint32_t) c.line_hangul << 1 | (uint32_t) (c.pend_n > 0) << 2 |
                         (uint32_t) c.prev << 3 | (uint32_t) c.free << 5 |
                         (uint32_t) (glue_ > 0 && !c.code && !c.inline_code) << 6 | (uint32_t) c.arg << 7 |
                         (uint32_t) c.hy << 9 | (uint32_t) (c.depth > 0) << 10 |
                         (latin_mark_ ? (uint32_t) c.ko_sp << 11 | (uint32_t) c.latin << 12 | (uint32_t) c.lat_ko << 13 | (uint32_t) c.roman << 14 : 0u);
    // (inside a Latin word the penalty reads the word's letters: no cache either)
    // (in the place of an English piece glued to Hangul: Hangul, a space or a line break, no sign the English follows)
    const bool glue_at = row == glue_row_;
    std::vector<float>& v = c.pend_n > 0 || (strict_ && c.gloss_empty) || row == word_row_ || c.glue_n > 0 || glue_at ? fresh_ : vecs_[key];
    const bool pend = utf8_ && c.pend_n > 0;   // a character left unfinished: the redraw finishes it
    if (v.size() != m_.flags.size()) {
        v.resize(m_.flags.size());
        for (size_t i = 0; i < v.size(); ++i) {   // strict: the place is filled with Korean, not another script
            const uint32_t f = m_.flags[i];
            // (inside a Latin word that is out already, ASCII letters may finish it: "Nguy" + "en")
            const bool out = pend ? joins(c, (int32_t) i) != 1
                                  : strict_ && (!(f & LangMask::kSafe) || ((f & LangMask::kLatin) && row != word_row_) ||
                                                (glue_at && !(f & (LangMask::kLeadHangul | LangMask::kBlank | LangMask::kLeadNewline))) ||
                                                (c.free && !(f & (LangMask::kLeadHangul | LangMask::kLeadNewline))));
            v[i] = penalized(c, (int32_t) i) || out ? -delta_ : 0.0f;
        }
    }
    const std::vector<float>* use = &v;
    if (row == open_row_) {   // the gloss's parenthesis drawn again: the parentheses penalized too, and the word's own start
        const std::string_view word(c.word, c.word_n);
        open_.resize(v.size());
        for (size_t i = 0; i < v.size(); ++i) {
            std::string_view t = m_.text[i];
            // ("원효" + "원효", "법사" + "법": glued, or after a space the whole word of two syllables or more)
            const bool glued_on = !t.empty() && t.front() != ' ';
            while (!t.empty() && t.front() == ' ') t.remove_prefix(1);
            const bool again = (hold_ || probe_hit_) && !word.empty() && !t.empty() && (m_.flags[i] & LangMask::kLeadHangul) &&
                               (glued_on ? (t.size() <= word.size() ? word.compare(0, t.size(), t) == 0 : t.compare(0, word.size(), word) == 0)
                                         : word.size() >= 6 && t.size() >= word.size() && t.compare(0, word.size(), word) == 0);
            // (by qc_lang_open_pen, or the probe's qc_lang_probe_pen: under the strict penalty the model keeps a
            // parenthesis it wants by more, and its gloss is filled)
            open_[i] = again ? -delta_ : (m_.flags[i] & LangMask::kOpen) ? std::min(v[i], probe_hit_ ? -probe_pen_ : -open_pen_) : v[i];
        }
        use = &open_;
    } else if (strict_ && c.gloss && c.gloss_empty && c.gloss_word_n > 0) {
        // a gloss opened in an earlier window: not the word again, not empty, and in Korean (qc_lang_gloss_ko)
        const std::string_view word(c.gloss_word, c.gloss_word_n);
        open_.resize(v.size());
        for (size_t i = 0; i < v.size(); ++i) {
            const uint32_t f = m_.flags[i];
            std::string_view t = m_.text[i];
            while (!t.empty() && t.front() == ' ') t.remove_prefix(1);
            const bool again = !t.empty() && (t.size() <= word.size() ? word.compare(0, t.size(), t) == 0
                                                                       : t.compare(0, word.size(), word) == 0);
            const bool spaced = fill_ && !m_.text[i].empty() && (m_.text[i].front() == ' ' || m_.text[i].front() == '\t');
            const uint32_t lead = gloss_ko_ ? (uint32_t) LangMask::kLeadHangul : (uint32_t) (LangMask::kLeadHangul | LangMask::kLeadLatin);
            open_[i] = penalized(c, (int32_t) i) || again || spaced || !(f & lead) ||
                               !(f & LangMask::kSafe) || (f & (LangMask::kClose | LangMask::kForeign))
                           ? -delta_
                           : 0.0f;
        }
        use = &open_;
    } else if (strict_ && c.prev_ns == 2 && !c.gloss && !paren_) {   // right after Hangul: no gloss opened in Han's place
        open_.resize(v.size());
        for (size_t i = 0; i < v.size(); ++i) open_[i] = (m_.flags[i] & LangMask::kOpen) ? -delta_ : v[i];
        use = &open_;
    }
    if (user.size() != use->size()) return *use;
    joined_.resize(use->size());
    for (size_t i = 0; i < use->size(); ++i) joined_[i] = user[i] + (*use)[i];
    return joined_;
}

void LangGuard::advance(const int32_t* out, int first, int rows) {
    for (int i = first; i < rows; ++i) step(ctx_, out[i]);
}

void LangGuard::advance(int32_t token) { step(ctx_, token); }

bool LangGuard::take_redraw(int32_t token) {
    if (hex_row_ >= 0) {   // (not a refusal of the language: no strike, nothing freed)
        hex_row_ = -1;
        ++redraws;
        ++hexes;
        step(ctx_, token);
        return false;
    }
    if (loop_row_ >= 0) {   // (not a refusal of the language: no strike, nothing freed)
        const bool ended = loop_force_ >= 0;
        loop_row_ = -1;
        ++redraws;
        if (loop_new_) {
            ++loops;
            if (ended) ++loop_ends;
            else if (ctx_.answer) ++loops_answer_;
        }
        step(ctx_, token);
        if (!ended && loop_new_) {   // the repeated tokens stay out for a while, or the repetition starts again at once
            ctx_.ban_n = (uint8_t) loop_ban_n_;
            std::copy(loop_ban_, loop_ban_ + loop_ban_n_, ctx_.ban);
            ctx_.ban_left = 48;
        }
        return false;
    }
    if (soft_row_ >= 0) {   // (not a refusal: no strike, nothing freed)
        soft_row_ = -1;
        ++redraws;
        ++repicked;
        if (token != soft_tok_) ++reworded;
        step(ctx_, token);
        return false;
    }
    if (open_row_ >= 0 && token >= 0 && (size_t) token < m_.flags.size() && (m_.flags[(size_t) token] & LangMask::kOpen) &&
        !penalized(ctx_, token)) {
        // a gloss's parenthesis kept through its penalty (qc_lang_open_pen, qc_lang_probe_pen): the gloss stays open
        // and its first pick is filled (no strike, nothing left out)
        ++reopened;
        probe_hit_ = false;
        open_row_ = -1;
        ++redraws;
        step(ctx_, token);
        return false;
    }
    const bool p = penalized(ctx_, token);
    ++redraws;
    if (ctx_.call) ++in_args;
    if (probe_hit_) ++probed;
    probe_hit_ = false;
    if (other_hit_) ++other;
    if (glue_hit_) ++glued_n;
    if (mend_hit_) ++mended;
    const bool gloss = !other_hit_ && !glue_hit_ && !mend_hit_;
    other_hit_ = glue_hit_ = mend_hit_ = false;
    if (gloss && strict_ && ctx_.gloss && ctx_.gloss_empty && open_row_ < 0) ++filled;
    const bool left_out = open_row_ >= 0;
    if (left_out) ++unglossed;
    open_row_ = -1;
    if (p) ++kept;
    else ++ctx_.strikes;
    step(ctx_, token);
    if (left_out) ctx_.unglossed_left = 16;   // the next parenthesis soon after is not held (tail_opener())
    if (ctx_.strikes >= 3 && !ctx_.free) {
        ctx_.free = true;
        ++released;
    }
    return p;
}

int32_t LangGuard::best(const std::vector<float>& logits, const std::vector<float>& bias) {
    const bool b = bias.size() == logits.size();
    int32_t id = -1;
    float top = -INFINITY;
    for (size_t i = 0; i < logits.size(); ++i) {
        const float v = logits[i] + (b ? bias[i] : 0.0f);
        if (v > top) { top = v; id = (int32_t) i; }
    }
    return id;
}

const std::vector<float>& LangGuard::only(int32_t token) {
    if (only_.size() != m_.flags.size()) { only_.assign(m_.flags.size(), -INFINITY); only_id_ = -1; }
    if (only_id_ >= 0) only_[(size_t) only_id_] = -INFINITY;
    if (token >= 0 && (size_t) token < only_.size()) only_[(size_t) token] = 0.0f;
    only_id_ = token;
    return only_;
}

}  // namespace basalt::program::serve
