# Setup — 새 PC에서 이어서 작업하기

> git으로 옮겨지지 않는 것들을 새 PC(또는 오랜만에 쓰는 PC)에서 다시 준비하는 체크리스트.
> **Server는 Ubuntu, Client는 Windows**에서 작업한다. 그 PC에서 할 작업에 맞는 항목만 준비한다.
> **처음 한 번**은 전부, **이후에는 "매번 할 일"만** 하면 된다.

---

## 매번 할 일 (작업 시작 / 종료)

```bash
# 시작할 때
git pull

# 끝낼 때
git add <파일들>      # git add . 대신 파일 지정 권장
git commit
git push
```

> 다른 PC에서 작업한 뒤 push를 잊으면 진행 상황(Plan.md 체크박스, CLAUDE.md 결정사항)이 어긋난다.

---

## 처음 한 번: PC 준비

### 1. 저장소 받기
```bash
git clone https://github.com/JinwookChei/OogieEngine-Multi.git
cd OogieEngine-Multi
git switch <작업 중인 브랜치>     # Plan.md 맨 위 "📍 현재 진행 상황"의 작업 브랜치 (예: feature/phase1-servercore)
```

### 2. git에 없는 파일 복사 (USB / 개인 클라우드 / 강의 사이트)

| 대상 | 넣을 위치 | 비고 |
|---|---|---|
| 강의 소스 | `MMOServer_example/` | 유료 강의 코드 → **절대 커밋 금지** (`.gitignore`로 제외됨) |
| FBX SDK 2020.3.11 | `C:\Program Files\Autodesk\FBX\FBX SDK\2020.3.11` | Windows, Client 빌드용. 설치 방법은 `README.md` 참고 |

> Protobuf는 Phase 2에서 준비한다. 기존 Windows용 lib(`libprotobuf.lib`)은 Linux 서버에서 쓸 수 없고, Windows Client를 연결할 때(Phase 5) 쓴다.

### 3. Ubuntu (Server)
Ubuntu 22.04, g++ 11.3, CMake 3.22에서 확인했다.
```bash
sudo apt install build-essential cmake gdb
```
빌드와 실행 (저장소 루트에서):
```bash
cmake -S Server -B Server/Build/Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build Server/Build/Debug -j
./Server/Build/Debug/GameServer
```
- [ ] Debug 빌드 후 실행 → `FAIL` 없이 `GameServer End`까지 출력 (일부 `SKIP`은 정상)
- [ ] `Debug`를 `Release`로 바꿔 한 번 더 → 모두 `OK`
- [ ] VS Code를 쓰면 확장 `C/C++`, `CMake Tools` 설치

### 4. Windows (Client)
- [ ] Visual Studio 2022 + "C++를 사용한 데스크톱 개발" 워크로드
- [ ] `Client/OogieEngine.sln`에서 **`Content`** 를 시작 프로젝트로 설정
- [ ] 첫 빌드 때 NuGet(DirectXTex)이 자동 복원되는지 확인 (인터넷 필요)
- [ ] `Debug | x64` 빌드 후 Content 실행

### 5. 공통
- [ ] Claude Code

### 6. Claude Code로 이어가기
저장소 루트에서 `claude`를 실행한 뒤 다음처럼 시작한다.
```
CLAUDE.md, Plan.md, Setup.md 읽고 이어서 진행하자
```
> Claude의 대화 기록과 메모리는 PC마다 따로 저장되어 넘어오지 않는다.
> 맥락은 **CLAUDE.md**(결정사항), 진행 상황은 **Plan.md**(체크박스)로만 공유된다.
> 새로 정한 내용은 그때그때 이 두 파일에 반영하고 push한다.

---

## git에 안 올라가는 것 요약

| 항목 | 이유 | 새 PC에서 |
|---|---|---|
| `MMOServer_example/` | 유료 강의 저작권 | 직접 복사 |
| `Server/Libraries/Libs/Protobuf/` | 용량 (100MB 초과) | Windows Client 연결(Phase 5) 때 직접 복사 |
| `Server/Build/` | 빌드 결과물 | 빌드하면 생성 |
| `*.pb.h`, `*.pb.cc`, `*PacketHandler.h` | 자동 생성 코드 | 빌드하면 생성 (Phase 2부터) |
| `*.user`, `*.slnLaunch.user`, `.vs/` | VS 개인 설정 | 4번 다시 설정 |
| Claude 대화 기록 / 메모리 | PC 로컬 저장 | CLAUDE.md + Plan.md로 대체 |

> 이 목록에 새 항목이 생기면 (예: 새 외부 라이브러리, 새 VS 개인 설정) **이 파일에 바로 추가**한다.
