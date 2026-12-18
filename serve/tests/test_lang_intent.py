"""The Korean answer's language guard (src/program/serve/lang_guard.hpp): its mode from the last user text. A request that asks for Chinese, Japanese or
Hanja gets the lenient mode (lang_strict=0); any other gets the strict one (lang_strict=1), including one that only names
the script or asks to leave it out."""
from __future__ import annotations

import unittest

from serve.engine.process import ProcessEngine

LENIENT = [
    "'학교'와 '선생'을 한자로 어떻게 쓰는지 알려 줘.",
    "다음 문장을 일본어로 번역해 줘.",
    "src/i18n/zh.json 파일에서 \"保存\" 문자열을 바꿔 줘.",
    "주요 용어에 한자 표기를 붙여 줘.",
    "Write a short self-introduction in Japanese.",
    # a particle or another word between the script and what to do with it
    "논어 학이편 첫 구절을 한자 원문으로 보여 주고 뜻을 풀이해 줘.",
    "쓰촨 요리 다섯 가지를 한자를 병기해서 소개해 줘.",
    "쓰촨 요리 이름을 한자와 함께 소개해 줘.",
    "주요 용어는 한자도 같이 적어 줘.",
    "사자성어 열 개를 한자를 붙여서 알려 줘.",
    "중국어로 된 에러 메시지를 해석해 줘.",
    "일본어 문장으로 예문 세 개 만들어 줘.",
    # text in several languages
    "여러 나라의 '감사합니다'를 열 개 언어로 표로 정리해 줘.",
    "인사말을 5개 언어로 알려 줘.",
    "이 문구를 여러 언어로 보여 줘.",
    "Say hello in ten languages.",
    # the Hanja itself asked for
    "'온고지신'의 한자를 한 글자씩 음과 뜻으로 풀어 주세요.",
    "온고지신의 한자가 뭐야?",
    "온고지신 한자 알려줘",
    "이 사자성어의 한자 뜻을 풀이해 줘",
    "내 이름 한자 좀 찾아줘",
    "'효'의 한자는 어떻게 생겼어?",
]
STRICT = [
    "Rust 소유권을 설명해 줘.",
    "동아시아 한자 문화권의 공통점을 설명해 줘.",
    "일본어 학습 앱 기능을 설계해 줘.",
    "중국어와 한국어 어순 차이를 설명해 줘.",
    "일본어를 배우는 순서를 알려 줘.",
    "중국어를 쓰는 사용자를 위한 i18n 설계를 알려 줘.",
    "일본어도 지원하는 앱 구조를 설계해 줘.",
    "여러 나라의 경제 정책을 비교해 줘.",
    "세 가지 언어의 타입 시스템을 비교해 줘.",
    "여러 언어를 지원하는 앱의 i18n 구조를 설계해 줘.",
    # asked to leave the script out
    "한자를 쓰지 말고 설명해 줘.",
    "한자 병기 없이 설명해 줘.",
    "한자 표기하지 말고 한글로만 써 줘.",
    "한자로 쓰지 마.",
    "한자와 함께 쓰지 마.",
    "한자는 빼고 뜻만 알려 줘.",
    "한자 없이 뜻을 알려 줘.",
    "한자를 알려 주지 말고 한글로만 설명해 줘.",
    "한자 문화권 나라들의 인사 예절을 알려 줘.",
]


def mode(text: str) -> str | None:
    keys = ProcessEngine.sampling_keys({"messages": [{"role": "user", "content": text}]})
    for k in keys.split():
        if k.startswith("lang_strict="):
            return k
    return None


OTHER = ["베트남 쌀국수 이름의 유래를 알려 줘.", "톨스토이 작품을 러시아어 제목과 함께 소개해 줘.", "'Nguyễn'은 어떻게 읽어?", "привет이 무슨 뜻이야?",
         "여러 나라의 인사말을 알려 줘.", "i18n 설정 예시를 보여 줘.", "Explain the Thai alphabet in Korean."]
NOT_OTHER = ["Rust 소유권을 설명해 줘.", "타이어 교체 방법을 알려 줘.", "국가의 성립 요건을 설명해 줘.", "로그 분석 도구를 만들어 줘."]


def other(text: str, **kw) -> bool:
    return "lang_other=1" in ProcessEngine.sampling_keys({"messages": [{"role": "user", "content": text}], **kw}).split()


