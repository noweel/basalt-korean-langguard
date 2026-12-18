// tests/program/lang_guard_test.cpp - the answer's language guard (src/program/serve/lang_guard.hpp)
// over a toy vocabulary: what it penalizes in an answer in either mode, what it leaves alone, and how it draws again.
#include "program/serve/lang_guard.hpp"

#include "basalt/core/diag.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using basalt::program::serve::LangGuard;
using basalt::program::serve::LangMask;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}
enum : int32_t { A, HAN, ZHONG, GUO, ZHONGGUO, NO, OPEN, CLOSE, NL, THINK, UNTHINK, KAIKOU, SPACE, KO_A, ZH_HALF1, ZH_HALF2,
                 CALL, UNCALL, FENCE, TICK, HAN_ZHONG, F0, EXTB_REST, EMOJI_REST, STARS, MOD, KO_B, VI, TI, EM, RU, GREEK, VI_HALF, VI_REST, IAST, TRANH, RI, ENG, SAUTE, JIE, ARR, ET, COT, BAO,
                 SPECIAL, S, PECIAL, KM, ASCII, OPENED, SP_SPECIAL, EA, KAYAH_REST, GA_REST, ZI,
                 FN_WRITE, FN_RMATCH, FN_BASH, PA_PATH, PA_CONTENT, PA_MATCH, PA_REPL, PA_CMD, PA_END, PA_END1, PA_END2,
                 P_HTML, P_PY,
                 ZEROX, XFF, XC, D9, D4, HB, HDA, SP_MARTIAL, SP_D, LOOD, SP_ELSE, SUF_U, SUF_UL, D7, AB, COMMA, SLASHES, BLK, BLK_END, STR_IMG,
                 STR_BLK, DECR, HTML_CMT, HASH_SP, P_MD, P_JS, V_R, XFFF, SP_IN, EACE, HD, SP_A, SP_EACE, SP_DEF,
                 LBR, COLON, EQ_SP, EQ, QUOTE, XA, XD, X21, XA166, SP_MAP, SP_KO, BASH, JS, P_SH, SQL_ORDER, RET, COMMENT_HASH, HY, HY_FOUND,
                 SP_DOGRU, DO, GRU, GUCLU, SP_MA, SP_ZURICH, SP_MODELE, SP_BU, SP_W, EN_GRAVE, SP_GI, N };
std::vector<std::string> toy_bytes() {
    std::vector<std::string> b(N);
    b[A] = "a";
    b[HAN] = "\xED\x95\x9C";               // 한
    b[ZHONG] = "\xE4\xB8\xAD";             // 中
    b[GUO] = "\xE5\x9B\xBD";               // 国
    b[ZHONGGUO] = "\xE4\xB8\xAD\xE5\x9B\xBD";   // 中国
    b[NO] = "\xE3\x81\xAE";                // の
    b[OPEN] = "(";
    b[CLOSE] = ")";
    b[NL] = "\n";
    b[THINK] = "<think>";
    b[UNTHINK] = "</think>";
    b[KAIKOU] = "\xE9\x96\x8B\xE6\xB8\xAF";   // 開港
    b[SPACE] = " ";
    b[KO_A] = " \xEA\xB0\x80";             // " 가"
    b[ZH_HALF1] = "\xE5\x9B";              // the first two bytes of 国
    b[ZH_HALF2] = "\xBD";                  // its last byte
    b[CALL] = "<tool_call>";
    b[UNCALL] = "</tool_call>";
    b[FENCE] = "```";
    b[TICK] = "`";
    b[HAN_ZHONG] = "\xED\x95\x9C\xE4\xB8\xAD";   // 한中
    b[F0] = "\xF0";                       // the first byte of a 4-byte character: a rare Han or an emoji
    b[EXTB_REST] = "\xA4\x8E\xBC";        // ... finishing 𤎼 (U+243BC)
    b[EMOJI_REST] = "\x9F\x8E\x82";       // ... finishing 🎂 (U+1F382)
    b[STARS] = "**";
    b[MOD] = "\xCA\xBA";                  // ʺ (U+02BA, a modifier letter)
    b[KO_B] = "\xEB\x82\x98";            // 나 (Hangul, no space)
    b[VI] = " qu\xE1\xBB\x91" "c";       // " quốc"
    b[TI] = " ti";
    b[EM] = "\xE1\xBB\x81m";              // ềm
    b[RU] = "\xD0\xBA\xD0\xBE";          // ко (Cyrillic)
    b[GREEK] = "\xCE\xB1";               // α
    b[VI_HALF] = "\xE1\xBB";             // the first two bytes of a Vietnamese letter
    b[VI_REST] = "\x91";                 // ... its last
    b[IAST] = "\xE1\xB9\x9B";            // ṛ (U+1E5B, a Sanskrit transcription's)
    b[TRANH] = " tr\xC3\xA1nh";           // " tránh"
    b[RI] = "ri";
    b[ENG] = "\xC3\xAAng";                 // êng
    b[SAUTE] = "Saut\xC3\xA9";             // Sauté
    b[JIE] = "ji\xC3\xA9";                 // jié (pinyin)
    b[ARR] = " arr";
    b[ET] = "\xC3\xAAt";                   // êt (arrêt)
    b[COT] = " c\xC3\xB4t";                // " côt" (côté)
    b[BAO] = "b\xC3\xA1o";                 // báo (pinyin too)
    b[SPECIAL] = "special";
    b[S] = "s";
    b[PECIAL] = "pecial";
    b[KM] = "km";
    b[ASCII] = "ASCII";
    b[OPENED] = "Opened";
    b[SP_SPECIAL] = " special";
    b[EA] = "\xEA";                        // the first byte of a Hangul syllable, or of a Kayah Li letter
    b[KAYAH_REST] = "\xA4\x8C";            // ... finishing U+A90C
    b[GA_REST] = "\xB0\x80";               // ... finishing 가
    b[ZI] = "zi";
    // a tool call's markup (Qwen4: "<function=NAME>\n<parameter=NAME>\nVALUE\n</parameter>\n")
    b[FN_WRITE] = "<function=write>\n";
    b[FN_RMATCH] = "<function=replace_match>\n";
    b[FN_BASH] = "<function=bash>\n";
    b[PA_PATH] = "<parameter=path>\n";
    b[PA_CONTENT] = "<parameter=content>\n";
    b[PA_MATCH] = "<parameter=match>\n";
    b[PA_REPL] = "<parameter=replacement>\n";
    b[PA_CMD] = "<parameter=command>\n";
    b[PA_END] = "\n</parameter>\n";
    b[PA_END1] = "\n</param";
    b[PA_END2] = "eter>\n";
    b[P_HTML] = "/w/doc.html";
    b[P_PY] = "/w/app.py";
    b[ZEROX] = "0"; b[XFF] = "xff"; b[XC] = "xc"; b[D9] = "9"; b[D4] = "4"; b[D7] = "7"; b[HB] = "b"; b[HDA] = "da"; b[AB] = "ab";
    b[SP_MARTIAL] = " martial"; b[SP_D] = " d"; b[LOOD] = "lood"; b[SP_ELSE] = " else"; b[SUF_U] = "u"; b[SUF_UL] = "UL";
    b[COMMA] = ","; b[SLASHES] = "//"; b[BLK] = " /*"; b[BLK_END] = "*/"; b[STR_IMG] = "'image/*'"; b[STR_BLK] = "== '/*' &&"; b[DECR] = "if(!--a)"; b[HTML_CMT] = "<!-- "; b[HASH_SP] = "# "; b[V_R] = "V";
    b[P_MD] = "/w/notes.md"; b[P_JS] = "/w/app.js"; b[XFFF] = "xfff"; b[SP_IN] = " in"; b[EACE] = "eace"; b[HD] = "d"; b[SP_A] = " a"; b[SP_EACE] = " eace"; b[SP_DEF] = " def,";
    b[LBR] = "["; b[COLON] = ": "; b[EQ_SP] = "c = "; b[EQ] = "bs="; b[QUOTE] = "\""; b[XA] = "xa"; b[XD] = "xD"; b[X21] = "x21"; b[XA166] = "xA166";
    b[SP_MAP] = " map"; b[SP_KO] = " \xEA\xB0\x92"; b[BASH] = "bash"; b[JS] = "js"; b[P_SH] = "/w/run.sh"; b[SQL_ORDER] = " ORDER"; b[RET] = "return ";
    b[COMMENT_HASH] = "  # note";
    b[HY] = "-";
    b[HY_FOUND] = "-found";
    b[SP_DOGRU] = " do\xC4\x9Fru";        // " doğru" (Turkish)
    b[DO] = "do";
    b[GRU] = "\xC4\x9Fru";               // "ğru"
    b[GUCLU] = "g\xC3\xBC\xC3\xA7l\xC3\xBC";   // "güçlü"
    b[SP_MA] = " m\xC4\x81";              // " mā" (pinyin, a macron)
    b[SP_ZURICH] = " Z\xC3\xBCrich";      // " Zürich"
    b[SP_MODELE] = " mod\xC3\xA8le";      // " modèle"
    b[SP_BU] = " b\xC3\xB9";              // " bù" (pinyin, a grave)
    b[SP_W] = " w";
    b[EN_GRAVE] = "\xC3\xA8n";            // "èn"
    b[SP_GI] = " g\xC3\xAC";              // " gì" (Vietnamese: no pinyin syllable)
    return b;
}
int peek(LangGuard& g, std::vector<int32_t> out) { return g.peek(out.data(), (int) out.size(), 0); }
}  // namespace

