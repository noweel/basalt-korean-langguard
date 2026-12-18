// The Korean answer's language guard.
//
// Qwen4-35B-A3B writes Chinese words and Japanese kana into Korean answers (25 of 30 Korean answers with thinking off,
// 29 of 30 with it on, on a 30-question Korean set). The guard looks at the answer only (after the thinking
// block), and not inside a tool call (nor, lenient, in code: a fenced block or inline). There a pick is penalized
// by `delta`:
//   strict (a request that does not ask for Chinese, Japanese or Hanja; the server decides):
//     - any kana and any Han, a gloss's too: the answer is Korean alone;
//     - Vietnamese letters (ơ ư đ ă ĩ ũ, U+1EA0..1EF9), a lower-case word that is a Vietnamese syllable in letters French
//       or pinyin shares ("tránh", "riêng"; not "Chūnjié", "côté", "báo"), and letters of other scripts (Cyrillic, Thai, Devanagari,
//       Arabic...; not Greek, which formulas and units use), unless the request is about them (`lang_other=1`, the
//       server decides): the model writes a Vietnamese or Russian word in a Korean sentence on its own ("독립 quốc gia",
//       "контек스트"; 10 of 85 answers with the guard off). Where such a letter comes inside a Latin word whose start
//       is in the same window (" ti" + "ềm"), that start is drawn again; a start sent already goes on in ASCII or Hangul;
//     - outside code, ASCII letters written right after Hangul with nothing between, once the run has two letters
//       and two of them lower-case ("붓otle를", "때나special한", "통로를Opened", "자sy"; 32 of 85 answers with thinking
//       off, 38 with it on): the model changes to English in the middle of a word. A unit or an abbreviation is left
//       alone ("수km", "비ASCII", "중앙TV"), and so is English after a space or before Hangul ("API를"). The run's start is
//       drawn again when it is in the same window, as Hangul, a space or a line break; else the run ends where it
//       is. (A sign there ties the English back on, "고_extend", "의.ease", and "구조를/bind" then repeated to the
//       end of the answer.) (A redraw that could
//       also take an English word after a space kept one term, "보장하는 mutex", and wrote junk in three other
//       answers of 85, "쫓는 의 meaning": the model wants Korean there, the English was the sample's.);
//     - a pick that leaves a character broken: a token that does not go on with the bytes an earlier token left
//       unfinished, or one that starts with a continuation byte nothing waits for ("토사구�", "선�합니다"; 5 of 85
//       answers, the guard on or off). The redraw of a pick after unfinished bytes takes only tokens that finish them
//       as a safe character, so a character the guard refuses in byte pieces becomes Hangul, not "�";
//   lenient (a request that asks for them):
//     - kana on a line with Hangul (kana on a line without it is a Japanese line, left alone);
//     - outside a gloss, two or more Han in a row (in one token: hive's 53,479), or Han right after Han or Hangul;
//       inside a gloss, Han glued to Hangul;
// where a gloss is a parenthesis opened after Hangul that holds Han, spaces, commas and middle dots alone (개항(開港),
// 소멸시효 (消滅時效), 기소불욕(己所不欲, 勿施於人)): any other character in it ends the gloss there. Markdown emphasis
// and quotes between the word and the parenthesis do not count ("**리**(理)", "'역지사지'(易地思之)").
//
// The first penalized pick of a window is drawn again, the way the grammar guard draws a refused pick again, and the
// window ends there (or goes on when the new pick is the next draft). The new pick is the likeliest token once the
// penalty for its context is added to the logits (with a grammar, under the grammar's mask too), not a sampled one: a
// sample reaches into the tail the penalty uncovers when the model puts its weight on Han, and writes junk ("¿", "Pal")
// that it then repeats. A token that holds the first bytes of a character counts as that character when the bytes
// say it is Han or kana: a rare character the vocabulary spells in byte pieces (卞, 蔭, 畵) is Han too, or the model
// writes Han through the pieces once the whole tokens are penalized; and a token that finishes a character an earlier
// token started counts as that character (a lone 0xF0 piece is an emoji as often as a rare Han, 𤎼, so the piece that
// finishes it decides).
// In the strict mode the redraw also leaves out tokens with letters of other scripts (Latin,
// Cyrillic...), so the place the model wanted Han for is filled with Korean (most often the Hangul reading) and not
// with "(敍/sequence詩)" or "(  и·敬·清·静 )"; text the model writes in English on its own is not touched. A pick the
// model keeps through the redraw (it wants it by more than `delta`) frees the text up
// to the next Hangul character or line; so do three redraws in a row without one: mixed text rather than a stuck reply.
// When the penalized pick is the first of a gloss and the pick that opened its parenthesis is in the same window, that
// pick is drawn again instead, with the parentheses penalized too: the answer leaves the gloss out rather than repeat
// the word in Hangul ("소멸시효(소멸시효)"). When that pick is in an earlier window (sent already), the first pick
// of the gloss is drawn from the tokens that start with a Hangul or Latin letter, not the word's own start: the gloss
// becomes a few Korean words, not the word again nor junk (".rpc", ","); not English either, which came out as a
// reading in Latin letters or a wrong word as often as a translation ("폐(pye)", "선(leitung)", "이황 (Yulgo)";
// --exp qc_lang_gloss_ko=0 takes a Latin letter too). Any other strict redraw
// right after Hangul penalizes an opening parenthesis too ("(仁" does not become "()"), and strict penalizes an empty
// gloss (a parenthesis closed with nothing in it) and a gloss that starts the word again ("기(기)"), both of which the
// model otherwise copies through the rest of the answer once one is there.
// Strict never frees Han or kana (its penalty, 100, is a ban that still leaves a grammar a token). Its redraw takes
// only "safe" tokens (Hangul, ASCII, punctuation, common symbols, emoji: no modifier letters, combining marks or byte
// pieces, which it otherwise wrote where the model wanted a classical quote in Han: "ʺ ʺ ʺ", " ̄ ̄ ̄"); three redraws
// in a row without Hangul between them narrow it to tokens that start with Hangul or a line break, so the quote goes
// on in its Hangul reading and the stretch ends ("within within within", "UTILUTIL" when they freed other scripts).
//
// --exp qc_lang_delta=N (default 5) and qc_lang_strict_delta=N (default 100) set the penalties, 0 turns the guard off;
// a request's `lang=N` sets its own and `lang_strict=0|1` its mode (lenient when absent). --exp qc_lang_other=0 leaves
// the Vietnamese letters and the other scripts alone, qc_lang_glue=N sets the letters an English run after Hangul may
// not reach (default 2, 0 leaves them alone) and qc_lang_utf8=0 leaves broken characters alone.
//
// Strict also picks again, without penalizing it, the pick that starts an English word on a line with Hangul when it
// is the last pick of its window, the one the draft did not have: the likeliest token there, under the guard's own
// penalties alone. An English word the sample put where the model would write Korean ("이메일로 kabul할", "매우
// delicious한", "양왕 cheat") is a pick the draft misses, so it ends its window and the redraw costs no row; a term the
// model does want stays, being the likeliest. (Waiting for the "한" or "할" that follows such a word found its start
// in an earlier window in all but 5 of some 60 places.) Without drafts every pick is the last of its window, so every
// English word then starts with its likeliest token. --exp qc_lang_repick=0 leaves them alone.
// --exp qc_lang_latin=1 (off by default) also draws again a word of another language written in Latin letters with a
// mark ("수행도 doğru 방향으로", "사업 modèle에", "자기 chú의", "가장 güçlü."): a lower-case word that starts right after
// Hangul or the spaces after it and holds a marked letter of Latin-1 or Latin Extended-A/-B. Left alone: a name
// ("Zürich"), a romanization's own marks (the macron and caron of pinyin, Hepburn and Sanskrit: "mā", "nirvāṇa"), a
// pinyin syllable with its tone as an acute or a grave once the reply has written a macron or caron letter ("mā", "mǎ"
// before "불 bù + 4성", "문 wèn": 8 such picks in the answers about Chinese tones of 22,880 replayed replies; with no
// romanization so far "자기 chú의" and "구조물의 hài hòa" are words of another language), and a word in bold, quotes,
// a parenthesis or code, where a transcription is written. A request's `lang_latin=0|1` sets its own: the server sends
// 0 for a conversation about a language written in Latin letters ("프랑스어로 '매우 좋아요'는 très bien", "스페인어로
// 내일은 mañana"), where such words are the answer. (One model wrote Turkish,
// French and Vietnamese words this way, 4 of 170 Korean answers with the guard on; the English-word repick does not
// see them, their start being no ASCII word or the model's own likeliest pick.)
// In either mode, and in the thinking too, the guard breaks a repetition: a unit of 1 to 8 tokens written 12 times in
// a row, or one of 9 to 32 tokens (a line, a sentence) 6 times, outside code and tool calls. A unit that holds no letter
// or digit may repeat 8/3 as often (32 times: a table's lines and a ruler repeat too). The model falls into one on its own ("「 「 「" through the end of a thinking, in every run with the guard on or
// off) and after an odd token a redraw wrote ("간지,  간지,", "/bind/bind"), and nothing ended it but the reply's
// limit: 2 of 12 runs of the 85 Korean questions had an answer of one unit to its last token. The pick that would go
// on with the repetition is drawn again without the unit's tokens (those with a letter or a digit; all but spaces when
// none has), which then stay out for 48 picks. A repetition in the thinking closes the thinking instead, and the third
// one of an answer ends the reply. --exp qc_lang_loop=N sets the times (default 12, 0 leaves repetitions alone).
// In the thinking a line that holds `inline code` counts as well, and a unit may be as long as 96 tokens (two or three
// lines), written 4 times: at a temperature under 1.0 the thinking of a long request fell into one line with backticks
// ("PG 16: `pg_settings` `source`? older." 642 times, 3 of 62 long requests at 0.5, 0.3 and 0.2, none of 30 at 1.0) or
// two such lines in turn, and only the thinking's limit of 12,000 tokens ended it. An answer keeps inline code out of
// the count, as before (a list of values in backticks repeats). --exp qc_lang_loop_think=0 restores the answer's rule.
// A gloss whose parenthesis ends a window is filled, since the parenthesis is sent by then, and what fills it is poor
// as often as not: the reading of the one character the model meant ("인위(위)", "있고(고)"), a particle ("명(를)은"), a
// wrong word ("기(물음)"); of 1,200 glosses in some 200 requests 710 were filled and 490 left out.
// --exp qc_lang_gloss_hold=1 (off by default) holds a parenthesis opened after Hangul by a window's last pick
// (tail_opener(), hold()): the window ends one pick sooner, and the next one runs that pick again with the parenthesis
// as its one draft, so the gloss's first pick is in the window with it and a gloss in Han is left out whole. Once a
// place, and not on a window's first row (a window keeps a row). The model wants the gloss it was not given and starts
// the word again to write it ("원효원효법사법사법사...", an answer of 169 characters ended by the repetition's third
// break), so with the switch the pick drawn in a left-out parenthesis's place does not start the word again, and for 16
// picks after a gloss was left out no parenthesis is held (the second try is filled).
// It is off because the Korean 85 with thinking on were no better for it: the particles alone in a parenthesis went
// from 25 places to 10 and the one- and two-syllable fills from 405 to 350, but a reading glued to its word took their
// place ("이리(리)" 13 times in one answer), and two answers ran to the output limit that had ended before The fill is what lets the model go on.
// The thinking also goes round a list of lines too long for a unit (some twenty lines of "PG16 also: ...? no.", each
// round a little different): a line of 8 tokens or more that the thinking's last 256 lines hold 4 times already closes
// the thinking when it is written a fifth time. In 607 thinkings of the Korean 85 and the long requests a line came
// back 3 times at most in all but 9, and those 9 were the repetitions (--exp qc_lang_loop_lines=N, 0: off).
// QC_LANG_PROBE=FILE (off without it) judges a strict answer's parenthesis opened after Hangul by a window's last pick,
// the one whose gloss the next window would have to fill: a linear probe on that row's head input ("QCLP", int32 n,
// n float32 weights, a float32 bias, trained offline on the head inputs of such rows) says whether the gloss's first pick would be Han, and when its score is over
// --exp qc_lang_probe_thr=X (default 0) the parenthesis is drawn again as one of a gloss left out, the parentheses
// penalized by --exp qc_lang_probe_pen=N (default: the strict penalty) and the word's own start left out as with
// qc_lang_gloss_hold. Unlike a held parenthesis it costs no row, judges a window's first row too, and reads nothing
// but the row the model already computed; it is a guess (AUC 0.91 on the 2,161 such parentheses of three runs the
// probe did not see, 711 of them filled), so the threshold sets how many glosses that would have been fine are lost.
// --exp qc_lang_open_pen=N (default: the strict penalty) is the same penalty for a parenthesis left out because its
// gloss's first pick is in the window. Under either a parenthesis the model wants by more than N over every other token
// is drawn again as a parenthesis and its gloss filled: where the parenthesis has all the weight, what is left to
// draw from is noise ("허준" + "려?", "원효" + "원효" + "법사법사법사", a digit), and the model then repeats it.
// --exp qc_lang_paren=1 (off by default) changes what strict asks for: the text inside a parenthesis is the writer's and
// is left as it is, Han, kana or another script ("원효(元曉)", "도쿄(東京, とうきょう)", "(중국어: 春节)"), so no gloss is
// left out or filled. Outside one everything is as before, and a token is judged by the characters it holds outside
// ("(元" opens one and is left alone, ")中" is not). A parenthesis ends at its closing one, at a line break, or
// --exp qc_lang_paren_len=N characters after it opened (default 80: an unclosed one does not free the rest of the
// answer). A character left broken is still mended there, and repetitions are still broken. A strict redraw right
// after Hangul may then open a parenthesis: the Han the model wanted there can go into one.
// --exp qc_lang_args=1 (off by default; a request's `lang_args=0|1` sets its own) carries strict into a tool call: the
// values of the arguments that write text (QC_LANG_ARGS="tool.arg,...", default write.content, replace.text,
// insert.text, replace_match.replacement: the pi tools) are judged as the answer is, a repetition too (drawn again,
// never by ending the reply: the call would be left unclosed). Other arguments are left as they are: one that must
// copy the file's text (replace_match.match), a path, a command. The call's markup says where a value is:
// "<function=NAME>\n", "<parameter=NAME>\n", "\n</parameter>". A file whose path (an earlier argument named path)
// does not end in .md .markdown .html .htm .txt .rst .adoc .tex is code: there only Han or kana right after Hangul is
// penalized ("사용자名") and repetitions are left alone, so a line that holds a Chinese string or a Japanese comment can
// be written again. A value written before its call's path is judged as a document's: the model wrote a file's
// content first in 1 of 7 writes of an A/B, right after the guard had kept Han out of the file the first time.
// Lenient leaves tool calls alone. In a coding agent's session that wrote a Korean document the model wrote "생명体和에" and "지리political" into
// the file, and its fixes "星座" for "星座" until the turn's limit; in the A/B one write.content ran to 974,645
// characters of "wore했고 → " over 403 s with nothing to end it.
// --exp qc_hex_guard=1 (off by default) keeps a hex value whole in code, in either mode and in the thinking too. The models
// break a colour off in the middle, with a space inside it ("0xAAAA A2", "0xfffa d5", "0xc4bda d);") or a word ("0xffa
// martial", "0x94flood"), which breaks the program: 2 of 3,041 colours of one model and 4 of 5,612 of another, 3 of 12
// voxel pages. It is the weights', not the engine's: transformers' own implementation gives the same rates on them
// on them. All the places known came after a letter: the tokenizer merges a
// run of letters, so a hex letter hardly ever starts a token after one, and the model writes the letter it wants as the
// token with a space. After "0x" and digits that end in a letter a pick is drawn again
//   - after 1 to 5 digits, when it is a space and hex letters alone (" d", " A"): as the same letters without the space,
//     the value the model was writing, when there is such a token and the value keeps to 6 digits (or makes 8);
//   - after 3 or 5 digits (no length a value has), when it starts with a space and an ASCII letter, its word none of the
//     operators and keywords that may follow a value ("0xfff else", "0x3ff as"), or goes on with letters that are neither
//     hex digits nor a literal's suffix ("0x3ffu", "0xfffn", "0x10fUL"): as the likeliest token that does neither;
//   - after 1 to 5 digits of any end, where the value follows one of [ , ( = : { | & + - ? (an "=" with no space beside
//     it alone where the block names a language or the file has a name) outside a string: a space and a word as above, or another script's letter. Rarer: 1 of 33,956 colours at the
//     served sampling ("[0xA166 Explode, 0x7A4A2A"), more at temperature 1 ("0xD Tijd", "0xa creek", "0x21 queryString").
//     Not in a shell's text, where such a word is the next argument ("dd bs=0x1000 count=4"): a command's argument, a
//     .sh, .ps1, .bat, .log or .csv file, a ```bash or ```text block.
// Code is a fenced block, and a tool call's argument unless its path (an argument before it) is a text's (.md .markdown
// .txt .rst .adoc .tex). A comment is left alone: there a word follows such a value ("// 0x03c Ldr"). In 1.3 GB of
// source files 113,771 values of 1 to 5 digits ended in a letter, and outside comments a space and hex letters alone
// followed none of them; of the 18,772 of 3 or 5 digits a space and a word followed 9, all "else" or "or", and letters
// other than a suffix 4. The guard run over 7,811 files with 396,024 values of 1 to 5 digits, as a file being written
// and as a block, drew 3 again, each in a docstring or a page's text ("0x0000 - 0xFFFF excluding"). --exp qc_hex_guard=2 judges all text, comments aside (a completion's context does not say where
// code starts; nor does that of a reply continued from more than 64 tokens).
#pragma once