class LangIntent(unittest.TestCase):
    def test_other_scripts(self):
        for text in OTHER:
            with self.subTest(text=text):
                self.assertTrue(other(text))
        for text in NOT_OTHER:
            with self.subTest(text=text):
                self.assertFalse(other(text))
        self.assertFalse(other(OTHER[0], lang_other=False))
        self.assertTrue(other(NOT_OTHER[0], lang_other=True))
        self.assertFalse(other(OTHER[0], hanja_filter=False))

    def test_lenient(self):
        for text in LENIENT:
            with self.subTest(text=text):
                self.assertEqual(mode(text), "lang_strict=0")

    def test_strict(self):
        for text in STRICT:
            with self.subTest(text=text):
                self.assertEqual(mode(text), "lang_strict=1")

    def test_request_fields_win(self):
        msgs = [{"role": "user", "content": "한자 병기 없이 설명해 줘."}]
        self.assertIn("lang_strict=0", ProcessEngine.sampling_keys({"messages": msgs, "lang_strict": False}))
        self.assertIn("lang=0", ProcessEngine.sampling_keys({"messages": msgs, "hanja_filter": False}))

    def test_lang_args(self):
        # "lang_args" passes to the engine as lang_args=0|1, absent leaves --exp qc_lang_args to decide
        msgs = [{"role": "user", "content": "세계관 문서를 써 줘."}]
        keys = lambda **kw: ProcessEngine.sampling_keys({"messages": msgs, **kw}).split()
        self.assertIn("lang_args=1", keys(lang_args=True))
        self.assertIn("lang_args=0", keys(lang_args=False))
        self.assertFalse(any(k.startswith("lang_args=") for k in keys()))
        self.assertFalse(any(k.startswith("lang_args=") for k in keys(lang_args="yes")))
        self.assertFalse(any(k.startswith("lang_args=") for k in keys(lang_args=True, hanja_filter=False)))

    def test_lang_latin(self):
        """qc_lang_latin: a conversation about a language in Latin letters keeps its marked words (lang_latin=0)."""
        keys = lambda msgs, **kw: ProcessEngine.sampling_keys({"messages": msgs, **kw}).split()
        user = lambda t: [{"role": "user", "content": t}]
        for t in ("프랑스어 인사말 알려 줘.", "스페인어로 내일이 뭐야?", "터키 여행 회화 몇 개만.", "café 철자가 맞아?",
                  "크렘 브륄레의 원어 표기는?", "How do I say thanks in French?", "SPANISH verbs"):
            # (French, Portuguese and Czech are lang_other's already, which turns the rule off as well)
            self.assertTrue({"lang_latin=0", "lang_other=1"} & set(keys(user(t))), t)
        self.assertIn("lang_latin=0", keys(user("스페인어로 내일이 뭐야?")))
        for t in ("KV 캐시가 뭐야?", "재무제표에서 유동비율 해석법", "git rebase 설명", "database index", "released version based on IS"):
            self.assertFalse([k for k in keys(user(t)) if k.startswith("lang_latin")], t)   # (the engine's --exp decides)
        # an earlier turn started the lesson
        msgs = [{"role": "user", "content": "프랑스어 공부를 도와줘."}, {"role": "assistant", "content": "네."},
                {"role": "user", "content": [{"type": "text", "text": "다음 표현은?"}]}]
        self.assertTrue({"lang_latin=0", "lang_other=1"} & set(keys(msgs)))
        msgs[0]["content"] = "독일어 공부를 도와줘."
        self.assertIn("lang_latin=0", keys(msgs))
        # the request's own field wins; a lenient request and one about another script send none (the rule is strict's)
        self.assertIn("lang_latin=1", keys(user("독일어 인사말 알려 줘."), lang_latin=True))
        self.assertIn("lang_latin=0", keys(user("KV 캐시가 뭐야?"), lang_latin=False))
        self.assertFalse([k for k in keys(user("프랑스어 문장을 일본어로 번역해 줘.")) if k.startswith("lang_latin")])
        self.assertFalse([k for k in keys(user("프랑스어와 러시아어 인사말")) if k.startswith("lang_latin")])

    def test_tool_result_skipped(self):
        msgs = [{"role": "user", "content": "쓰촨 요리 이름을 한자와 함께 소개해 줘."},
                {"role": "assistant", "content": "", "tool_calls": []},
                {"role": "user", "content": [{"type": "tool_result", "content": "Rust 소유권"}]}]
        self.assertIn("lang_strict=0", ProcessEngine.sampling_keys({"messages": msgs}))


if __name__ == "__main__":
    unittest.main()