int main() {
    // QC_LANG_PROBE is read once, by the first strict guard: a probe of 4 weights, w = (1, 0, -1, 0), b = -0.5
    const std::string probe_path = "lang_guard_test.probe";
    {
        std::FILE* f = std::fopen(probe_path.c_str(), "wb");
        const int32_t n = 4;
        const float w[5] = {1.0f, 0.0f, -1.0f, 0.0f, -0.5f};
        const bool wrote = f != nullptr && std::fwrite("QCLP", 1, 4, f) == 4 && std::fwrite(&n, 4, 1, f) == 1 && std::fwrite(w, 4, 5, f) == 5;
        if (f != nullptr) std::fclose(f);
        check(wrote, "(the probe file is written)");
        setenv("QC_LANG_PROBE", probe_path.c_str(), 1);
    }
    basalt::program::grammar::PackVocab pv;
    pv.vocab = std::make_shared<basalt::program::grammar::Vocab>(toy_bytes(), std::vector<int32_t>{});
    pv.think_open = THINK;
    pv.think_close = UNTHINK;
    const LangMask* m = basalt::program::serve::lang_mask(pv);
    check(m != nullptr && m->run_tokens == 3 && m->kana_tokens == 1 && m->han_tokens == 6 && m->call_open == CALL &&
              m->call_close == UNCALL,
          "the mask: 中国, 開港, の the run/kana tokens, six with Han (the first bytes of 国 too), the tool-call tags found");
    const std::vector<int64_t> answer = {THINK, A, UNTHINK};
    const std::vector<int64_t> thinking = {UNTHINK, A, THINK};
    {
        LangGuard g(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(g, {A, ZHONGGUO}) == 1, "lenient: a 2-Han token is penalized in the answer");
        check(peek(g, {A, SPACE, ZHONG}) == -1, "lenient: one Han after a space is left alone");
        check(peek(g, {SPACE, ZHONG, GUO}) == 2, "lenient: Han right after Han (a word spelled per character) is penalized");
        check(peek(g, {HAN, ZHONG}) == 1, "lenient: Han glued to Hangul is penalized");
        check(peek(g, {A, HAN_ZHONG}) == 1, "lenient: a token gluing Han to Hangul is penalized");
        check(peek(g, {HAN, OPEN, KAIKOU, CLOSE}) == -1, "a gloss right after Hangul is left alone: 한(開港)");
        check(peek(g, {HAN, SPACE, OPEN, KAIKOU, CLOSE}) == -1, "a gloss after Hangul and a space too: 한 (開港)");
        check(peek(g, {HAN, STARS, OPEN, KAIKOU, CLOSE}) == -1, "a gloss after emphasis too: **한**(開港)");
        check(peek(g, {HAN, OPEN, ZHONG, SPACE, ZHONGGUO, CLOSE}) == -1, "a gloss holds Han and spaces: 한(中 中国)");
        check(peek(g, {HAN, OPEN, KO_A, SPACE, ZHONGGUO}) == 4, "a parenthesis that starts with Hangul is no gloss");
        check(peek(g, {HAN, OPEN, ZHONG, A, ZHONGGUO}) == 4, "Latin text ends a gloss");
        check(peek(g, {A, OPEN, KAIKOU, CLOSE}) == 2, "a parenthesis after Latin text is no gloss");
        check(peek(g, {HAN, NO}) == 1, "lenient: kana on a line with Hangul is penalized");
        check(peek(g, {NL, NO, ZHONGGUO}) == -1, "lenient: kana on a line without Hangul frees the line: Japanese");
        check(peek(g, {NL, NO, ZHONGGUO, KO_A, ZHONGGUO}) == 4, "the next Hangul ends the freed stretch");
        check(peek(g, {SPACE, ZH_HALF1, ZH_HALF2, A}) == -1, "lenient: one Han in byte pieces after a space is left alone, as a whole one");
        check(peek(g, {SPACE, ZH_HALF1, ZH_HALF2, ZHONG}) == 3, "a character finished by the next token is Han for the one after");
        check(peek(g, {UNTHINK, THINK, ZHONGGUO}) == -1, "the thinking block is left alone");
        check(peek(g, {HAN, CALL, ZHONGGUO, NO, UNCALL, HAN, ZHONGGUO}) == 6, "a tool call is left alone, the text after it is not");
        check(peek(g, {FENCE, NL, HAN, ZHONGGUO, NL, FENCE, NL, HAN, ZHONGGUO}) == 8, "a fenced code block is left alone");
        check(peek(g, {HAN, SPACE, FENCE, ZHONGGUO}) == 3, "backticks inside a line open no fence");
        check(peek(g, {HAN, TICK, ZHONGGUO, TICK, HAN, ZHONGGUO}) == 5, "inline code is left alone, the text after it is not");
    }
    {
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(g, {A, SPACE, ZHONG}) == 2, "strict: one Han after a space is penalized");
        check(peek(g, {NL, NO}) == 1, "strict: kana on a line without Hangul is penalized");
        check(peek(g, {A, OPEN, KAIKOU, CLOSE}) == 2, "strict: Han after a parenthesis that opens no gloss");
        {
            const std::vector<int32_t> gl = {HAN, OPEN, KAIKOU};
            check(g.peek(gl.data(), 3, 0) == 1, "strict: a gloss that would start with Han: its parenthesis is drawn again");
            const std::vector<float>& b = g.bias_at(gl.data(), 0, 1, {});
            check(b[OPEN] == -10.0f && b[KAIKOU] == -10.0f && b[CLOSE] == 0.0f && b[KO_A] == 0.0f,
                  "strict: that redraw penalizes the parenthesis and Han");
            check(g.peek(gl.data(), 3, 2) == 2, "strict: a parenthesis from an earlier window stays; the Han is drawn again");
            const std::vector<float>& f = g.bias_at(gl.data(), 0, 2, {});
            check(f[HAN] == -10.0f && f[CLOSE] == -10.0f && f[KAIKOU] == -10.0f && f[SPACE] == -10.0f && f[NL] == -10.0f &&
                      f[A] == -10.0f && f[KO_A] == 0.0f,
                  "strict: that gloss starts with a Hangul word, not the word again (한), not empty, not English");
            const std::vector<int32_t> em = {HAN, OPEN, CLOSE};
            check(g.peek(em.data(), 3, 0) == 1, "strict: an empty gloss is penalized (its parenthesis drawn again)");
            const std::vector<int32_t> sp = {HAN, OPEN, SPACE, KAIKOU};
            check(g.peek(sp.data(), 4, 0) == 1, "strict: spaces after the parenthesis: it is still the one drawn again");
            const std::vector<int32_t> hz = {HAN, ZHONG};
            check(g.bias_at(hz.data(), 0, 1, {})[OPEN] == -10.0f, "strict: a redraw right after Hangul opens no parenthesis");
        }
        check(peek(g, {HAN, OPEN, KO_A, ZHONG}) == 3, "strict: Han after Hangul in a parenthesis is penalized");
        check(peek(g, {FENCE, NL, ZHONGGUO}) == 2, "strict: a fenced code block is guarded too");
        check(peek(g, {HAN, TICK, ZHONGGUO, TICK}) == 2, "strict: inline code is guarded too");
        check(peek(g, {CALL, ZHONGGUO, NO}) == -1, "strict: a tool call is left alone");
        check(peek(g, {HAN, F0, EXTB_REST}) == 2, "strict: a piece that finishes a rare Han character (𤎼) is penalized");
        check(peek(g, {HAN, F0, EMOJI_REST}) == -1, "strict: the same first byte finished as an emoji is left alone");
        check(peek(g, {HAN, STARS, OPEN, KAIKOU}) == 2, "strict: emphasis between the word and the gloss: the parenthesis is drawn again");
        check(peek(g, {HAN, OPEN, HAN}) == 1, "strict: a gloss that repeats the word (한(한)): its parenthesis is drawn again");
        check(peek(g, {HAN, OPEN, KO_A}) == -1, "strict: a Hangul gloss with other words is left alone");
        const std::vector<int32_t> hz2 = {HAN, ZHONG};
        const std::vector<float>& sb = g.bias_at(hz2.data(), 0, 1, {});
        check(sb[MOD] == -10.0f && sb[F0] == -10.0f && sb[KO_A] == 0.0f && sb[NL] == 0.0f,
              "strict: the redraw leaves out modifier letters and byte pieces");
        check(peek(g, {A, ZH_HALF1}) == 1 && peek(g, {HAN, SPACE, ZH_HALF1}) == 2,
              "strict: the first bytes of a Han character (a rare one in byte pieces) are Han");
    }
    {
        LangGuard g(*m, 5.0f, false, thinking.data(), thinking.size());
        check(peek(g, {ZHONGGUO, UNTHINK, ZHONGGUO}) == 2, "a prompt inside a thinking block: the answer starts at its close");
    }
    {
        LangGuard g(*m, 5.0f, false, answer.data(), answer.size());
        const std::vector<int32_t> out = {HAN, ZHONG};
        const std::vector<float>& b = g.bias_at(out.data(), 0, 1, {});
        check(b.size() == N && b[ZHONG] == -5.0f && b[ZHONGGUO] == -5.0f && b[NO] == -5.0f && b[A] == 0.0f,
              "lenient: after Hangul the redraw bias holds every Han-led token, the runs and kana, not Latin");
        const std::vector<float> user(N, 1.0f);
        const std::vector<float>& j = g.bias_at(out.data(), 0, 0, user);
        check(j[ZHONG] == 1.0f && j[ZHONGGUO] == -4.0f && j[A] == 1.0f, "at a line start: the runs and kana, plus the user's bias");
        g.advance(out.data(), 0, 1);
        check(g.take_redraw(ZHONGGUO), "a penalized pick kept through the redraw is reported");
        const std::vector<int32_t> rest = {GUO, ZHONGGUO, KO_A, ZHONGGUO};
        check(g.peek(rest.data(), (int) rest.size(), 0) == 3, "a kept pick frees the text up to the next Hangul");
    }
    {
        LangGuard g(*m, 5.0f, false, answer.data(), answer.size());
        const std::vector<int32_t> lead = {HAN};
        g.advance(lead.data(), 0, 1);
        g.take_redraw(A);
        g.take_redraw(A);
        const std::vector<int32_t> one = {ZHONGGUO};
        check(g.peek(one.data(), 1, 0) == 0, "lenient: two redraws in a row: still guarded");
        g.take_redraw(A);
        check(g.peek(one.data(), 1, 0) == -1 && g.released == 1, "lenient: three redraws without Hangul free the text");
        const std::vector<int32_t> back = {KO_A, ZHONGGUO};
        check(g.peek(back.data(), 2, 0) == 1, "lenient: the next Hangul guards again");
    }
    {
        LangGuard g(*m, 100.0f, true, answer.data(), answer.size());
        const std::vector<int32_t> lead = {HAN};
        g.advance(lead.data(), 0, 1);
        const std::vector<int32_t> none;
        check(g.bias_at(none.data(), 0, 0, {})[A] == -100.0f, "strict: the redraw leaves out other scripts");
        g.take_redraw(STARS);
        g.take_redraw(STARS);
        g.take_redraw(STARS);
        const std::vector<int32_t> one = {ZHONGGUO};
        check(g.peek(one.data(), 1, 0) == 0 && g.released == 1, "strict: three redraws never free Han");
        const std::vector<float>& rb = g.bias_at(none.data(), 0, 0, {});
        check(rb[A] == -100.0f && rb[SPACE] == -100.0f && rb[KO_A] == 0.0f && rb[NL] == 0.0f && rb[ZHONGGUO] == -100.0f,
              "strict: after three redraws the redraw takes only a Hangul-led token or a line break");
    }
    {
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        const std::vector<int32_t> back = {KO_A, ZHONGGUO};
        std::vector<float> lg(N, 0.0f);
        lg[ZHONGGUO] = 9.0f;
        lg[A] = 0.5f;
        lg[KO_A] = 0.3f;
        check(LangGuard::best(lg, g.bias_at(back.data(), 0, 1, {})) == KO_A,
              "strict: the redraw takes the likeliest Korean token, not Han nor another script's");
        lg[ZHONGGUO] = 11.0f;
        check(LangGuard::best(lg, g.bias_at(back.data(), 0, 1, {})) == ZHONGGUO, "a token wanted by more than delta is kept");
        const std::vector<float>& o = g.only(A);
        check(o[A] == 0.0f && std::isinf(o[ZHONGGUO]) && std::isinf(g.only(NO)[A]), "only() allows exactly one token");
    }
    {   // (qc_lang_gloss_fill=1): the parenthesis is never drawn again, so the window's end decides nothing
        basalt::core::diagnostics().exp["qc_lang_gloss_fill"] = 1.0;
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        LangGuard lenient(*m, 5.0f, false, answer.data(), answer.size());
        basalt::core::diagnostics().exp.erase("qc_lang_gloss_fill");
        check(g.gloss_fill() && !lenient.gloss_fill(), "fill: the switch is read, in the strict mode only");
        const std::vector<int32_t> gl = {HAN, OPEN, KAIKOU};
        check(g.peek(gl.data(), 3, 0) == 2, "fill: a parenthesis in the same window stays; the Han is drawn again");
        check(g.peek(gl.data(), 3, 2) == 2, "fill: the same row as when the parenthesis came in an earlier window");
        const std::vector<float>& f = g.bias_at(gl.data(), 0, 2, {});
        check(f[KO_B] == 0.0f && f[A] == -10.0f && f[KO_A] == -10.0f && f[SPACE] == -10.0f && f[HAN] == -10.0f &&
                  f[CLOSE] == -10.0f && f[KAIKOU] == -10.0f,
              "fill: the gloss starts with a Hangul word with no space before it, not the word again, not empty");
        basalt::core::diagnostics().exp["qc_lang_gloss_ko"] = 0.0;
        LangGuard en(*m, 10.0f, true, answer.data(), answer.size());
        const std::vector<int32_t> in = {KAIKOU};
        en.advance(gl.data(), 0, 2);
        check(en.peek(in.data(), 1, 0) == 0 && en.bias_at(in.data(), 0, 0, {})[A] == 0.0f && en.bias_at(in.data(), 0, 0, {})[KO_B] == 0.0f,
              "strict, qc_lang_gloss_ko=0: a Latin word may start the gloss too");
        basalt::core::diagnostics().exp.erase("qc_lang_gloss_ko");
        const std::vector<int32_t> em = {HAN, OPEN, CLOSE};
        check(g.peek(em.data(), 3, 0) == 2, "fill: an empty gloss: its closing parenthesis is drawn again");
        const std::vector<int32_t> sp = {HAN, OPEN, SPACE, KAIKOU};
        check(g.peek(sp.data(), 4, 0) == 3, "fill: spaces after the parenthesis: the Han after them is drawn again");
        g.advance(gl.data(), 0, 2);
        g.take_redraw(KO_B);
        check(g.filled == 1 && g.unglossed == 0 && g.redraws == 1, "fill: the redraw is counted as a gloss filled");
    }
    {   // strict: Vietnamese letters and other scripts
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(g, {HAN, VI}) == 1 && peek(g, {HAN, RU}) == 1 && peek(g, {HAN, SPACE, VI_HALF}) == 2,
              "strict: a Vietnamese word, Cyrillic and a Vietnamese letter in byte pieces are penalized");
        check(peek(g, {HAN, GREEK, IAST, MOD, A}) == -1, "strict: Greek, a transcription's letters and plain Latin are left alone");
        check(peek(g, {CALL, VI, RU}) == -1 && peek(g, {UNTHINK, THINK, VI}) == -1, "strict: not in a tool call nor the thinking");
        const std::vector<int32_t> w = {HAN, TI, EM};
        check(g.peek(w.data(), 3, 0) == 1, "strict: inside a Latin word started in this window: its start is drawn again");
        const std::vector<float>& h = g.bias_at(w.data(), 0, 1, {});
        check(h[TI] == -10.0f && h[A] == -10.0f && h[KO_A] == 0.0f && h[VI] == -10.0f, "strict: ... as Korean");
        const std::vector<int32_t> first = {HAN, TI}, rest = {EM};
        g.advance(first.data(), 0, 2);
        check(g.peek(rest.data(), 1, 0) == 0, "strict: a start sent already: the Vietnamese letters are drawn again");
        const std::vector<float>& e = g.bias_at(rest.data(), 0, 0, {});
        check(e[A] == 0.0f && e[KO_B] == 0.0f && e[EM] == -10.0f && e[RU] == -10.0f, "strict: ... ASCII or Hangul goes on");
        g.take_redraw(KO_B);
        check(g.other == 1 && g.filled == 0, "strict: the redraw is counted");
        const std::vector<int32_t> han = {A, ZHONG};
        check(g.peek(han.data(), 2, 0) == 1 && g.bias_at(han.data(), 0, 1, {})[A] == -10.0f, "strict: Han after Latin is filled with Korean as before");
        check(peek(g, {HAN, TRANH}) == 1 && peek(g, {HAN, RI, ENG}) == 1 && peek(g, {HAN, A, TRANH}) == 2,
              "strict: a Vietnamese syllable in shared letters is penalized, in two pieces too (from its start)");
        check(peek(g, {HAN, SPACE, SAUTE, SPACE, JIE, ARR, ET, COT, SPACE, BAO}) == -1, "strict: French words and pinyin are left alone");
        LangGuard ok(*m, 10.0f, true, answer.data(), answer.size(), true);
        check(peek(ok, {HAN, VI, RU, VI_HALF, VI_REST}) == -1 && peek(ok, {HAN, VI, ZHONG}) == 2, "strict, lang_other=1: those letters are left alone, Han is not");
        LangGuard len(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(len, {HAN, VI, RU, VI_HALF, VI_REST}) == -1, "lenient: those letters are left alone");
    }
    {   // strict: English glued to Hangul, and broken characters
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(g, {HAN, SPECIAL}) == 1 && peek(g, {HAN, OPENED}) == 1, "strict: an English word right after Hangul is penalized");
        check(peek(g, {HAN, SP_SPECIAL, KO_B}) == -1 && peek(g, {HAN, KM, HAN}) == -1 && peek(g, {HAN, ASCII, HAN}) == -1 &&
                  peek(g, {A, SPECIAL, KO_B}) == -1 && peek(g, {HAN, S, SPACE, PECIAL, KO_B}) == -1 && peek(g, {HAN, ZI}) == 1,
              "strict: English after a space, a unit, an abbreviation and English before Hangul are left alone");
        check(peek(g, {HAN, TICK, SPECIAL, TICK}) == -1 && peek(g, {NL, FENCE, NL, HAN, SPECIAL}) == -1 &&
                  peek(g, {CALL, HAN, SPECIAL}) == -1, "strict: not in code nor a tool call");
        const std::vector<int32_t> w = {HAN, S, PECIAL};
        check(g.peek(w.data(), 3, 0) == 1, "strict: a run in two pieces: its start is drawn again");
        const std::vector<float>& h = g.bias_at(w.data(), 0, 1, {});
        check(h[S] == -10.0f && h[SP_SPECIAL] == -10.0f && h[KO_B] == 0.0f && h[SPACE] == 0.0f && h[NL] == 0.0f && h[STARS] == -10.0f &&
                  h[OPEN] == -10.0f, "strict: ... as Hangul, a space or a line break");
        const std::vector<int32_t> rest = {PECIAL};
        g.advance(w.data(), 0, 2);
        check(g.peek(rest.data(), 1, 0) == 0 && g.bias_at(rest.data(), 0, 0, {})[A] == -10.0f && g.bias_at(rest.data(), 0, 0, {})[KO_B] == 0.0f,
              "strict: a start sent already: the run ends there");
        g.take_redraw(KO_B);
        check(g.glued_n == 1 && g.other == 0 && g.filled == 0, "strict: the redraw is counted");
        check(peek(g, {HAN, EA, KO_B}) == 2 && peek(g, {HAN, GA_REST}) == 1 && peek(g, {HAN, EA, GA_REST, F0, EMOJI_REST}) == -1,
              "strict: a character left unfinished and a piece nothing waits for are penalized, whole ones are not");
        const std::vector<int32_t> k = {HAN, EA, KAYAH_REST};
        check(g.peek(k.data(), 3, 0) == 2, "strict: a letter of a rare script in byte pieces is penalized where it is finished");
        const std::vector<float>& e = g.bias_at(k.data(), 0, 2, {});
        check(e[GA_REST] == 0.0f && e[KAYAH_REST] == -10.0f && e[KO_B] == -10.0f && e[A] == -10.0f && e[EMOJI_REST] == -10.0f,
              "strict: ... and the redraw finishes the character as Hangul");
        const std::vector<int32_t> br = {HAN, EA, STARS};
        check(g.peek(br.data(), 3, 0) == 2 && g.bias_at(br.data(), 0, 2, {})[GA_REST] == 0.0f && g.bias_at(br.data(), 0, 2, {})[STARS] == -10.0f,
              "strict: a broken character is finished too");
        g.take_redraw(GA_REST);
        check(g.mended == 1, "strict: ... and counted");
        {   // an English word the draft did not have: picked again, nothing penalized but what the guard refuses
            LangGuard v(*m, 10.0f, true, answer.data(), answer.size());
            const std::vector<int32_t> d = {HAN, SP_SPECIAL};
            check(v.peek(d.data(), 2, 0) == 1, "strict: an English word started by the window's last pick is picked again");
            const std::vector<float>& sb = v.bias_at(d.data(), 0, 1, {});
            check(sb[SP_SPECIAL] == 0.0f && sb[KO_A] == 0.0f && sb[A] == 0.0f && sb[ZHONG] == -10.0f, "strict: ... from every token the guard allows");
            v.advance(d.data(), 0, 1);
            v.take_redraw(SP_SPECIAL);
            check(v.repicked == 1 && v.reworded == 0 && v.redraws == 1, "strict: ... and a word the model keeps is counted as kept");
            check(peek(v, {HAN, SP_SPECIAL, KO_B}) == -1 && peek(v, {NL, SP_SPECIAL}) == -1 && peek(v, {HAN, TICK, SPECIAL}) == -1 &&
                      peek(v, {HAN, SPACE, S, PECIAL}) == -1 && peek(v, {HAN, SPACE, A}) == -1 && peek(v, {HAN, SPACE, SPECIAL}) == 2,
                  "strict: not inside the window, nor on a line without Hangul, nor in code, nor a word going on, nor one letter");
            basalt::core::diagnostics().exp["qc_lang_repick"] = 0.0;
            LangGuard n(*m, 10.0f, true, answer.data(), answer.size());
            check(peek(n, {HAN, SP_SPECIAL}) == -1, "strict: the switch turns it off");
            basalt::core::diagnostics().exp.erase("qc_lang_repick");
        }
        LangGuard ok(*m, 10.0f, true, answer.data(), answer.size(), true);
        check(peek(ok, {HAN, EA, KAYAH_REST}) == -1 && peek(ok, {HAN, SPECIAL}) == 1, "strict, lang_other=1: the rare script is left alone, glued English is not");
        LangGuard len(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(len, {HAN, SPECIAL}) == -1 && peek(len, {HAN, EA, KO_B}) == -1 && peek(len, {HAN, EA, KAYAH_REST}) == -1, "lenient: none of this");
        basalt::core::diagnostics().exp["qc_lang_glue"] = 0.0;
        basalt::core::diagnostics().exp["qc_lang_utf8"] = 0.0;
        LangGuard off(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(off, {HAN, SPECIAL}) == -1 && peek(off, {HAN, EA, KO_B}) == -1, "strict: the switches turn both off");
        basalt::core::diagnostics().exp.erase("qc_lang_glue");
        basalt::core::diagnostics().exp.erase("qc_lang_utf8");
    }
    {   // a repetition is broken, in either mode and in the thinking
        const auto times = [](std::vector<int32_t> unit, int n) {
            std::vector<int32_t> v;
            for (int i = 0; i < n; ++i) v.insert(v.end(), unit.begin(), unit.end());
            return v;
        };
        LangGuard g(*m, 5.0f, false, answer.data(), answer.size());
        g.set_end(CLOSE);
        check(peek(g, times({KO_B}, 11)) == -1 && peek(g, times({KO_B}, 12)) == 11, "a token 12 times in a row: the 12th is drawn again");
        check(peek(g, times({KO_B, SPACE}, 12)) == 23 && peek(g, times({KO_B, A, SPACE, HAN, NL, KO_A, OPEN, CLOSE}, 12)) == 95,
              "a unit of 2 or of 8 tokens 12 times in a row too");
        check(peek(g, times({STARS}, 31)) == -1 && peek(g, times({STARS}, 32)) == 31 && peek(g, times({STARS, SPACE}, 32)) == 63,
              "a unit of signs alone: 32 times");
        const std::vector<int32_t> line = {KO_B, A, SPACE, HAN, NL, KO_A, OPEN, CLOSE, STARS, GREEK, MOD, S};
        check(peek(g, times(line, 5)) == -1 && peek(g, times(line, 6)) == 71, "a unit of 12 tokens (a line): 6 times");
        std::vector<int32_t> code = {NL, FENCE, NL}, call = {CALL};
        for (int i = 0; i < 40; ++i) { code.push_back(KO_B); call.push_back(KO_B); }
        check(peek(g, code) == -1 && peek(g, call) == -1, "not in code nor a tool call");
        const std::vector<int32_t> r = times({KO_B, SPACE}, 12);
        check(g.peek(r.data(), 24, 0) == 23, "(the row)");
        const std::vector<float>& lb = g.bias_at(r.data(), 0, 23, {});
        check(lb[KO_B] == -1000.0f && lb[SPACE] == 0.0f && lb[KO_A] == 0.0f && lb[A] == 0.0f, "the redraw leaves out the unit's tokens with a letter");
        g.advance(r.data(), 0, 23);
        g.take_redraw(KO_A);
        check(g.loops == 1 && g.loop_ends == 0, "... and is counted");
        const std::vector<int32_t> again = {SPACE, KO_B};
        check(g.peek(again.data(), 2, 0) == 1 && g.bias_at(again.data(), 0, 1, {})[KO_B] == -1000.0f, "the token stays out for a while");
        g.advance(again.data(), 0, 1);
        g.take_redraw(KO_A);
        check(g.loops == 1, "... which is no new repetition");
        const std::vector<int32_t> two = times({A}, 12);
        check(g.peek(two.data(), 12, 0) == 11, "a second repetition");
        g.advance(two.data(), 0, 11);
        g.take_redraw(KO_A);
        const std::vector<int32_t> three = times({HAN}, 12);
        check(g.peek(three.data(), 12, 0) == 11 && g.bias_at(three.data(), 0, 11, {})[CLOSE] == 0.0f &&
                  std::isinf(g.bias_at(three.data(), 0, 11, {})[KO_A]), "the third repetition of an answer ends the reply");
        g.advance(three.data(), 0, 11);
        g.take_redraw(CLOSE);
        check(g.loops == 3 && g.loop_ends == 1, "... and is counted as an end");
        LangGuard t(*m, 10.0f, true, thinking.data(), thinking.size());
        const std::vector<int32_t> th = times({ZHONG}, 12);
        check(t.peek(th.data(), 12, 0) == 11 && t.bias_at(th.data(), 0, 11, {})[UNTHINK] == 0.0f && std::isinf(t.bias_at(th.data(), 0, 11, {})[ZHONG]),
              "a repetition in the thinking closes the thinking");
        t.advance(th.data(), 0, 11);
        t.take_redraw(UNTHINK);
        check(t.loop_ends == 1 && peek(t, {ZHONG}) == 0, "... and the answer is guarded from there");
        {   // the thinking: a line with inline code repeats too, and so do two or three lines in turn
            const std::vector<int32_t> tick_line = {KO_B, SPACE, TICK, A, TICK, SPACE, HAN, NL, KO_A, OPEN, CLOSE, STARS};   // 12 tokens
            basalt::core::diagnostics().exp["qc_lang_loop_lines"] = 0.0;   // (the line count, below, would close it one line sooner)
            LangGuard k(*m, 10.0f, true, thinking.data(), thinking.size());
            basalt::core::diagnostics().exp.erase("qc_lang_loop_lines");
            check(peek(k, times(tick_line, 5)) == -1 && peek(k, times(tick_line, 6)) == 71, "the thinking: a line with inline code, 6 times");
            LangGuard ka(*m, 5.0f, false, answer.data(), answer.size());
            check(peek(ka, times(tick_line, 12)) == -1, "an answer: inline code keeps a line out of the count, as before");
            std::vector<int32_t> lines;   // a unit of 40 tokens: three lines that differ
            for (int32_t x : {A, HAN, KO_B, S}) for (int j = 0; j < 10; ++j) lines.push_back(j == 9 ? (int32_t) NL : j % 3 == 0 ? x : j % 3 == 1 ? (int32_t) SPACE : (int32_t) KO_A);
            check(lines.size() == 40 && peek(k, times(lines, 3)) == -1 && peek(k, times(lines, 4)) == 159, "the thinking: a unit of 40 tokens, 4 times");
            check(peek(ka, times(lines, 6)) == -1, "an answer: no unit longer than 32 tokens");
            const std::vector<int32_t> tl = times(tick_line, 6);
            check(k.peek(tl.data(), 72, 0) == 71 && k.bias_at(tl.data(), 0, 71, {})[UNTHINK] == 0.0f, "... which closes the thinking");
            {   // a round of lines too long for a unit: the fifth time one of its lines is written
                const std::vector<int32_t> first = {A, HAN, KO_B, S, RI, A, HAN, KO_B, S, RI, A}, second = {HAN, KO_B, S, RI, A, S, RI, A, HAN, KO_B, KO_B};
                std::vector<int32_t> round;   // 11 lines of 10 tokens that differ: 110 tokens
                for (size_t j = 0; j < first.size(); ++j)
                    for (int x = 0; x < 10; ++x) round.push_back(x == 9 ? (int32_t) NL : x % 3 == 1 ? (int32_t) SPACE : x % 3 == 2 ? (int32_t) KO_A : x == 3 ? second[j] : first[j]);
                LangGuard q(*m, 10.0f, true, thinking.data(), thinking.size());
                check(round.size() == 110 && peek(q, times(round, 4)) == -1 && peek(q, times(round, 5)) == 4 * 110 + 9,
                      "the thinking: a line its last lines hold 4 times closes the thinking at its fifth");
                const std::vector<int32_t> five = times(round, 5);
                check(q.peek(five.data(), (int) five.size(), 0) == 449 && q.bias_at(five.data(), 0, 449, {})[UNTHINK] == 0.0f, "... (the close)");
                LangGuard qa(*m, 5.0f, false, answer.data(), answer.size());
                check(peek(qa, times(round, 8)) == -1, "an answer's lines are not counted");
                std::vector<int32_t> shorts;   // lines of 4 tokens: too short to count
                for (int j = 0; j < 30; ++j) for (int32_t x : {j % 2 ? (int32_t) A : (int32_t) HAN, (int32_t) SPACE, j % 3 ? (int32_t) KO_A : (int32_t) S, (int32_t) NL}) shorts.push_back(x);
                check(peek(q, shorts) == -1, "nor are lines of fewer than 8 tokens");
                basalt::core::diagnostics().exp["qc_lang_loop_lines"] = 0.0;
                LangGuard qo(*m, 10.0f, true, thinking.data(), thinking.size());
                check(peek(qo, times(round, 8)) == -1, "the switch turns the line count off");
                basalt::core::diagnostics().exp.erase("qc_lang_loop_lines");
            }
            basalt::core::diagnostics().exp["qc_lang_loop_think"] = 0.0;
            LangGuard old(*m, 10.0f, true, thinking.data(), thinking.size());
            check(peek(old, times(tick_line, 12)) == -1 && peek(old, times(lines, 4)) == -1, "the switch restores the answer's rule in the thinking");
            basalt::core::diagnostics().exp.erase("qc_lang_loop_think");
        }
        basalt::core::diagnostics().exp["qc_lang_loop"] = 0.0;
        LangGuard off(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(off, times({KO_B}, 40)) == -1, "the switch turns it off");
        basalt::core::diagnostics().exp.erase("qc_lang_loop");
    }
    {   // --exp qc_lang_gloss_hold=1: a gloss's parenthesis as the window's last pick is held for the next window
        basalt::core::diagnostics().exp["qc_lang_gloss_hold"] = 1.0;
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(g, {A, HAN, OPEN}) == -1 && g.tail_opener(100, 0) == 2, "strict: a parenthesis after Hangul that ends the window is its tail opener");
        check(peek(g, {A, HAN, SPACE, OPEN, SPACE}) == -1 && g.tail_opener(100, 0) == -1, "... the last pick itself, not one before it");
        check(peek(g, {A, HAN, OPEN, KO_A}) == -1 && g.tail_opener(100, 0) == -1, "a parenthesis with its first pick in the window is none");
        check(peek(g, {A, OPEN}) == -1 && g.tail_opener(100, 0) == -1, "nor is one after Latin text");
        check(peek(g, {HAN, OPEN, KAIKOU}) == 1 && g.tail_opener(100, 0) == -1, "a gloss in Han in the window is left out as before");
        const std::vector<int32_t> w = {A, HAN, OPEN};
        check(g.peek(w.data(), 3, 0) == -1 && g.tail_opener(100, 0) == 2 && !g.holding(), "(the window)");
        g.advance(w.data(), 0, 2);
        g.hold(OPEN, 102);
        check(g.holding() && g.held == 1 && g.take_hold() == OPEN && !g.holding(), "the held parenthesis is the next window's draft, once");
        const std::vector<int32_t> again = {OPEN};
        check(g.peek(again.data(), 1, 0) == -1 && g.tail_opener(102, 0) == -1, "the same place is not held again");
        const std::vector<int32_t> next = {OPEN, KAIKOU};
        check(g.peek(next.data(), 2, 0) == 0, "with its first pick in the window the gloss in Han is left out: the parenthesis is drawn again");
        check(std::isinf(g.bias_at(next.data(), 0, 0, {})[OPEN]) || g.bias_at(next.data(), 0, 0, {})[OPEN] < -5.0f, "(the parenthesis is penalized there)");
        {   // the pick in a left-out parenthesis's place does not start the word again, and no parenthesis is held soon after
            LangGuard r(*m, 10.0f, true, answer.data(), answer.size());
            const std::vector<int32_t> ww = {KO_B, OPEN, KAIKOU};   // 나(開港): the word is 나
            check(r.peek(ww.data(), 3, 0) == 1, "(the gloss's parenthesis)");
            const std::vector<float>& ob = r.bias_at(ww.data(), 0, 1, {});
            check(ob[KO_B] < -5.0f && ob[HAN] == 0.0f && ob[SPACE] == 0.0f, "the redraw leaves the word's own start out, not other Hangul");
            r.advance(ww.data(), 0, 1);
            r.take_redraw(SPACE);
            check(r.unglossed == 1 && peek(r, {HAN, OPEN}) == -1 && r.tail_opener(100, 0) == -1, "a parenthesis right after a left-out gloss is not held");
            std::vector<int32_t> far;
            for (int i = 0; i < 9; ++i) { far.push_back(KO_A); far.push_back(SPACE); }
            far.push_back(HAN);
            far.push_back(OPEN);
            check(peek(r, far) == -1 && r.tail_opener(100, 0) == 19, "one 16 picks later is");
        }
        LangGuard l(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(l, {A, HAN, OPEN}) == -1 && l.tail_opener(100, 0) == -1, "lenient holds nothing");
        LangGuard t(*m, 10.0f, true, thinking.data(), thinking.size());
        check(peek(t, {A, HAN, OPEN}) == -1 && t.tail_opener(100, 0) == -1, "nor does the thinking");
        basalt::core::diagnostics().exp.erase("qc_lang_gloss_hold");
        LangGuard off(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(off, {A, HAN, OPEN}) == -1 && off.tail_opener(100, 0) == -1, "off by default: nothing is held");
        const std::vector<int32_t> ww = {KO_B, OPEN, KAIKOU};
        check(off.peek(ww.data(), 3, 0) == 1 && off.bias_at(ww.data(), 0, 1, {})[KO_B] == 0.0f, "... and a left-out parenthesis's place takes the word's start, as before");
    }
    {   // QC_LANG_PROBE: a gloss's parenthesis as the window's last pick is judged by the probe on the row's head input
        const float yes[4] = {2.0f, 9.0f, 0.5f, 9.0f}, no[4] = {0.5f, 9.0f, 0.5f, 9.0f};   // scores 1.0 and -0.5
        const std::vector<int32_t> w = {A, HAN, OPEN};
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        check(g.peek(w.data(), 3, 0) == -1 && g.probe_row() == 2, "the probe's row: a gloss's parenthesis that ends the window");
        float score = 0.0f;
        check(!g.probe_take(2, no, 4, &score) && std::fabs(score + 0.5f) < 1e-6f, "a score under the threshold leaves it alone");
        check(!g.probe_take(2, yes, 3) && !g.probe_take(1, yes, 4), "(nor a head input of another size, nor another row)");
        check(g.probe_take(2, yes, 4, &score) && std::fabs(score - 1.0f) < 1e-6f, "a score over it: the parenthesis is drawn again");
        const std::vector<float>& ob = g.bias_at(w.data(), 0, 2, {});
        check(ob[OPEN] < -5.0f && ob[HAN] < -5.0f && ob[SPACE] == 0.0f && ob[KO_B] == 0.0f, "... the parentheses and the word's own start penalized, not other Hangul");
        check((g.row_kind(2) & 257u) == 257u, "(the row is an opener, the probe's)");
        g.advance(w.data(), 0, 2);
        g.take_redraw(SPACE);
        check(g.unglossed == 1 && g.probed == 1 && g.filled == 0, "it counts as a gloss left out, the probe's");
        check(peek(g, {HAN, OPEN, KO_B}) == -1 && g.probe_row() == -1, "a parenthesis inside the window is not the probe's");
        check(peek(g, {HAN, OPEN, KAIKOU}) == 1 && g.probe_row() == -1, "... and one with its Han in the window is left out as before");
        check(peek(g, {A, OPEN}) == -1 && g.probe_row() == -1, "nor is a parenthesis that opens no gloss");
        LangGuard l(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(l, {A, HAN, OPEN}) == -1 && l.probe_row() == -1 && !l.probe_take(2, yes, 4), "lenient asks no probe");
        LangGuard t(*m, 10.0f, true, thinking.data(), thinking.size());
        check(peek(t, {A, HAN, OPEN}) == -1 && t.probe_row() == -1, "nor does the thinking");
        basalt::core::diagnostics().exp["qc_lang_probe_thr"] = 2.0;
        LangGuard hi(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(hi, {A, HAN, OPEN}) == -1 && hi.probe_row() == 2 && !hi.probe_take(2, yes, 4), "--exp qc_lang_probe_thr sets the score it takes");
        basalt::core::diagnostics().exp.erase("qc_lang_probe_thr");
        basalt::core::diagnostics().exp["qc_lang_probe_pen"] = 2.0;
        LangGuard soft(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(soft, {A, HAN, OPEN}) == -1 && soft.probe_take(2, yes, 4), "(--exp qc_lang_probe_pen)");
        check(soft.bias_at(w.data(), 0, 2, {})[OPEN] == -2.0f, "... sets the parentheses' penalty in the probe's redraw");
        soft.advance(w.data(), 0, 2);
        check(!soft.take_redraw(OPEN) && soft.redraws == 1 && soft.unglossed == 0 && soft.probed == 0 && soft.reopened == 1, "a parenthesis kept through it is no gloss left out");
        const std::vector<int32_t> han = {KAIKOU};
        check(soft.peek(han.data(), 1, 0) == 0, "... and its gloss is filled by the next window, as before");
        basalt::core::diagnostics().exp.erase("qc_lang_probe_pen");
        {   // --exp qc_lang_open_pen: the same for a parenthesis whose gloss's first pick is in the window
            const std::vector<int32_t> ww = {HAN, OPEN, KAIKOU};
            LangGuard hard(*m, 10.0f, true, answer.data(), answer.size());
            check(hard.peek(ww.data(), 3, 0) == 1 && hard.bias_at(ww.data(), 0, 1, {})[OPEN] == -10.0f, "a gloss left out: the parentheses take the strict penalty");
            basalt::core::diagnostics().exp["qc_lang_open_pen"] = 3.0;
            LangGuard o(*m, 10.0f, true, answer.data(), answer.size());
            check(o.peek(ww.data(), 3, 0) == 1 && o.bias_at(ww.data(), 0, 1, {})[OPEN] == -3.0f, "--exp qc_lang_open_pen sets it");
            o.advance(ww.data(), 0, 1);
            check(!o.take_redraw(OPEN) && o.unglossed == 0 && o.reopened == 1, "a parenthesis kept through it is no gloss left out");
            check(o.peek(ww.data(), 3, 2) == 2 && (o.row_kind(2) & 1u) == 0, "... and its first pick in Han is drawn again: the gloss is filled");
            o.bias_at(ww.data(), 2, 2, {});
            o.take_redraw(KO_B);
            check(o.filled == 1 && o.unglossed == 0, "(counted as a gloss filled)");
            basalt::core::diagnostics().exp.erase("qc_lang_open_pen");
        }
        basalt::core::diagnostics().exp["qc_lang_gloss_hold"] = 1.0;
        LangGuard h(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(h, {A, HAN, OPEN}) == -1 && h.probe_row() == -1 && h.tail_opener(100, 0) == 2, "with qc_lang_gloss_hold the parenthesis is held, not judged");
        basalt::core::diagnostics().exp.erase("qc_lang_gloss_hold");
    }
    {   // --exp qc_lang_paren=1: strict leaves the text inside a parenthesis as it is
        basalt::core::diagnostics().exp["qc_lang_paren"] = 1.0;
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(g, {HAN, OPEN, KAIKOU, CLOSE, KO_A}) == -1, "qc_lang_paren: a gloss in Han stays");
        check(peek(g, {HAN, OPEN, ZHONG, SPACE, GUO, CLOSE}) == -1 && peek(g, {HAN, SPACE, OPEN, ZHONGGUO, CLOSE}) == -1, "... of several characters, after a space too");
        check(peek(g, {HAN, OPEN, ZH_HALF1, ZH_HALF2, CLOSE}) == -1, "... and one spelled in byte pieces");
        check(peek(g, {HAN, OPEN, NO, KO_B, ZHONG, RU, CLOSE}) == -1, "kana, Han after Hangul and another script inside it stay too");
        check(peek(g, {A, OPEN, ZHONG, CLOSE}) == -1, "a parenthesis after other text is one too");
        check(peek(g, {HAN, OPEN, CLOSE}) == -1, "(an empty one is left as it is)");
        check(peek(g, {HAN, ZHONG}) == 1 && peek(g, {A, SPACE, KAIKOU}) == 2 && peek(g, {HAN, NO}) == 1, "Han and kana outside a parenthesis are penalized as before");
        check(peek(g, {HAN, OPEN, ZHONG, CLOSE, GUO}) == 4, "... after it closed too");
        check(peek(g, {HAN, OPEN, ZHONG, NL, GUO}) == 4, "a line break ends an unclosed one");
        check(peek(g, {HAN, OPEN, OPEN, ZHONG, CLOSE, GUO, CLOSE, GUO}) == 7, "a parenthesis inside one is counted");
        const std::vector<int32_t> w = {HAN, ZHONG};
        check(g.peek(w.data(), 2, 0) == 1 && g.bias_at(w.data(), 0, 1, {})[OPEN] == 0.0f && g.bias_at(w.data(), 0, 1, {})[ZHONG] < -5.0f,
              "the redraw of Han right after Hangul may open a parenthesis");
        g.advance(w.data(), 0, 1);
        g.take_redraw(OPEN);
        check(peek(g, {ZHONG, CLOSE}) == -1 && g.unglossed == 0 && g.filled == 0, "... and the Han then goes into it");
        basalt::core::diagnostics().exp["qc_lang_paren_len"] = 3.0;
        LangGuard s(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(s, {HAN, OPEN, ZHONG, GUO, ZHONG, GUO}) == 5, "--exp qc_lang_paren_len: an unclosed one ends after that many characters");
        basalt::core::diagnostics().exp.erase("qc_lang_paren_len");
        LangGuard th(*m, 10.0f, true, thinking.data(), thinking.size());
        check(peek(th, {HAN, ZHONGGUO}) == -1, "(the thinking is left alone as before)");
        LangGuard l(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(l, {HAN, ZHONGGUO}) == 1 && peek(l, {HAN, OPEN, KAIKOU, CLOSE}) == -1, "(lenient is as before)");
        basalt::core::diagnostics().exp.erase("qc_lang_paren");
        LangGuard off(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(off, {HAN, OPEN, KAIKOU, CLOSE}) == 1, "off by default: a gloss in Han is left out");
        const std::vector<int32_t> w2 = {HAN, ZHONG};
        check(off.peek(w2.data(), 2, 0) == 1 && off.bias_at(w2.data(), 0, 1, {})[OPEN] < -5.0f, "... and Han's place right after Hangul takes no parenthesis");
    }
    {   // (qc_lang_args): a tool call's text arguments, judged as the answer is
        basalt::core::diagnostics().exp["qc_lang_paren"] = 1.0;
        const std::vector<int32_t> doc = {CALL, NL, FN_WRITE, PA_PATH, P_HTML, PA_END, PA_CONTENT};
        const std::vector<int32_t> code = {CALL, NL, FN_WRITE, PA_PATH, P_PY, PA_END, PA_CONTENT};
        const std::vector<int32_t> nopath = {CALL, NL, FN_WRITE, PA_CONTENT};
        const auto cat = [](std::vector<int32_t> a, const std::vector<int32_t>& b) { a.insert(a.end(), b.begin(), b.end()); return a; };
        const int d = (int) doc.size(), k = (int) code.size(), np = (int) nopath.size();
        LangGuard off(*m, 10.0f, true, answer.data(), answer.size());
        check(peek(off, cat(doc, {HAN, ZHONG})) == -1, "args: off by default, a tool call is left alone as before");
        LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
        check(peek(g, cat(doc, {HAN, ZHONG})) == d + 1, "args: a document's content, Han right after Hangul is penalized");
        check(peek(g, cat(doc, {A, SPACE, ZHONG})) == d + 2 && peek(g, cat(doc, {HAN, NO})) == d + 1,
              "args: ... any Han or kana outside a parenthesis, as in the answer");
        check(peek(g, cat(doc, {HAN, OPEN, KAIKOU, CLOSE})) == -1, "args: ... a gloss in a parenthesis is left alone (qc_lang_paren)");
        check(peek(g, cat(doc, {HAN, SPECIAL})) == d + 1, "args: ... English glued to Hangul is penalized");
        check(peek(g, {CALL, NL, FN_RMATCH, PA_PATH, P_HTML, PA_END, PA_MATCH, HAN, ZHONG}) == -1,
              "args: replace_match's match copies the file: left alone");
        check(peek(g, {CALL, NL, FN_RMATCH, PA_PATH, P_HTML, PA_END, PA_MATCH, HAN, ZHONG, PA_END, PA_REPL, HAN, ZHONG}) == 12,
              "args: ... its replacement is judged");
        check(peek(g, {CALL, NL, FN_RMATCH, PA_PATH, P_HTML, PA_END, PA_REPL, A, PA_END1, PA_END2, PA_MATCH, HAN, ZHONG}) == -1 &&
                  peek(g, {CALL, NL, FN_RMATCH, PA_PATH, P_HTML, PA_END, PA_MATCH, A, PA_END1, PA_END2, PA_REPL, HAN, ZHONG}) == 12,
              "args: a value's end split over two tokens");
        check(peek(g, {CALL, NL, FN_BASH, PA_CMD, HAN, ZHONG}) == -1, "args: a command is left alone");
        check(peek(g, cat(code, {A, SPACE, ZHONG})) == -1 && peek(g, cat(code, {HAN, SPECIAL})) == -1,
              "args: a code file, Han after a space and English after Hangul are left alone");
        check(peek(g, cat(code, {HAN, ZHONG})) == k + 1 && peek(g, cat(code, {A, HAN_ZHONG})) == k + 1 && peek(g, cat(code, {HAN, NO})) == k + 1,
              "args: ... Han or kana right after Hangul is penalized");
        check(peek(g, cat(code, {HAN, OPEN, ZHONG, CLOSE})) == -1, "args: ... and left alone in a parenthesis");
        check(peek(g, cat(nopath, {A, SPACE, ZHONG})) == np + 2 && peek(g, cat(nopath, {HAN, ZHONG})) == np + 1,
              "args: no path yet, the document's rule (as the answer)");
        check(peek(g, cat(doc, {HAN, PA_END, NL, UNCALL, HAN, ZHONG})) == d + 5, "args: the answer after the call is judged as before");
        std::vector<int32_t> rep = doc;
        for (int i = 0; i < 20; ++i) { rep.push_back(HAN); rep.push_back(A); }
        check(peek(g, rep) > d, "args: a repetition in a document's argument is broken");
        std::vector<int32_t> rep_code = code;
        for (int i = 0; i < 20; ++i) { rep_code.push_back(HAN); rep_code.push_back(A); }
        check(peek(g, rep_code) == -1, "args: ... in a code file's left alone (data repeats)");
        {   // the third repetition of an answer ends it, but not inside a tool call's argument
            LangGuard q(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            q.set_end(ZI);
            for (int round = 0; round < 3; ++round) {
                std::vector<int32_t> r = round < 2 ? std::vector<int32_t>{} : doc;
                for (int i = 0; i < 20; ++i) { r.push_back(HAN); r.push_back(A); }
                const int row = q.peek(r.data(), (int) r.size(), 0);
                const float end_bias = row >= 0 ? q.bias_at(r.data(), 0, row, {})[ZI] : -1.0f;
                if (round == 2) check(row > d && end_bias > -1000.0f, "args: ... the third repetition is drawn again, the reply not ended");
                if (row >= 0) { q.advance(r.data(), 0, row); q.take_redraw(KO_B); q.advance(NL); }
                if (round == 1) q.advance(NL);
            }
        }
        std::vector<int32_t> ans = {HAN};
        for (int i = 0; i < 20; ++i) { ans.push_back(HAN); ans.push_back(A); }
        check(peek(g, ans) > 0, "(... in the answer it is broken)");
        const std::vector<int32_t> w = cat(doc, {HAN, ZHONG});
        check(g.peek(w.data(), (int) w.size(), 0) == d + 1 && g.bias_at(w.data(), 0, d + 1, {})[ZHONG] < -5.0f &&
                  g.bias_at(w.data(), 0, d + 1, {})[KO_B] == 0.0f,
              "args: the redraw takes Hangul in Han's place");
        g.advance(w.data(), 0, d + 1);
        g.take_redraw(KO_B);
        check(g.in_args == 1 && g.redraws == 1, "args: the redraw is counted as one in the arguments");
        LangGuard l(*m, 5.0f, false, answer.data(), answer.size(), false, 1);
        check(peek(l, cat(doc, {HAN, ZHONGGUO})) == -1, "args: lenient leaves tool calls alone");
        basalt::core::diagnostics().exp["qc_lang_args"] = 1.0;
        LangGuard e(*m, 10.0f, true, answer.data(), answer.size());
        LangGuard r0(*m, 10.0f, true, answer.data(), answer.size(), false, 0);
        check(peek(e, cat(doc, {HAN, ZHONG})) == d + 1 && peek(r0, cat(doc, {HAN, ZHONG})) == -1,
              "args: --exp qc_lang_args=1 turns it on, a request's lang_args=0 off");
        basalt::core::diagnostics().exp.erase("qc_lang_args");
        basalt::core::diagnostics().exp.erase("qc_lang_paren");
    }
    {   // (qc_lang_paren_glue, qc_lang_hyphen, qc_lang_bash): the holes the guard left (2026-12-15)
        const std::vector<int32_t> code = {CALL, NL, FN_WRITE, PA_PATH, P_PY, PA_END, PA_CONTENT};
        const auto cat = [](std::vector<int32_t> a, const std::vector<int32_t>& b) { a.insert(a.end(), b.begin(), b.end()); return a; };
        const int k = (int) code.size();
        auto& exp = basalt::core::diagnostics().exp;
        exp["qc_lang_paren"] = 1.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, {HAN, OPEN, KO_B, ZHONG, CLOSE}) == -1 && peek(g, cat(code, {OPEN, QUOTE, HAN, ZHONG})) == -1 &&
                      peek(g, {HAN, HY, SPECIAL, KO_B}) == -1 && peek(g, {CALL, NL, FN_BASH, PA_CMD, HAN, ZHONG}) == -1,
                  "holes: off by default, all three as before");
        }
        exp["qc_lang_paren_glue"] = 1.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, {HAN, OPEN, KO_B, ZHONG, CLOSE}) == 3, "paren_glue: Han right after Hangul inside a parenthesis is penalized");
            check(peek(g, {HAN, OPEN, KO_B, NO, CLOSE}) == 3 && peek(g, {HAN, OPEN, A, HAN_ZHONG, CLOSE}) == 3,
                  "paren_glue: ... kana, and a token that glues Han to Hangul itself");
            check(peek(g, {HAN, OPEN, KO_B, SPECIAL, CLOSE}) == 3, "paren_glue: ... English glued to Hangul too");
            check(peek(g, {HAN, OPEN, KAIKOU, CLOSE}) == -1 && peek(g, {HAN, OPEN, ZHONG, SPACE, GUO, CLOSE}) == -1 &&
                      peek(g, {HAN, OPEN, ZH_HALF1, ZH_HALF2, CLOSE}) == -1,
                  "paren_glue: a gloss stays (its parenthesis stands between the word and the Han)");
            check(peek(g, {HAN, OPEN, KO_B, SPACE, ZHONG, CLOSE}) == -1 && peek(g, {A, OPEN, ZHONG, CLOSE}) == -1,
                  "paren_glue: Han after a space or Latin inside one stays");
            check(peek(g, cat(code, {OPEN, QUOTE, HAN, ZHONG})) == k + 3, "paren_glue: a code file's call string, Han glued to Hangul");
            check(peek(g, cat(code, {HAN, OPEN, ZHONG, CLOSE})) == -1 && peek(g, cat(code, {OPEN, A, SPACE, ZHONG})) == -1,
                  "paren_glue: ... a gloss and Han after a space stay");
            LangGuard l(*m, 5.0f, false, answer.data(), answer.size());
            check(peek(l, {HAN, OPEN, KAIKOU, CLOSE}) == -1, "(paren_glue: lenient as before)");
        }
        exp.erase("qc_lang_paren_glue");
        exp["qc_lang_hyphen"] = 1.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, {HAN, HY, SPECIAL, KO_B}) == 2, "hyphen: English after Hangul and a hyphen is glued");
            check(peek(g, {HAN, HY_FOUND, KO_B}) == 1, "hyphen: ... the hyphen in the English token itself");
            check(peek(g, {HAN, OPEN, KO_B, HY, SPECIAL, CLOSE}) == 4, "hyphen: ... inside a parenthesis too");
            check(peek(g, {HAN, HY, KO_B}) == -1 && peek(g, {HAN, HY, KM, KO_B}) == -1 && peek(g, {A, HY, SPECIAL, KO_B}) == -1 &&
                      peek(g, {HAN, SPACE, HY, SPECIAL, KO_B}) == -1,
                  "hyphen: Hangul, a unit, Latin before it or a space between stay");
            check(peek(g, {HAN, TICK, HY, SPECIAL, TICK}) == -1, "hyphen: inline code stays");
            check(peek(g, cat(code, {HAN, HY, SPECIAL, KO_B})) == -1, "hyphen=1: a code file's text is left as before");
            const std::vector<int32_t> w = {HAN, HY, SPECIAL};
            check(g.peek(w.data(), 3, 0) == 2 && g.bias_at(w.data(), 0, 2, {})[SPECIAL] < -5.0f && g.bias_at(w.data(), 0, 2, {})[KO_B] == 0.0f,
                  "hyphen: the redraw takes Hangul in the English word's place");
        }
        exp["qc_lang_hyphen"] = 2.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, cat(code, {HAN, HY, SPECIAL, KO_B})) == k + 2 && peek(g, cat(code, {HAN, HY_FOUND, KO_B})) == k + 1,
                  "hyphen=2: a code file's comment or string too");
            check(peek(g, cat(code, {HAN, SPECIAL, KO_B})) == -1, "hyphen=2: ... English glued with no hyphen stays there, as before");
        }
        exp.erase("qc_lang_hyphen");
        exp["qc_lang_bash"] = 1.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, {CALL, NL, FN_BASH, PA_CMD, HAN, ZHONG}) == 5 && peek(g, {CALL, NL, FN_BASH, PA_CMD, HAN, NO}) == 5,
                  "bash: a command's Han or kana right after Hangul is penalized");
            check(peek(g, {CALL, NL, FN_BASH, PA_CMD, A, SPACE, ZHONG}) == -1 && peek(g, {CALL, NL, FN_BASH, PA_CMD, HAN, SPECIAL}) == -1,
                  "bash: ... as a code file's text: Han after a space and English stay");
            LangGuard r0(*m, 10.0f, true, answer.data(), answer.size(), false, 0);
            check(peek(r0, {CALL, NL, FN_BASH, PA_CMD, HAN, ZHONG}) == -1, "bash: needs qc_lang_args (lang_args=0: off)");
        }
        exp["qc_lang_paren_glue"] = 1.0;
        {   // a command's call string: M("digest", "…켜져 있지만允许的 …") (a case seen in real output)
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, {CALL, NL, FN_BASH, PA_CMD, OPEN, QUOTE, HAN, ZHONG}) == 7,
                  "bash + paren_glue: Han glued to Hangul in a call's string inside a command");
            check(peek(g, {CALL, NL, FN_BASH, PA_CMD, OPEN, QUOTE, HAN, SPACE, ZHONG}) == -1,
                  "bash + paren_glue: ... after a space it stays (code)");
        }
        exp.erase("qc_lang_paren_glue");
        exp.erase("qc_lang_bash");
        exp.erase("qc_lang_paren");
    }
    {   // qwen4 custom (qc_lang_latin): a word of another language in marked Latin letters, written after Hangul (2026-12-18)
        auto& exp = basalt::core::diagnostics().exp;
        exp["qc_lang_paren"] = 1.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
            check(peek(g, {HAN, SP_DOGRU, KO_B}) == -1 && peek(g, {HAN, GUCLU, KO_B}) == -1, "latin: off by default");
        }
        exp["qc_lang_latin"] = 1.0;
        {
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size());
            check(peek(g, {HAN, SP_DOGRU, KO_B}) == 1 && peek(g, {HAN, SP_MODELE, KO_B}) == 1,
                  "latin: a lower-case word with a marked letter after Hangul and a space is penalized");
            check(peek(g, {HAN, SPACE, GUCLU, KO_B}) == 2 && peek(g, {HAN, SPACE, SPACE, GUCLU, KO_B}) == 3 && peek(g, {HAN, GUCLU, KO_B}) == 1,
                  "latin: ... the space picked before it, or none");
            check(peek(g, {HAN, SPACE, DO, GRU, KO_B}) == 2, "latin: the mark in a later piece: from the word's start");
            check(peek(g, {HAN, SP_MA, KO_B}) == -1 && peek(g, {HAN, SP_ZURICH, KO_B}) == -1,
                  "latin: a romanization's macron and a name stay");
            check(peek(g, {HAN, SP_MA, HAN, SP_BU, KO_B}) == -1 && peek(g, {HAN, SP_MA, HAN, SP_W, EN_GRAVE, OPEN}) == -1 &&
                      peek(g, {HAN, SP_MA, HAN, SP_GI, KO_B}) == 3,
                  "latin: after a romanization's letter a pinyin syllable with its tone stays, in pieces too; a word that is none does not");
            check(peek(g, {HAN, SP_BU, KO_B}) == 1 && peek(g, {HAN, SP_W, EN_GRAVE, OPEN}) == 1,
                  "latin: ... in a reply with no romanization so far it is another language's word (\"자기 chú의\")");
            check(peek(g, {HAN, STARS, GUCLU, STARS}) == -1 && peek(g, {HAN, OPEN, GUCLU, CLOSE}) == -1 &&
                      peek(g, {HAN, TICK, GUCLU, TICK}) == -1 && peek(g, {A, SPACE, GUCLU, KO_B}) == -1,
                  "latin: in bold, a parenthesis, inline code or after Latin it stays");
            const std::vector<int32_t> row = {HAN, SP_DOGRU};
            const std::vector<float> none;
            const std::vector<float>& rb = g.bias_at(row.data(), 0, 1, none);
            check(rb[SP_DOGRU] < 0.0f && rb[SP_MODELE] < 0.0f && rb[KO_B] == 0.0f && rb[SP_KO] == 0.0f,
                  "latin: the redraw takes Hangul in the word's place");
            LangGuard l(*m, 5.0f, false, answer.data(), answer.size());
            check(peek(l, {HAN, SP_DOGRU, KO_B}) == -1, "latin: lenient leaves it alone");
            LangGuard o(*m, 10.0f, true, answer.data(), answer.size(), true);
            check(peek(o, {HAN, SP_DOGRU, KO_B}) == -1, "latin: a request about another script leaves it alone");
            LangGuard r0(*m, 10.0f, true, answer.data(), answer.size(), false, -1, 0);
            check(peek(r0, {HAN, SP_DOGRU, KO_B}) == -1, "latin: a request's lang_latin=0 turns it off");
            exp.erase("qc_lang_latin");
            LangGuard r1(*m, 10.0f, true, answer.data(), answer.size(), false, -1, 1);
            check(peek(r1, {HAN, SP_DOGRU, KO_B}) == 1, "latin: ... and lang_latin=1 on, without the option");
        }
        exp.erase("qc_lang_latin");
        exp.erase("qc_lang_paren");
    }
    {   // qc_hex_guard: a hex value in code is not broken off with a word
        auto cat = [](std::vector<int32_t> a, const std::vector<int32_t>& b) { a.insert(a.end(), b.begin(), b.end()); return a; };
        const std::vector<int32_t> ffa = {ZEROX, XFF, A};                  // 0xffa
        const std::vector<int32_t> c4bda = {ZEROX, XC, D4, HB, HDA};       // 0xc4bda
        LangGuard off(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(off, cat({FENCE, NL}, cat(ffa, {SP_MARTIAL}))) == -1, "hex: off by default");
        basalt::core::diagnostics().exp["qc_hex_guard"] = 1.0;
        for (const bool strict : {false, true}) {
            LangGuard g(*m, 5.0f, strict, answer.data(), answer.size());
            const std::string mode = strict ? "hex, strict: " : "hex, lenient: ";
            const auto code = [&](const std::vector<int32_t>& v) { return peek(g, cat({FENCE, NL}, v)); };
            check(code(cat(ffa, {SP_MARTIAL})) == 5, (mode + "\"0xffa martial\" in a code block").c_str());
            check(code(cat(c4bda, {SP_D})) == 7, (mode + "\"0xc4bda d\": five digits, one letter").c_str());
            check(code({ZEROX, XFF, A, LOOD}) == 5 && code({ZEROX, XFF, A, V_R}) == 5, (mode + "\"0xffalood\", \"0xffaV\": letters that are no digits").c_str());
            check(code(cat(ffa, {D9, D4, HB})) == -1 && code(cat(ffa, {AB, A})) == -1 && code(cat(ffa, {COMMA, SP_MARTIAL})) == -1,
                  (mode + "digits go on, a sign ends the value: left alone").c_str());
            check(code(cat(ffa, {SP_ELSE})) == -1 && code(cat(ffa, {SP_IN})) == -1, (mode + "a keyword after a value is left alone").c_str());
            check(code({ZEROX, XFFF, SUF_U}) == -1 && code({ZEROX, XFFF, SUF_UL}) == -1, (mode + "a literal's suffix is left alone").c_str());
            check(code(cat(ffa, {EACE, SP_MARTIAL})) == -1, (mode + "seven digits are none of its lengths").c_str());
            check(code({ZEROX, XFF, SP_MARTIAL}) == -1 && code({ZEROX, XFF, A, A, SP_MARTIAL}) == -1 && code(cat(c4bda, {A, SP_MARTIAL})) == -1,
                  (mode + "two, four and six digits are left alone").c_str());
            check(code({ZEROX, XFF, D9, SP_MARTIAL}) == -1 && code({ZEROX, XC, D4, D7, SP_MARTIAL}) == -1, (mode + "a value that ends in a digit is left alone").c_str());
            check(code({D9, ZEROX, XFF, A, SP_MARTIAL}) == -1 && code({A, ZEROX, XFF, A, SP_MARTIAL}) == -1, (mode + "a \"0x\" inside a word or a number starts no value").c_str());
            check(code(cat({SLASHES, SPACE}, cat(ffa, {SP_MARTIAL}))) == -1 && code(cat({HASH_SP}, cat(ffa, {SP_MARTIAL}))) == -1 &&
                      code(cat({BLK, NL}, cat(ffa, {SP_MARTIAL}))) == -1,
                  (mode + "a comment is left alone (//, #, a block over lines)").c_str());
            check(code(cat({SLASHES, A, NL}, cat(ffa, {SP_MARTIAL}))) == 8 && code(cat({BLK, A, BLK_END}, cat(ffa, {SP_MARTIAL}))) == 8 &&
                      code(cat({DECR}, cat(ffa, {SP_MARTIAL}))) == 6 && code(cat({HTML_CMT}, cat(ffa, {SP_MARTIAL}))) == -1 && code(cat({STR_IMG}, cat(ffa, {SP_MARTIAL}))) == 6 && code(cat({STR_BLK}, cat(ffa, {SP_MARTIAL}))) == 6,
                  (mode + "... and code after it is judged, \"image/*\" and '/*' in a string and \"!--a\" open none, \"<!--\" does").c_str());
            check(peek(g, cat(ffa, {SP_MARTIAL})) == -1 && peek(g, cat({FENCE, NL, A, NL, FENCE, NL}, cat(ffa, {SP_MARTIAL}))) == -1,
                  (mode + "outside a code block (before one, after one) it is left alone").c_str());
            check(peek(g, cat({CALL, NL, FN_WRITE, PA_PATH, P_JS, PA_END, PA_CONTENT}, cat(ffa, {SP_MARTIAL}))) == 10 &&
                      peek(g, cat({CALL, NL, FN_WRITE, PA_PATH, P_HTML, PA_END, PA_CONTENT}, cat(ffa, {SP_MARTIAL}))) == 10,
                  (mode + "a tool call's argument (.js, .html) is judged").c_str());
            check(peek(g, cat({CALL, NL, FN_WRITE, PA_PATH, P_MD, PA_END, PA_CONTENT}, cat(ffa, {SP_MARTIAL}))) == -1,
                  (mode + "... a text file's is left alone").c_str());
            check(peek(g, cat({CALL, NL, FN_WRITE, PA_PATH, P_JS, PA_END, PA_CONTENT}, cat({BLK, A, PA_END, UNCALL, FENCE, NL}, cat(ffa, {SP_MARTIAL})))) == 16,
                  (mode + "... and a comment left open there does not reach the answer").c_str());
            check(peek(g, cat({THINK, FENCE, NL}, cat(ffa, {SP_MARTIAL}))) == 6, (mode + "a code block in the thinking too").c_str());
            // a space inside the value: the same letters without it, at any length before six
            const auto joined = [&](const std::vector<int32_t>& v) {
                const std::vector<int32_t> w = cat({FENCE, NL}, v);
                const int row = g.peek(w.data(), (int) w.size(), 0);
                if (row != (int) w.size() - 1) return -1;
                return (int) LangGuard::best(std::vector<float>((size_t) N, 0.0f), g.bias_at(w.data(), 0, row, {}));
            };
            check(joined(cat(c4bda, {SP_D})) == HD, (mode + "\"0xc4bda d\" becomes \"0xc4bdad\"").c_str());
            check(joined({ZEROX, XFF, SP_A}) == A && joined({ZEROX, XFF, A, A, SP_D}) == HD && joined({ZEROX, XFF, SP_EACE}) == EACE &&
                      joined({ZEROX, XFF, A, A, SP_EACE}) == EACE,
                  (mode + "after two and four digits too, to six digits or eight").c_str());
            {
                const std::vector<int32_t> w = cat({FENCE, NL}, cat(ffa, {SP_EACE}));
                const std::vector<float> bias = g.bias_at(w.data(), 0, g.peek(w.data(), (int) w.size(), 0), {});
                check(bias[SP_EACE] <= -1000.0f && bias[EACE] == 0.0f && bias[D7] == 0.0f, (mode + "seven digits are no value: the likeliest token instead").c_str());
            }
            check(code({ZEROX, XFF, D9, SP_A}) == -1 && code(cat(c4bda, {A, SP_A})) == -1 && code({ZEROX, XFF, COMMA, SP_A}) == -1 &&
                      code(cat({SLASHES}, {ZEROX, XFF, SP_A})) == -1 && code({ZEROX, XFF, SP_DEF}) == -1,
                  (mode + "after a digit, a whole value, a sign, in a comment and before another word it is left alone").c_str());
            // a value in a program's place: a word after a space is drawn again at 1 to 5 digits of any end
            check(code({LBR, ZEROX, XA166, SP_MARTIAL}) == 5 && code({COMMA, SPACE, ZEROX, X21, SP_MAP}) == 6 && code({COLON, ZEROX, XD, SP_MARTIAL}) == 5 &&
                      code({OPEN, ZEROX, XA, SP_MAP}) == 5 && code({EQ_SP, ZEROX, X21, SP_MAP}) == 5 && code({LBR, ZEROX, X21, SP_KO}) == 5,
                  (mode + "\"[0xA166 martial\", \"0x21 map\", \"0xD martial\", \"0xa map\" after a sign").c_str());
            check(code({LBR, NL, SPACE, SPACE, ZEROX, XA166, SP_MARTIAL}) == 8 && code({COMMA, COMMENT_HASH, NL, ZEROX, XA166, SP_MARTIAL}) == 7,
                  (mode + "... on the next line too, a comment between them").c_str());
            check(code({LBR, ZEROX, X21, SP_ELSE}) == -1 && code({EQ_SP, ZEROX, X21, SQL_ORDER}) == -1 && code({LBR, ZEROX, X21, COMMA, SP_MAP}) == -1,
                  (mode + "... not a keyword (SQL's too), not after a sign").c_str());
            check(code({ZEROX, X21, SP_MAP}) == -1 && code({A, SPACE, ZEROX, X21, SP_MAP}) == -1 && code({RET, ZEROX, X21, SP_MAP}) == -1,
                  (mode + "a value after a word is left alone (\"a 0x21 map\")").c_str());
            check(code({OPEN, QUOTE, COLON, ZEROX, X21, SP_MAP, QUOTE, COMMA, ZEROX, X21, SP_MAP}) == 12,
                  (mode + "in a string it is left alone, after it judged").c_str());
            check(code({EQ, ZEROX, X21, SP_MAP}) == -1 && peek(g, {FENCE, BASH, NL, LBR, ZEROX, X21, SP_MAP}) == -1 && peek(g, {FENCE, JS, NL, LBR, ZEROX, X21, SP_MAP}) == 6 &&
                      peek(g, {FENCE, BASH, NL, EQ, ZEROX, X21, SP_MAP}) == -1 && peek(g, {FENCE, JS, NL, EQ, ZEROX, X21, SP_MAP}) == 6,
                  (mode + "\"bs=0x21 map\" is left alone in a bash block and one without a language, judged in a js block").c_str());
            check(peek(g, {CALL, NL, FN_BASH, PA_CMD, LBR, ZEROX, X21, SP_MAP}) == -1 &&
                      peek(g, {CALL, NL, FN_WRITE, PA_PATH, P_SH, PA_END, PA_CONTENT, LBR, ZEROX, X21, SP_MAP}) == -1 &&
                      peek(g, {CALL, NL, FN_WRITE, PA_PATH, P_JS, PA_END, PA_CONTENT, LBR, ZEROX, X21, SP_MAP}) == 10,
                  (mode + "a command and a .sh file are left alone, a .js file is judged").c_str());
            check(peek(g, {CALL, NL, FN_BASH, PA_CMD, EQ, ZEROX, X21, SP_MAP}) == -1 &&
                      peek(g, {CALL, NL, FN_WRITE, PA_PATH, P_SH, PA_END, PA_CONTENT, EQ, ZEROX, X21, SP_MAP}) == -1 &&
                      peek(g, {CALL, NL, FN_WRITE, PA_PATH, P_JS, PA_END, PA_CONTENT, EQ, ZEROX, X21, SP_MAP}) == 10,
                  (mode + "... \"bs=0x21 map\" too").c_str());
            check(joined({LBR, ZEROX, X21, SP_EACE}) == EACE && joined({LBR, ZEROX, XA166, SP_A}) == A,
                  (mode + "hex letters after a digit and a space are joined as well").c_str());
            // the redraw: any token but the words; then the context goes on from the value
            const std::vector<int32_t> w = cat({FENCE, NL}, cat(ffa, {SP_MARTIAL}));
            const int row = g.peek(w.data(), (int) w.size(), 0);
            std::vector<float> user((size_t) N, 0.0f);
            user[D7] = 2.0f;
            const std::vector<float> bias = g.bias_at(w.data(), 0, row, user);
            check(bias[SP_MARTIAL] <= -1000.0f && bias[SP_D] <= -1000.0f && bias[LOOD] <= -1000.0f && bias[D7] == 2.0f && bias[HB] == 0.0f &&
                      bias[COMMA] == 0.0f && bias[SP_ELSE] == 0.0f && bias[SUF_U] == 0.0f,
                  (mode + "the redraw leaves the words out and keeps the request's bias").c_str());
            check(((g.row_kind(row) >> 9) & 1) == 1, (mode + "the trace names the row").c_str());
            g.advance(w.data(), 0, row);
            check(!g.take_redraw(D7) && g.hexes == 1 && g.redraws == 1 && g.kept == 0 && g.released == 0, (mode + "the redraw is counted, nothing freed").c_str());
            check(peek(g, {HB, HDA, COMMA}) == -1 && peek(g, {HB, SP_MARTIAL}) == 1, (mode + "the value goes on: 0xffa7b, judged again at five digits").c_str());
            // a window that starts in the middle of a value
            LangGuard h(*m, 5.0f, strict, answer.data(), answer.size());
            for (const int32_t t : cat({FENCE, NL}, ffa)) h.advance(t);
            check(peek(h, {SP_MARTIAL}) == 0 && peek(h, {D9, SP_MARTIAL}) == -1, (mode + "a value over two windows").c_str());
        }
        {   // args on: the judged argument's context and the value's go together
            LangGuard g(*m, 10.0f, true, answer.data(), answer.size(), false, 1);
            check(peek(g, cat({CALL, NL, FN_WRITE, PA_PATH, P_JS, PA_END, PA_CONTENT}, cat(ffa, {SP_MARTIAL}))) == 10 &&
                      peek(g, cat({CALL, NL, FN_WRITE, PA_PATH, P_MD, PA_END, PA_CONTENT}, cat(ffa, {SP_MARTIAL}))) == -1 &&
                      peek(g, {CALL, NL, FN_WRITE, PA_PATH, P_HTML, PA_END, PA_CONTENT, HAN, ZHONG}) == 8,
                  "hex, with qc_lang_args: a code file's value is judged, a text's not, a document's Han as before");
            LangGuard n(*m, 10.0f, true, answer.data(), answer.size(), false, 0);
            check(peek(n, {CALL, NL, FN_WRITE, PA_PATH, P_HTML, PA_END, PA_CONTENT, HAN, ZHONG}) == -1,
                  "hex, without it: the call's language is left alone as before");
        }
        basalt::core::diagnostics().exp["qc_hex_guard"] = 2.0;
        LangGuard all(*m, 5.0f, false, answer.data(), answer.size());
        check(peek(all, cat(ffa, {SP_MARTIAL})) == 3 && peek(all, cat({SLASHES}, cat(ffa, {SP_MARTIAL}))) == -1, "hex: 2 judges text outside code too, comments aside");
        basalt::core::diagnostics().exp.erase("qc_hex_guard");
    }
    std::remove(probe_path.c_str());
    std::printf("%s\n", failures == 0 ? "lang_guard: all passed" : "lang_guard: FAILED");
    return failures == 0 ? 0 : 1;
}
