// tests/program/lang_guard_replay.cpp - replays replies a server wrote (token ids) through the language
// guard, without a GPU, and prints every pick the guard would penalize. Two runs with different --exp values show what an
// option changes on real text (where the guard would draw again; the picks after one are the original reply's).
//
//   lang_guard_replay VOCAB_JSON TOKEN_TYPE_JSON N_VOCAB INPUT [k=v,k=v...]
//
// VOCAB_JSON and TOKEN_TYPE_JSON are the pack's tokenizer/vocab.json and tokenizer/token_type.json. INPUT holds one reply
// per line: "ID STRICT THINKING ARGS N T1 ... TN" (STRICT 1 strict / 0 lenient; THINKING 1: the reply starts inside the
// thinking; ARGS: the request's lang_args). Output: "ID ROW TOKEN" per penalized pick.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "basalt/core/diag.hpp"
#include "basalt/program/grammar/guard.hpp"
#include "basalt/program/grammar/tool_form.hpp"
#include "program/serve/lang_guard.hpp"

using basalt::program::serve::LangGuard;
using basalt::program::serve::LangMask;

namespace {
std::string slurp(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: lang_guard_replay VOCAB_JSON TOKEN_TYPE_JSON N_VOCAB INPUT [k=v,...]\n");
        return 2;
    }
    if (argc > 5) {   // the --exp values, as the server's
        std::stringstream ss(argv[5]);
        std::string kv;
        while (std::getline(ss, kv, ',')) {
            const size_t eq = kv.find('=');
            if (eq != std::string::npos) basalt::core::diagnostics().exp[kv.substr(0, eq)] = std::atof(kv.c_str() + eq + 1);
        }
    }
    {   // the Qwen tool-call form (include/basalt/program/qwen_forms.hpp): its control tokens keep their text
        basalt::program::grammar::ToolForm f;
        f.call_open = "<tool_call>\n";
        f.call_close = "\n</tool_call>";
        f.fn_open = "<function=";
        f.fn_mid = ">\n";
        f.fn_close = "</function>";
        f.param_open = "<parameter=";
        f.param_mid_text = f.param_mid_value = ">\n";
        f.param_close = "\n</parameter>\n";
        f.text_end = "</parameter>";
        f.trigger = f.call_open + f.fn_open;
        basalt::program::grammar::set_tool_form(f);
    }
    const std::string vj = slurp(argv[1]), tj = slurp(argv[2]);
    basalt::program::grammar::PackVocab pv;
    std::string err;
    if (!basalt::program::grammar::vocab_from_pack(vj, tj, (size_t) std::atoll(argv[3]), {}, pv, err)) {
        std::fprintf(stderr, "vocab: %s\n", err.c_str());
        return 1;
    }
    const LangMask* m = basalt::program::serve::lang_mask(pv);
    if (m == nullptr) {
        std::fprintf(stderr, "no language mask\n");
        return 1;
    }
    std::ifstream in(argv[4]);
    std::string line;
    long replies = 0, picks = 0, hits = 0;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string id;
        int strict = 0, thinking = 0, args = 0;
        size_t n = 0;
        if (!(ls >> id >> strict >> thinking >> args >> n)) continue;
        std::vector<int32_t> out(n);
        for (size_t i = 0; i < n; ++i) ls >> out[i];
        // the prompt's end: the thinking opened, or opened and closed
        std::vector<int64_t> ctx = {m->think_open};
        if (!thinking) ctx.push_back(m->think_close);
        LangGuard g(*m, basalt::program::serve::lang_delta_default(strict != 0), strict != 0, ctx.data(), ctx.size(), false,
                    args);
        for (size_t i = 0; i < n; ++i) {
            if (g.would_penalize(out[i])) {
                std::printf("%s %zu %d\n", id.c_str(), i, out[i]);
                ++hits;
            }
            g.advance(out[i]);
        }
        ++replies;
        picks += (long) n;
    }
    std::fprintf(stderr, "replies %ld, picks %ld, penalized %ld\n", replies, picks, hits);
    return 0;
}
