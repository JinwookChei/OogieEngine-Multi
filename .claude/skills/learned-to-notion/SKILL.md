---
name: learned-to-notion
description: 대화에서 새로 알게 된 개념을 움직이는 HTML 다이어그램으로 만들고 Notion "OogieEngine Server → 📘 추가로 알게된 것"에 페이지로 추가하는 전체 과정(내용 정리 → HTML → 화면·조작 확인 → 업로드 → 결과 확인)을 한 번에 처리한다. 사용자가 "이거 시각화해서 노션에 추가해줘", "추가로 알게된 것에 넣어줘", "방금 설명한 거 노션에 정리해줘", /learned-to-notion 을 요청할 때 사용한다. Step 진도와 별개인 곁가지 개념(OS 차이, 시스템 콜, 메모리 구조 등)이 대상이며, Phase 학습 정리를 올릴 때는 notion-sync를 쓴다.
---

# learned-to-notion: 새로 알게 된 것을 그림으로 만들어 Notion에 추가하기

입력은 **방금 나눈 대화**(또는 사용자가 말한 주제), 결과는 `Docs/Diagrams/`의 HTML 파일 하나와 Notion 하위 페이지 하나다.

## 언제 실행하나

- 사용자가 요청하면 끝까지 진행한다. 요청 자체가 Notion에 추가해도 된다는 동의이므로 다시 묻지 않는다.
- 요청이 없었는데 한 개념에 질문이 여러 번 이어졌다면, 답변 끝에 "그림으로 만들어 Notion에 추가할까요?"라고 **한 번만** 제안한다. 동의 없이 올리지 않는다.
- 표 하나로 충분한 내용이면 HTML 없이 글만 있는 페이지로 만든다.

## 1. 내용 정리

1. 대화에서 **사용자가 헷갈려 한 질문**을 뽑는다. 그림은 그 질문에 답해야 한다. 설명 전체를 옮기지 않는다.
2. 핵심을 한 문장으로 쓴다. 이 문장이 Notion 페이지 맨 위 callout이 된다.
3. 숫자와 동작을 확인한다. 이 PC에서 잴 수 있으면 스크래치패드에 작은 프로그램을 만들어 잰다. 잴 수 없는 것(예: Windows의 실제 주소)은 그림에 "예시"라고 적는다.
4. 아직 답하지 않은 확인 질문의 답이 드러나면 보고할 때 알린다.

## 2. HTML 만들기

`study-diagram` 스킬의 파일, 디자인, 상호작용, 정확성 규칙을 따른다. `template.html`에서 시작한다.
- 이름: `Docs/Diagrams/Phase<번호>_<주제>.html`. 같은 주제의 파일이 있으면 고쳐 쓴다.
- 두 가지를 비교할 때는 **같은 단계에서 나란히** 보여 준다. 참고: `PhaseL_VirtualAlloc_vs_mmap.html`

## 3. 확인

조작 테스트를 스크래치패드에 JS로 쓰고 함께 실행한다. 버튼을 누르거나 값을 바꾼 뒤 `check("이름", 조건)`으로 결과를 확인한다.
```bash
python3 .claude/skills/learned-to-notion/check.py Docs/Diagrams/<파일>.html <스크래치패드>/shot <스크래치패드>/test.js
```
- `FAIL`이 하나라도 있으면 고치고 다시 실행한다.
- `wide.png`, `narrow.png`, `dark.png`를 `Read`로 직접 본다. 글자 쪼개짐, 겹침, 잘림을 확인한다.
- 스크린샷은 첫 단계만 보인다. 핵심 단계는 URL 끝에 `#step=N`을 붙여 한 장 더 찍어 본다.

## 4. Notion에 추가

메인 페이지 "OogieEngine Server" ID: `4156412b-0acd-805b-8d62-ccfb7bb7c918`

1. Notion 도구를 찾는다. 서버 이름은 PC마다 다르므로 `ToolSearch`에서 `notion-fetch`, `notion-create-pages`, `notion-update-page`, `notion-create-file-upload`로 검색한다. 도구가 없거나 로그인이 필요하면 HTML까지만 완성하고 사용자에게 알린다.
2. 메인 페이지를 fetch해서 `# 📘 추가로 알게된 것` 아래의 하위 페이지 목록을 본다. 같은 주제가 있으면 새로 만들지 않고 그 페이지를 고친다.
3. `notion-create-file-upload`로 받은 URL에 HTML을 올린다. 응답의 `status`가 `uploaded`인지 본다. URL은 짧은 시간만 쓸 수 있으므로 바로 다음 단계로 간다.
   ```bash
   curl -s -X POST "<upload_url>" -H "authorization: <받은 값>" -F "file=@Docs/Diagrams/<파일>.html;type=text/html"
   ```
4. `notion-create-pages`로 하위 페이지를 만든다. parent는 메인 페이지, `position`은 `after_content`, anchor는 이 섹션의 마지막 `<page url="...">` 줄이다. 섹션이 비어 있으면 `# 📘 추가로 알게된 것`을 anchor로 쓴다. 본문 구성:
   ```
   <callout icon="💡" color="yellow_bg">
   핵심 한두 문장
   </callout>

   ## 🗺️ 움직이는 그림으로 보기
   조작 방법 한 줄
   <embed source="file-upload://<id>" />
   원본: `Docs/Diagrams/<파일>.html`

   ## ❓ 헷갈렸던 질문
   ### 질문
   짧은 답
   ```
5. 만든 페이지와 메인 페이지를 fetch해서 embed가 들어갔는지, 페이지가 섹션 안에 있는지 확인한다.

**주의**
- HTML은 `<embed>`로만 넣는다. 그림을 고쳤으면 새로 업로드한 뒤 `update_content`로 옛 `<embed>` 줄을 새 `<embed source="file-upload://<id>" />`로 바꾼다 (2026-12-30 동작 확인).
- 메인 페이지에 `replace_content`를 쓰지 않는다. 하위 페이지가 지워질 수 있다.
- 표 칸을 `+`로 시작하면 글머리표로 바뀐다. 말로 풀어 쓴다.

## 5. 마무리

- 아래 표에 행을 추가한다.
- 페이지 링크, 볼 수 있는 내용, 확인하지 못한 점을 짧게 보고한다.
- 커밋과 push는 사용자가 요청할 때만 한다. 강의 코드 원문은 올리지 않고, 사용자의 MEMO는 고치지 않는다.

| 페이지 | ID | 다이어그램 |
|---|---|---|
| mmap 정리 (Linux 가상 메모리) | `4456412b-0acd-815e-84a8-eaa7afa7d437` | 없음 (원본 `Docs/Study/PhaseL_mmap.md`) |
| VirtualAlloc vs mmap: 할당 위치의 차이 | `4456412b-0acd-81e7-b775-ff15c59efbd7` | `PhaseL_VirtualAlloc_vs_mmap.html` |
| ABA 문제: lock-free 스택과 MemoryPool | `4466412b-0acd-8163-94aa-ca257a874148` | `PhaseL_ABA.html` |
| EPOLLONESHOT과 Modify: 한 유저는 워커 한 명만 맡는다 | `4486412b-0acd-81bc-b439-f7694e8f96d3` | `Phase1-4_Epoll.html` (예제 `Docs/Examples/EpollOneShot.cpp`) |