#include "basalt/program/grammar/guard.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace basalt::program::serve {

struct LangMask {
    enum : uint32_t { kKana = 1, kRun = 2, kLeadHan = 4, kHan = 8, kGlued = 16, kForeign = 32, kOpen = 64, kLatin = 128,
                      kClose = 256, kBlank = 512, kLeadHangul = 1024, kLeadLatin = 2048, kLeadClose = 4096,
                      kEmptyPair = 8192, kSafe = 16384, kLeadNewline = 32768, kOther = 65536, kWord = 131072,
                      kAccent = 262144, kViet = 524288, kPiece = 1048576, kJoin = 2097152, kContent = 4194304,
                      kMark = 8388608, kLeadLower = 16777216 };
    std::vector<uint32_t> flags;      ///< per token id: kKana, kRun (2+ Han in a row), kLeadHan, kHan (any), kGlued
                                     ///< (Hangul then Han), kForeign (a letter of a script other than Latin: Cyrillic,
                                     ///< Greek...), kLatin (a Latin letter), kOpen / kClose (a parenthesis), kBlank
                                     ///< (spaces alone), kLeadHangul / kLeadLatin / kLeadClose (its first character
                                     ///< other than a space), kEmptyPair (an empty pair of parentheses), kSafe (whole
                                     ///< characters of Hangul, ASCII, punctuation, common symbols and emoji alone),
                                     ///< kLeadNewline (a line break first), kOther (a Vietnamese letter or one of
                                     ///< another script, not Greek), kWord (ASCII letters alone, a space before or not),
                                     ///< kAccent (Latin with one of àáâãêìíòóôõùúý), kViet (a Vietnamese syllable),
                                     ///< kPiece (its first byte goes on with a character an earlier token started),
                                     ///< kJoin (it starts with one of _ / \ @ # ~ ^, or a period and a letter),
                                     ///< kContent (a letter of any script or a digit), kMark (its first word holds a
                                     ///< Latin letter with a mark no romanization writes) and kLeadLower (that word
                                     ///< starts with a lower-case letter): qc_lang_latin
    std::vector<std::string> text;   ///< per token id: its bytes (the context walks them)
    std::vector<uint8_t> outside;    ///< per token id: the scripts of its characters outside parentheses (1 Han, 2 kana,
                                     ///< 4 another script's letter) when it starts outside one; << 4: when inside one
    std::map<std::string, int32_t> hex_letters;   ///< the tokens of 1 to 6 hex letters alone, by their text (qc_hex_guard)
    int32_t think_open = -1, think_close = -1, call_open = -1, call_close = -1;
    size_t run_tokens = 0, kana_tokens = 0, han_tokens = 0;
};

