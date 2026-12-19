# basalt-korean-langguard

[Basalt](https://github.com/jesdga95/basalt) 엔진에서 모델이 한국어로 답할 때 한자, 가나, 키릴 문자, 베트남어, 한글에 붙은 영어 조각 같은 **다른 문자가 섞이는 것**을 막는 언어 검사입니다. 가중치는 건드리지 않고, 문제가 되는 토큰이 뽑힌 자리만 엔진이 다시 뽑습니다.

> 공식 Basalt 프로젝트와 관계없는 비공식 포크입니다. 상위 Basalt main(`3eec3afc1`, 2026-12-18)에 이 검사만 더했습니다. [Claude Code](https://claude.com/claude-code)(Anthropic)와 함께 만들었습니다.

> A decode-time language guard for Korean answers on Basalt: only the pick that would bring another script into a Korean answer is drawn again. On 85 Korean questions, answers with mixed-in scripts went from 76/85 to 0/85 on Qwen4-35B-A3B and from 20/85 to 0/85 on Mistral 5 Nano.

## 업데이트 (2026-12-19)

1. **상위 main에 맞춤**: Basalt main `3eec3afc1`(2026-12-18, v0.9.0 이후)로 갱신했습니다.
2. **혼입 사례 추가**: 한글 뒤에 부호 붙은 라틴 외국어 단어가 섞이는 경우를 막습니다("수행도 doğru 방향으로", "사업 modèle에"처럼 터키어·프랑스어·베트남어 단어가 들어간 경우). 옵션은 `qc_lang_latin=1`입니다.
3. **NemoChonk Nano 대응**: Mistral 5 Nano(`mistralai/NemoChonk-Nano-95B-A7B-Preview`)에서도 같은 검사 옵션이 동작합니다. 혼입이 있는 한국어 답이 20/85에서 0/85로 줄었습니다.

## 한눈에 보기

| | |
|---|---|
| 막는 것 | 한자·가나(병기 괄호는 남김), 키릴·베트남어 등 다른 문자, 한글에 붙은 영어, 깨진 글자, 부호 붙은 라틴 외국어 단어(선택) |
| 효과 | 혼입이 있는 한국어 답: Qwen4 **76/85 → 0/85**, Mistral 5 Nano **20/85 → 0/85** |
| 비용 | 디코드 0~1.5% |
| 방식 | 문제 토큰이 뽑힌 자리만 다시 뽑음. 다른 자리의 확률 분포는 그대로 |
| 범위 | 답, 코드 블록, 도구 호출 인수(파일 쓰기·bash), 생각 구간의 반복 고리 |

## 검증한 체크포인트

| 모델 | 팩 |
|---|---|
| Qwen4-35B-A3B | [jesdga/Qwen4-35B-A3B-Basalt](https://huggingface.co/jesdga/Qwen4-35B-A3B-Basalt) NVFP4 |
| Qwen3.8-Flash-Next | 공식 NVFP4-DQ8 팩, NVIDIA FP4-Local(QAD) 가중치로 만든 팩 |
| Mistral 5 Nano | 원본 `mistralai/NemoChonk-Nano-95B-A7B-Preview`를 Basalt 변환기로 만든 MXFP4 팩(공식 팩은 [jesdga/Mistral-5-Nano-Basalt](https://huggingface.co/jesdga/Mistral-5-Nano-Basalt)) |

**체크포인트와 상관없이 동작합니다.** 검사는 엔진이 불러온 팩의 토큰 어휘로 문자 표를 만들고 가중치를 바꾸지 않습니다. 그래서 다른 양자화나 미세 조정판에도 그대로 적용됩니다.

## 환경

| | |
|---|---|
| CPU | AMD Ryzen 9 9900X |
| RAM | 96GB |
| GPU | RTX 5090 32GB (443W) |
| OS | Ubuntu 24.04, CUDA 13.0 |

## 왜 이 방식인가

| 시도한 방법 | 문제 |
|---|---|
| 다른 문자 토큰의 확률을 미리 깎기 | 혼입 37% 남음. 모든 자리의 분포가 바뀌고 일본어 요청이 깨짐 |
| 뽑힌 뒤 샘플러로 다시 뽑기 | 확률 꼬리의 토큰이 뽑혀 답이 반복으로 무너짐 |
| 온도 낮추기, `presence_penalty` | 혼입은 줄지 않고 생각 반복, 코드 식별자 손상 |
| 출력층 LoRA(공개판, 직접 제작) | 생각 구간이 흐트러지거나 한자를 요청한 답까지 망가짐 |
| 은닉 상태 감지기 | 85문항 중 5개가 반복·출력 상한으로 무너짐 |
| **뽑힌 자리만 다시 뽑기 (채택)** | 혼입 0, 개입하지 않은 답은 검사를 끈 답과 글자까지 같음 |

## 설정

모두 엔진의 `--exp` 값이고, Qwen4·Flash-Next(`qwen4exp`)와 Mistral 5 Nano(`mistral5`)가 같은 값을 받습니다. 요청마다 끄려면 `"hanja_filter": false`를 보냅니다.

```
--exp qc_lang_paren=1,qc_lang_args=1,qc_lang_paren_glue=1,qc_lang_hyphen=2,qc_lang_bash=1,qc_lang_latin=1
```

| 옵션 | 하는 일 |
|---|---|
| `qc_lang_paren=1` | 병기 괄호 안의 한자·가나는 그대로 둠 |
| `qc_lang_paren_glue=1` | 괄호 안이라도 한글에 붙은 한자·가나·영어는 막음 |
| `qc_lang_args=1` | 도구 호출의 글 인수(파일 쓰기·고치기)를 검사 |
| `qc_lang_bash=1` | `bash` 명령을 코드 규칙으로 검사 |
| `qc_lang_hyphen=2` | "한글-영어" 꼴을 붙은 영어로 봄(코드 주석·문자열까지) |
| `qc_lang_latin=1` | 한글 뒤에 오는 부호 붙은 소문자 라틴 단어("수행도 doğru 방향으로", "사업 modèle에")를 막음 |
| `qc_lang_loop=12` (기본 켜짐) | 반복 고리 끊기 |

모드는 서버가 마지막 사용자 메시지로 정합니다. 한자·중국어·일본어를 요청하면 완화 모드, 아니면 엄격 모드입니다. 응답의 `timings`에 모드(`lang_mode`)와 개입 횟수가 실립니다.

`qc_lang_latin`은 엄격 모드에서만 작동하고, 대문자로 시작하는 이름(Zürich), 병음·로마자 표기의 장음 부호와 캐론(mā, Tōkyō), 굵은 글씨·따옴표·괄호·코드 안의 단어는 그대로 둡니다. 대화의 사용자 메시지에 부호 붙은 라틴 글자나 그런 글자를 쓰는 언어·나라 이름(스페인어, 독일어, 터키 등), 외래어·원어·어원·로마자 같은 말이 있으면 서버가 그 요청에서 이 규칙을 끕니다. 요청에 `"lang_latin": true` 또는 `false`를 넣으면 그 값이 먼저입니다.

## 검증량

2026-12-07부터 12-19까지 쌓인 양입니다.

| | |
|---|---|
| 통제 시험 | 답 19,425건(한국어 17,102건), 생성 토큰 3,912만 개 |
| 실사용 | 서버 요청 62,602건, 생성 토큰 8,889만 개(코딩 에이전트 백엔드, 서버에서 돌린 시험 포함) |
| 실사용 출력 재판정 | 출력 22,540건을 GPU 없이 다시 판정 |
| 라틴 단어 규칙 재판정 | Qwen4 답 22,880건, Nano 답 340건: 혼입 17곳을 더 잡고 정상 표기를 막은 곳 0 |
| 회귀 시험 | 단위 시험 317개, 실제 출력 사례 6,902곳 |

## 결과

한국어 85문항과 한자·중국어·일본어 요청 15개, 같은 시드에서 검사만 끄고 켰습니다. Qwen4는 생각 켬(2026-12-16), Mistral 5 Nano는 생각 `low`(2026-12-19, 이 저장소의 판)입니다.

| | Qwen4 검사 끔 | Qwen4 검사 켬 | Nano 검사 끔 | Nano 검사 켬 |
|---|---:|---:|---:|---:|
| **혼입이 있는 한국어 답** | **76/85** | **0/85** | **20/85** | **0/85** |
| 한자 2자 이상 | 72 | 0 | 13 | 0 |
| 한글에 붙은 영어 | 24 | 0 | 0 | 0 |
| 가나 | 15 | 0 | 5 | 0 |
| 괄호 안 문장에 붙은 한자·가나·영어 | 14 | 0 | 0 | 0 |
| 키릴 / 베트남어 / 깨진 글자 | 4 / 4 / 4 | 0 | 0 / 0 / 0 | 0 |
| 한자·중국어·일본어 대조군 | 5/5, 5/5, 5/5 | 5/5, 5/5, 5/5 | 5/5, 5/5, 5/5 | 5/5, 5/5, 5/5 |

- 이 저장소의 판(2026-12-19)에서 Qwen4를 생각 끔으로 다시 잰 값도 76/85 → 0/85였습니다.
- Nano 검사 끔에서 위 표에 없는 혼입은 한자 1자, 아랍 문자, 터키어 단어(geniş)입니다. 검사를 켜면 모두 0입니다.
- 외국어 대화 10문항(스페인어 요일, 독일어·터키어 인사말, 요리 이름, 중국어 성조, 도쿄의 로마자 표기 등)도 `qc_lang_latin`을 켠 채 돌렸습니다. 두 모델의 답에 나온 miércoles, Teşekkür, Tschüss, Crème Brûlée, jalapeño, 병음(mā, nǐ hǎo), Tōkyō 같은 단어는 막히지 않고 그대로 남았습니다.
- 실사용 출력 재판정에서 병기를 잘못 막은 곳은 없었습니다.

## 속도 (Ryzen 9 9900X, 96GB, RTX 5090)

| 쓰기 (tok/s) | Qwen4-35B-A3B | Qwen3.8-Flash-Next |
|---|---:|---:|
| 한국어 | 465 | 192 |
| 영어 | 664 | 203 |
| 코드 | 825 | 206 |
| 실사용 전체 | 636 | 202 |

Mistral 5 Nano는 한국어 100문항(생각 `low`, MTP 초안 1개)에서 250.6 tok/s입니다(이 저장소의 판).

**위 표는 개인적으로 커스텀한 판(초안기·커널 수정 포함)의 실사용 값입니다. 이 저장소의 판에는 그 수정이 들어 있지 않아, Qwen4는 약 8% 느릴 수 있습니다.** 같은 한국어 100문항에서 커스텀 판은 525.7 tok/s, 이 저장소의 판은 486.0 tok/s였습니다. Flash-Next와 Nano는 차이가 거의 없습니다. 검사 자체의 비용과는 관계없습니다.

## 한계

- 완화 모드는 한글이 있는 줄에서 이어진 한자를 막아, "'경제'를 한자로" 같은 요청에서 "經 濟"로 띄어 쓸 수 있습니다.
- 한국어 줄에서 초안기가 예상하지 못한 영어 단어가 시작되면, 그 자리를 모델이 가장 높게 본 토큰으로 다시 고릅니다.
- "재Load"처럼 한국어 접두어에 식별자를 붙인 표기도 혼입으로 봅니다.
- `qc_lang_latin`을 켜면, 외국어 이야기가 없는 대화에서 "naïve한"처럼 부호 붙은 외래어를 본문에 쓴 자리도 다시 뽑아 한글이나 부호 없는 표기로 바꿉니다. 반대로 서버가 규칙을 끈 외국어 대화에서는 한글 독음 안에 섞인 라틴 글자("테셰kü르")가 남습니다.
- 생각 구간의 다른 문자는 그대로 둡니다.

## 빌드와 시험

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CUDA_ARCHITECTURES=120 "-DBASALT_MODELS=qwen4exp;mistral5" -DBUILD_TESTING=ON
cmake --build build -j
./build/lang_guard_test
```

Basalt 자체의 설치와 사용법은 [README.upstream.md](README.upstream.md)에 있습니다.

## 라이선스

MIT. Basalt(Copyright (c) 2026 Jesús Gulfo)를 바탕으로 합니다.