/// The shared mask for this vocabulary, built on first use; nullptr without one.
const LangMask* lang_mask(const basalt::program::grammar::PackVocab& pv);
/// The server's penalties: --exp qc_lang_delta (lenient, default 5) and qc_lang_strict_delta (default 100); 0 is off.
float lang_delta_default(bool strict);

struct LangProbe;   // QC_LANG_PROBE: the linear probe on a row's head input (lang_guard.cpp)

class LangGuard {
public:
    /// `ids`: the prompt (and any reply already written): the last thinking tag in it says where the picks start.
    /// `other_ok`: the request is about Vietnamese or another script: those letters are left alone.
    /// `args`: the request's lang_args (1 a tool call's text arguments are judged too, 0 not, -1 --exp qc_lang_args).
    /// `latin`: the request's lang_latin (0: a conversation about a language in Latin letters keeps its marked words,
    /// 1 they are drawn again, -1 --exp qc_lang_latin).
    LangGuard(const LangMask& m, float delta, bool strict, const int64_t* ids, size_t n, bool other_ok = false, int args = -1,
              int latin = -1);
    /// The first row in [first, rows) whose pick is penalized, or -1; or the row before it, when that row opened the
    /// gloss the penalized pick starts (bias_at() then penalizes the parenthesis too). The context does not move.
    /// With --exp qc_lang_gloss_fill=1 the opener is never that row: the gloss is always filled (bias_at's gloss start),
    /// so what is written does not depend on where the windows end.
    int peek(const int32_t* out, int rows, int first) const;
    /// The bias to draw row `row` again with: `user` (empty, or one float per id) plus the penalty for the context
    /// after the picks [first, row); `user` itself where nothing is penalized.
    const std::vector<float>& bias_at(const int32_t* out, int first, int row, const std::vector<float>& user);
    /// Moves the context over the kept picks [first, rows), or over one pick.
    void advance(const int32_t* out, int first, int rows);
    void advance(int32_t token);
    /// Moves the context over the pick a redraw of this guard's settled on; true if it is a penalized token (kept).
    bool take_redraw(int32_t token);
    /// The likeliest token under `bias` (empty, or one float per id) given the row's `logits`.
    static int32_t best(const std::vector<float>& logits, const std::vector<float>& bias);
    /// A bias that leaves `token` alone allowed: the session draws exactly it (and records the row's pick).
    const std::vector<float>& only(int32_t token);
    /// The token that ends the reply: the third repetition of an answer is ended with it (-1: never ended).
    void set_end(int32_t token) { end_ = token; }
    bool strict() const { return strict_; }
    /// After a peek() that found no row: the row whose pick, the last one scanned, opened a gloss that holds nothing
    /// yet (-1: none, or not strict, or held at this place already). `pos` is the first scanned row's position.
    int tail_opener(int64_t pos, int first) const {
        return tail_open_ >= 0 && pos + (tail_open_ - first) != hold_pos_ ? tail_open_ : -1;
    }
    /// The pick `token` of the row at `pos` is held: not sent, and the next window's one draft (take_hold()).
    void hold(int32_t token, int64_t pos) { hold_tok_ = token; hold_pos_ = pos; ++held; }
    int32_t take_hold() { const int32_t t = hold_tok_; hold_tok_ = -1; return t; }
    bool holding() const { return hold_tok_ >= 0; }
    /// After a peek() that found no row, with a probe loaded (QC_LANG_PROBE): the row whose pick, the last one scanned,
    /// opened a gloss that holds nothing yet (-1: none, or not strict).
    int probe_row() const { return probe_row_; }
    /// The probe's verdict on that row's head input (`n` floats; `score`: w.h + b). True: the gloss's first pick would
    /// be Han, and the row is now peek()'s opener (bias_at() penalizes the parentheses, take_redraw() counts it).
    bool probe_take(int row, const float* h, int64_t n, float* score = nullptr);
    int64_t redraws = 0;   ///< picks drawn again
    int64_t kept = 0;      ///< of those, drawn again as a penalized token
    int64_t released = 0;  ///< times three redraws in a row freed the text
    int64_t unglossed = 0; ///< glosses left out: the parenthesis drawn again
    int64_t filled = 0;    ///< glosses whose first pick was drawn again (a gloss kept and filled)
    int64_t held = 0;      ///< parentheses a window ended with, held for the next window to judge with their first pick
    int64_t probed = 0;    ///< of the glosses left out, those the probe judged (a window's last pick)
    int64_t reopened = 0;  ///< parentheses drawn again as a parenthesis (qc_lang_open_pen, qc_lang_probe_pen): not left out
    int64_t other = 0;     ///< picks with a Vietnamese letter or another script's drawn again (or the word they were in)
    int64_t glued_n = 0;   ///< English pieces glued to Hangul drawn again (or their start)
    int64_t mended = 0;    ///< picks that left a character broken drawn again
    int64_t loops = 0;     ///< repetitions broken
    int64_t loop_ends = 0; ///< of those, by closing the thinking or ending the answer
    int64_t repicked = 0;  ///< English words the draft did not have whose start was picked again
    int64_t reworded = 0;  ///< of those, the ones whose start changed
    int64_t hexes = 0;     ///< spaces and words drawn again in the middle of a hex value (qc_hex_guard)
    int64_t in_args = 0;   ///< picks drawn again inside a tool call's text argument (qc_lang_args)
    bool gloss_fill() const { return fill_; }
    // (qc_trace.hpp): what the context holds now, whether it penalizes `t`, and what row `row` was to the
    // last peek() (the opener of a gloss, a repetition's, an English word's start picked again, a glued piece's, a Latin
    // word's inside; the penalized pick another script's, a glued piece, a broken character; the opener the probe's)
    uint32_t ctx_bits() const {
        const Ctx& c = ctx_;
        return (uint32_t) c.answer | (uint32_t) c.call << 1 | (uint32_t) c.code << 2 | (uint32_t) c.inline_code << 3 |
               (uint32_t) c.gloss << 4 | (uint32_t) c.gloss_empty << 5 | (uint32_t) c.prev << 6 | (uint32_t) c.prev_ns << 8 |
               (uint32_t) c.line_hangul << 10 | (uint32_t) c.free << 11 | (uint32_t) c.latin << 12 |
               (uint32_t) (c.glue_n > 0) << 13 | (uint32_t) (c.pend_n > 0) << 14 | (uint32_t) strict_ << 15 |
               (uint32_t) other_ << 16;
    }
    bool would_penalize(int32_t t) const { return penalized(ctx_, t); }
    uint32_t row_kind(int row) const {
        return (uint32_t) (row == open_row_) | (uint32_t) (row == loop_row_) << 1 | (uint32_t) (row == soft_row_) << 2 |
               (uint32_t) (row == glue_row_) << 3 | (uint32_t) (row == word_row_) << 4 | (uint32_t) other_hit_ << 5 |
               (uint32_t) glue_hit_ << 6 | (uint32_t) mend_hit_ << 7 | (uint32_t) probe_hit_ << 8 |
               (uint32_t) (row == hex_row_) << 9;
    }

private:
    // the picks held, a repeated unit's most tokens (in the thinking: kUnitThink), the tokens left out
    static constexpr int kRing = 384, kUnit = 32, kUnitThink = 96, kBan = 16;
    static constexpr int kLines = 256, kLineMin = 8;   // the thinking's lines held (their hashes), a counted line's fewest tokens
    struct Ctx {
        bool answer = true;
        bool call = false;          ///< inside a tool call
        bool code = false;          ///< inside a fenced code block
        bool inline_code = false;   ///< inside `inline code`
        uint8_t ticks = 0;          ///< backticks in a row so far
        bool fence_ok = false;      ///< the backticks started a line (a fence)
        bool line_blank = true;     ///< the line so far is spaces
        uint8_t prev = 0;           ///< the last character: 0 other, 1 Han, 2 Hangul
        uint8_t prev_ns = 0;        ///< the same for the last character other than a space
        bool latin = false;         ///< the last character is a Latin letter: a pick may go on inside its word
        bool ko_sp = false;         ///< the last characters are spaces written after Hangul (qc_lang_latin)
        bool lat_ko = false;        ///< the Latin word started lower-case right after Hangul or such spaces (qc_lang_latin)
        bool roman = false;         ///< the reply has written a romanization's macron or caron letter (qc_lang_latin)
        uint8_t lat_n = 0;          ///< that word's bytes so far (more than lat holds: 255)
        char lat[12] = {};
        uint8_t glue_n = 0;         ///< the ASCII letters so far of a run written right after Hangul (0: not in one)
        uint8_t glue_low = 0;       ///< of those, the lower-case ones
        bool hy = false;            ///< the last character is a hyphen written right after Hangul (qc_lang_hyphen)
        bool glue_hy = false;       ///< the run in glue_n started after such a hyphen
        bool gloss = false;         ///< inside a gloss, so far Han, spaces, commas and middle dots alone
        bool gloss_empty = false;   ///< the gloss holds nothing but spaces yet
        uint8_t depth = 0;          ///< the parentheses open on this line (qc_lang_paren; 3 at most)
        uint8_t paren_n = 0;        ///< the characters since the outermost opened
        uint8_t word_n = 0, gloss_word_n = 0;   ///< the last Hangul word's bytes, and the one a gloss opened after
        char word[24] = {}, gloss_word[24] = {};
        bool free = false;          ///< a penalized pick was kept, or three redraws: off until the next Hangul or line
        bool line_hangul = false;   ///< the line so far holds Hangul
        uint8_t strikes = 0;        ///< redraws since the last Hangul character or line
        uint8_t pend_n = 0;         ///< the bytes of a character a token left unfinished
        char pend[3] = {};
        uint16_t ring_n = 0, ring_at = 0;   ///< the picks held in `ring` and where the next goes
        uint8_t ban_n = 0, ban_left = 0;   ///< the tokens of a repetition broken a moment ago, and the picks they stay out for
        uint8_t unglossed_left = 0;        ///< picks left of the stretch after a gloss was left out: no parenthesis is held in it
        int32_t ban[kBan] = {};
        int32_t ring[kRing] = {};   ///< the last picks outside code and tool calls (the thinking's: inline code's too)
        uint32_t line_h = 2166136261u;   ///< the thinking's line so far: its tokens' hash, their count, a letter or digit seen
        uint16_t line_tok = 0;
        bool line_content = false;
        uint16_t lines_n = 0, lines_at = 0;   ///< the lines held in `lines` and where the next goes
        uint32_t lines[kLines] = {};   ///< the hashes of the thinking's last lines of kLineMin tokens or more
        // (qc_lang_args): where a tool call is, from its markup
        uint8_t arg = 0;            ///< inside a judged argument's value: 1 a document's (the answer's rules), 2 code's
        bool in_val = false;        ///< inside an argument's value (any)
        uint8_t path_kind = 0;      ///< the call's path so far: 0 none, 1 a document, 2 another file
        uint8_t fn_n = 0, pa_n = 0, cl_n = 0, tl_n = 0;
        char fn[24] = {}, pa[24] = {};   ///< the function's and the argument's names
        char cl[40] = {};           ///< the markup line so far (outside a value; past its size: not markup)
        char tl[32] = {};           ///< a value's last bytes (its end, a path's extension)
        // (qc_hex_guard): the hex value so far, and whether the text is a comment
        bool path_text = false;     ///< the call's path so far is a text's (.md, .txt...)
        uint8_t hx = 0;             ///< 0 none, 1 a "0" that may start one, 2 + its digits (11 at most)
        bool hx_letter = false;     ///< its last digit is a letter
        bool hx_word = false;       ///< the last character is a letter, a digit or "_": a "0" after it starts no value
        bool hx_cmt = false;        ///< in a comment that ends with the line
        uint8_t hx_blk = 0;         ///< in one that ends with "*/" (1) or "-->" (2)
        bool hx_blank = true;       ///< the line so far is spaces
        char hx_p1 = 0, hx_p2 = 0, hx_p3 = 0;   ///< the line's last three characters
        bool hx_sign = false;       ///< the value follows a sign a value follows in code
        char hx_ns = 0, hx_ns2 = 0; ///< the last two characters outside comments other than spaces and line breaks
        char hx_q = 0;              ///< the quote a string on this line is open with
        bool hx_esc = false;        ///< the string's last character is a backslash
        bool hx_shell = false;      ///< a shell's text or a log: the block's language, the file's name or the argument's
        bool hx_named = false;      ///< the block's language or the file's name is known, and no shell's
        bool path_shell = false;    ///< the call's path so far is a shell script's, a log's...
        bool path_seen = false;     ///< the call has a path so far
        uint8_t hx_info = 0, hx_lang_n = 0;   ///< 1 in the block's first line: its language is read, 2 the rest of that line
        char hx_lang[12] = {};
    };
    bool off(const Ctx& c) const {
        return !c.answer || (c.call && c.arg == 0) || (strict_ ? false : c.free || c.code || c.inline_code);
    }
    /// The tool call's markup character `ch`: true when it is a character of a judged argument's value.
    bool call_char(Ctx& c, uint32_t ch) const;
    /// A value's text starts or ends: the text context starts again (the markup's state stays).
    void value_reset(Ctx& c) const;
    /// A code file's argument: Han or kana right after Hangul (and a broken character).
    bool code_glued(const Ctx& c, int32_t t) const;
    /// (qc_lang_paren_glue) `t` puts Han or kana right after Hangul.
    bool paren_glued(const Ctx& c, int32_t t) const;
    /// qc_hex_guard: the value and comment state over the token's characters, whether the text is judged, and whether
    /// the token would break a value off with a word.
    void hex_step(Ctx& c, const std::string& tok) const;
    void hex_reset(Ctx& c) const;
    bool hex_on(const Ctx& c) const {
        return hex_ > 0 && !c.hx_cmt && c.hx_blk == 0 && (hex_ >= 2 || (c.call ? c.in_val && !c.path_text : c.code));
    }
    bool hex_bad(const Ctx& c, int32_t t) const;
    /// The token that goes on with the value where `t` is a space and its next letters: those letters alone (-1: none).
    int32_t hex_join(const Ctx& c, int32_t t) const;
    int hex_ = 0;         // qc_hex_guard: 0 off, 1 code, 2 all text
    mutable int hex_row_ = -1;   // peek(): the row whose pick breaks a hex value off
    bool args_ = false;   // qc_lang_args or the request's lang_args (strict alone)
    bool penalized(const Ctx& c, int32_t t) const;
    /// The token is, or finishes, a Vietnamese syllable in letters other languages use too.
    bool viet(const Ctx& c, int32_t t) const;
    /// (qc_lang_latin) `t` starts or goes on with a lower-case word of marked Latin letters written after Hangul.
    bool marked(const Ctx& c, int32_t t) const;
    /// The script the token gives the character the context left unfinished: 1 Han, 3 kana, 4 Vietnamese or another
    /// script's letter, 0 none of them.
    int completes(const Ctx& c, int32_t t) const;
    /// How the token's bytes go on from the character the context left unfinished: 0 they break it (or start with a
    /// continuation byte nothing waits for), 1 they fit and every character they finish is a safe one, 2 they fit.
    int joins(const Ctx& c, int32_t t) const;
    /// Strict: the token leaves a character broken.
    bool broken(const Ctx& c, int32_t t) const;
    /// Strict, outside code: the token starts or goes on with ASCII letters right after Hangul, and the run reaches
    /// `glue_` letters with two or more lower-case ones.
    bool glued(const Ctx& c, int32_t t, bool hyphen_only = false) const;
    /// The period (1 to 32 tokens) of the repetition the token would go on with, 0 if none: the last picks and the
    /// token are one unit `loop_` times over (a unit of 9 tokens or more: half as often; one of signs alone: 8/3 as often).
    int cycle(const Ctx& c, int32_t t) const;
    const std::vector<float>& bias_lang(const int32_t* out, int first, int row, const std::vector<float>& user);
    /// The token starts the word the gloss was opened after again (a Hangul gloss repeating it: "기(기)").
    bool repeats(const Ctx& c, int32_t t) const;
    void step(Ctx& c, int32_t t) const;
    const LangMask& m_;
    float delta_;
    bool strict_;
    Ctx ctx_;
    std::map<uint32_t, std::vector<float>> vecs_;   // the context's penalty, by the context fields it depends on
    std::vector<float> joined_, only_, open_, fresh_, soft_, loop_bias_;
    mutable int open_row_ = -1;   // peek(): the row whose pick opened a gloss the next pick would start with Han
    mutable int tail_open_ = -1;  // peek(): the last row scanned, when its pick opened a gloss (tail_opener())
    int32_t hold_tok_ = -1;       // the held parenthesis (hold()), until the next window takes it
    int64_t hold_pos_ = -1;       // ... and its row's position: a place is held once
    bool hold_ = false;           // qc_lang_gloss_hold
    const LangProbe* probe_ = nullptr;           // QC_LANG_PROBE (strict alone)
    float probe_thr_ = 0.0f, probe_pen_ = 0.0f; // qc_lang_probe_thr, qc_lang_probe_pen
    float open_pen_ = 0.0f;                     // qc_lang_open_pen
    bool paren_ = false;                        // qc_lang_paren: strict leaves the text inside a parenthesis as it is
    int paren_len_ = 80;                        // qc_lang_paren_len: ... for this many characters
    // (qc_lang_paren_glue): inside a parenthesis Han or kana written right after Hangul is penalized still
    // ("(… 값도同样是 …)"); a gloss is not touched, its parenthesis stands between ("개항(開港)")
    bool paren_glue_ = false;
    // (qc_lang_hyphen): an English run after Hangul and a hyphen counts as glued ("마감에서-found된");
    // 1 the answer and a document's argument, 2 a code file's argument too
    int hyphen_ = 0;
    bool latin_mark_ = false;   // strict: a lower-case word with a marked Latin letter after Hangul is drawn again (qc_lang_latin)
    // (qc_lang_bash): bash's command is judged as a code file's text (Han or kana glued to Hangul)
    bool bash_ = false;
    mutable int probe_row_ = -1;       // peek(): the last row scanned, when its pick opened a gloss (probe_row())
    mutable bool probe_hit_ = false;   // probe_take(): open_row_ is the probe's
    mutable bool other_hit_ = false;   // peek(): the penalized pick is a Vietnamese letter's or another script's
    mutable bool glue_hit_ = false;    // peek(): ... an English piece glued to Hangul
    mutable bool mend_hit_ = false;    // peek(): ... one that leaves a character broken
    mutable int loop_row_ = -1;        // peek(): the row that goes on with a repetition, or holds a token of one just broken
    mutable int32_t loop_force_ = -1;  // ... the token that row is given: the thinking's close or the reply's end (-1: a redraw)
    mutable bool loop_new_ = false;    // ... a repetition found (not a token still left out)
    mutable int32_t loop_ban_[kBan] = {};   // ... the tokens the redraw leaves out (the unit's first kBan)
    mutable int loop_ban_n_ = 0;
    mutable int glue_row_ = -1;        // peek(): the row drawn again for an English piece glued to Hangul
    mutable int soft_row_ = -1;        // peek(): the row that starts an English word the draft did not have: picked again
    mutable int32_t soft_tok_ = -1;    // ... and the pick it holds
    mutable int word_row_ = -1;        // peek(): that pick's row, inside a Latin word whose start was sent already
    bool other_ = false;   // strict: Vietnamese letters and the other scripts are penalized
    // (qc_lang_gloss_fill): never draw the gloss's parenthesis again; a gloss's first pick takes no token
    // that starts with a space or a tab ("( intentionally)")
    bool fill_ = false;
    int loop_ = 0;        // the times a unit of 1 to 8 tokens may not be repeated (0: any)
    bool loop_think_ = true;   // the thinking's repetitions: inline code counts, units of up to kUnitThink tokens
    int loop_lines_ = 5;       // the thinking: the times one line may not be written within kLines lines (0: any)
    /// The hash of the thinking's line that `t` ends (0: `t` ends no line that is counted).
    uint32_t line_end(const Ctx& c, int32_t t) const;
    int loops_answer_ = 0;   // the repetitions broken in the answer so far
    int32_t end_ = -1;       // the token that ends the reply
    int glue_ = 0;        // strict: the letters an ASCII run right after Hangul may not reach (0: any)
    bool gloss_ko_ = true;   // strict: a gloss whose parenthesis is out already is filled in Korean alone
    bool repick_ = false;    // strict: an English word the draft did not have is picked again as the likeliest token
    bool utf8_ = false;   // strict: a pick may not leave a character broken
    int32_t only_id_ = -1;
};

}  // namespace basalt::program::serve
