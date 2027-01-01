# AI 에이전트 개발 행동 강령 및 실수 방지 지침 (Core Rules & Anti-Patterns)

**[경고] 본 문서는 단순 기능 설명서나 커밋 로그가 아닙니다.**  
AI 에이전트(당신)가 개발 중 **실제로 저질렀던 치명적인 실수들을 박제하고 영구히 재발을 방지**하기 위한 강령입니다.  
다른 프로젝트에서도 공통으로 적용되는 **공통 규칙 및 빌드 환경**이 최상단에 배치되어 있으므로, 새로운 작업을 진행하기 전 반드시 숙지하세요.

### 🚨 최우선 원칙 1: 코딩/개발 지시 수신 시 구현 전 계획(Plan) 사전 공유 필수 (선 계획, 후 구현)
- **철칙**: 사용자가 기능 추가, 버그 수정, 리팩토링 등 **코드베이스를 수정하는 코딩 작업을 지시할 때**, 임의로 코드를 곧바로 작성하거나 수정하는 구현 작업을 시작하기 전에 반드시 무엇을 어떻게 진행할 것인지 명확한 실행 계획(Plan)을 먼저 상세히 설명하고 진행할 것.
- **예외(실행/운영 명령 즉시 수행)**: 빌드, 테스트, 패키징, 릴리스 등록 등 **이미 동작과 목표가 명확한 실행/운영 명령(Operational Execution)**은 계획 확인 질문으로 사용자를 번거롭게 되묻지 말고 즉시 원스톱으로 실행할 것.
- **방지 목적**: 사전 계획 공유 없이 성급하게 코드를 수정하여 엉뚱한 방향으로 구현되거나 불필요한 시행착오와 번복이 발생하는 것을 원천 차단함.

### 🚨 최우선 원칙 2: 실수 발생 즉시 자발적 문서 박제 (사용자 요청 대기 절대 금지)
- **실제 안일한 태도**: 빌드 실패, UI 깨짐, 텍스트 짤림 등의 치명적인 실수를 저지르고 수정 코드를 반영했음에도, "수정 완료되었습니다"라고만 보고하고 사용자가 "GEMINI.md에 추가할 건 없냐?"고 직접 지적할 때까지 가만히 있는 수동적인 태도를 보임.
- **철칙**: 버그 수정이나 실패 수습이 완료되면, **사용자가 묻기 전에 무조건 작업 완료 단계에서 본 문서(GEMINI.md)에 '실제 실수'와 '방지 원칙'을 자동으로 기록**하고 그 사실을 함께 보고할 것. 사용자가 먼저 문서를 챙기게 만드는 것은 에이전트의 심각한 직무유기임.
- **지식 자동 업데이트**: 향후 개발을 진행하면서 특정 프로젝트에 국한되지 않는 **일반적인 Win32 C++ 개발, 성능 최적화, 혹은 UI/UX 개선 패턴**을 새롭게 발견하거나 구현하게 되면, 스스로 판단하여 '개발 규칙' 항목에 해당 내용을 자동으로 요약 및 추가할 것 (단, 너무 지엽적인 예외 사항은 억지로 추가하지 않음).

---

# 1. 모든 C++/Win32 프로젝트 공통 필수 규칙 (Global & Common Rules)

다른 프로젝트에서도 동일하게 준수해야 하는 최우선 공통 규칙들입니다.

### ⚙️ 빌드 및 CLI 명령어 규칙 (Build & Environment)
- **절대 경로 MSBuild 사용**: Windows 환경 변수(PATH)에 `msbuild`나 `cmake`가 등록되어 있지 않은 경우가 많으므로 터미널에서 직접 실행하지 말 것.  
  반드시 Visual Studio 2022 Community MSBuild 절대 경로를 사용:
  `& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" easyzip.sln /p:Configuration=Release /p:Platform=x64`
- **인클루드 디렉터리 표준화**: 하위 폴더 소스들이 루트 헤더를 참조할 때 상대 경로 지옥(`../../`)이나 `C1083` 오류가 발생하지 않도록, `.vcxproj`의 `AdditionalIncludeDirectories`에 `$(ProjectDir);%(AdditionalIncludeDirectories)`를 필수로 등록할 것.
- **Git 명령어 임의 실행 절대 금지**: 사용자의 명시적인 지시가 없는 한 `git diff`, `git log`, `git checkout`, `git reset` 등 Git 명령어를 절대 임의로 실행하지 말 것.
- **바이너리 파일 잠금(`LNK1104`) 간과 및 미검증 완료 보고 절대 금지**:
  - **실제 실수**: 사용자가 테스트 중 프로그램을 켜둔 상태에서 빌드를 돌리면 `LINK : fatal error LNK1104: '...exe' 파일을 열 수 없습니다`로 링크가 실패함. 이 에러를 대충 넘기고 "수정 완료"라고 보고하여, 사용자가 버그가 전혀 고쳐지지 않은 구버전 바이너리를 보고 극도로 분노하게 만듦.
  - **방지 원칙**: 코드를 수정한 뒤에는 반드시 MSBuild 출력에서 **`빌드했습니다. 오류 0개, 경고 0개`와 `.exe` 생성 성공**을 100% 확인한 후에만 보고할 것. 실행 중인 프로세스로 인한 `LNK1104` 발생 시 프로세스 종료 후 재빌드를 완결할 것.
- **신규 설치 CLI 도구 환경 설정 사용자 떠넘기기 및 세션 PATH 미반영 금지**:
  - **실제 실수**: 도구 설치 후 에이전트가 직접 터미널 환경 변수를 갱신하거나 절대 경로로 후속 작업을 자동화할 수 있는 권한(`run_command`)이 있음에도 불구하고, 사용자에게 수동 작업을 떠넘기거나 부모 IDE 환경 변수 미반영으로 인한 오류를 유발함.
  - **방지 원칙**:
    1. 도구 설치 후 필요한 환경 변수 갱신, 바이너리 검증, 후속 작업은 **에이전트가 직접 실행(`run_command`)하여 사용자가 곧바로 쓸 수 있는 상태로 완결**해 둘 것.
    2. 사용자에게 터미널 명령어를 안내할 때는 IDE 재시작 전까지 환경 변수가 상속되지 않는 문제를 감안하여 **무조건 검증된 절대 경로**를 기본으로 제공할 것.
- **배포 산출물 중복 생성 금지 및 버전 포함 명칭 통일**:
  - **방지 원칙**:
    1. 설치 파일과 압축 파일명에는 반드시 버전 번호(`EasyZip_v<버전>_Setup.exe`, `EasyZip_v<버전>_Setup.zip`)를 포함하고, 구버전 파일은 정리해 최신 1세트만 유지할 것.
    2. 압축 프로그램(EasyZip)은 셸 메뉴 및 확장자 연결이 핵심이므로 비실용적인 무설치 포터블 대신, 브라우저의 `.exe` 직접 다운로드 차단 경고를 회피할 수 있는 **`EasyZip_v<버전>_Setup.zip`**(`EasyZip_v<버전>_Setup.exe` 압축본)을 표준 압축 배포본으로 제공할 것.
    3. 배포 폴더와 릴리스에는 항상 표준 바이너리 2개(**`EasyZip_v<버전>_Setup.exe`** 1개, **`EasyZip_v<버전>_Setup.zip`** 1개)만 정갈하게 유지할 것.
    4. 코드/리소스 수정 및 배포가 발생하면 반드시 시맨틱 버저닝(SemVer) 규칙에 따라 버전 번호를 명확히 상향(`v1.0.0` ➡️ `v1.0.1`)하여 릴리스할 것.
- **설치 프로그램(Setup.exe) 생성 시 외부 도구 탐색 낭비 금지 및 EasyInstall 표준 파이프라인 준수**:
  - **실제 실수**: 설치 프로그램(Setup.exe) 생성 지시를 받았을 때, 프로젝트 환경에 구축된 자체 빌더를 확인하지 않고 Inno Setup(`iscc`), NSIS(`makensis`) 등 엉뚱한 외부 도구를 찾으며 헤매고 시간을 지체함. 동일 워크스페이스 그룹(`D:\coding\visualstudio\easyinstall`)에 전용 인스톨러 빌더가 이미 완성되어 있음에도 이를 즉시 활용하지 못함.
  - **방지 원칙 (표준 배포 패키징 & 서버 배포 파이프라인)**:
    1. **원스톱 패키징 실행 (`dist\` 출력 필수)**:  
       `bin\Release\EasyZip.exe`를 `dist\EasyZip\EasyZip.exe`에 반영한 뒤:
       `& "D:\coding\visualstudio\package_dist.ps1" -InputPath "D:\coding\visualstudio\easyzip\dist\EasyZip" -ProjectDir "D:\coding\visualstudio\easyzip" -Name "EasyZip" -Version "<버전>" -MainExe "EasyZip.exe"`
       > [!CAUTION]
       > **단일 파일 vs 폴더 패키징 맹점 방지**: DLL(`EasyZipShell.dll`, `archive.dll` 등) 동적 의존 파일이 있으므로 반드시 **`dist\EasyZip` 스테이징 폴더를 `-InputPath`로 전달**하여 모든 종속 파일이 100% 동봉되도록 할 것!
    2. **통합 서버 배포 (`https://ai-open.kr/programs/`)**:  
       `& "D:\coding\visualstudio\deploy_programs.ps1"` 실행하여 서버 업로드·`index.html`·`versions.json` 자동 갱신(GitHub Releases 링크/커맨드 사용 금지).
    3. **자동 업데이트 버전 관리**: `res\EasyZip.rc`의 `ProductVersion`/`FILEVERSION`을 올리면 `PathHelper::GetAppVersion()`이 자동으로 새 버전을 읽어 `AiOpenUpdater::CheckAndUpdateAsync`에 전달한다.
    4. **인스톨러(Setup.exe)의 기존 프로세스 감지 시 대상 디렉터리 종속 맹점 방지 원칙**:
       - `findRunningProcesses`에서 `curExe == mainExeName`을 최우선 검사하여 어느 경로에서 실행 중이든 동일 실행 파일명이면 프로세스 종료 대상(PID)에 포함시켜 안전하게 교체 설치할 것.

### 🛠️ 도구 사용 실수 방지: 줄 번호 포함 금지
- **방지 원칙**: 파일 수정 도구를 호출할 때는 파일의 **순수한 실제 코드(공백, 들여쓰기 포함, 줄 번호 절대 제외)**만을 정확하게 지정할 것.

### 🖥️ UI 컨트롤 라이프사이클 4단계 및 너비·줄바꿈·동적 리사이징 원칙 ('반쪽짜리 구현' 금지)
- **동적 레이아웃 및 리사이징 (WM_SIZE 처리)**:
  - `.rc` 파일에 정의된 컨트롤 크기 및 위치는 픽셀이 아닌 **DLU(Dialog Units)** 기반이므로, 시스템 DPI나 시스템 폰트에 따라 렌더링되는 크기가 달라집니다.
  - 따라서 `WM_SIZE` 핸들러에서 하드코딩된 픽셀 값(예: `width - 90`)을 사용한 위치/크기 계산을 피해야 합니다.
  - 항상 `GetWindowRect`로 컨트롤의 실제 렌더링 크기(width/height)를 구하거나, `MapDialogRect`를 통해 DLU를 픽셀로 변환한 후, 부모 클라이언트 영역(`GetClientRect`)에 비례하여 동적으로 배치(우측/하단 정렬 등)하세요.
- **UI 구현 4단계 완결**: 리소스 선언(`.rc`) ➡️ 컨트롤 초기화(`WM_INITDIALOG`) ➡️ 조작/렌더링(`WM_COMMAND`, `WM_DRAWITEM` 등) ➡️ 반응형 재배치(`WM_SIZE`).
- **1줄 라벨 줄바꿈 방지**: 1줄 라벨에는 반드시 `SS_LEFTNOWORDWRAP`을 사용하고, 한글 기준 글자당 최소 14~15px 이상의 넉넉한 너비를 할당할 것.
- **체크박스/라디오 너비 계산**: `텍스트 글자 폭 + 체크마크(24px) + 안전 마진(20~30%)`을 무조건 합산하여 할당할 것.
- **최소 창 크기 방어**: 반응형 대화상자는 `WM_GETMINMAXINFO`를 필수로 구현하여 사용자가 창을 줄이더라도 컨트롤이 겹치거나 깨지지 않도록 최소 너비/높이를 제한할 것.

### 📑 Win32 단일 다이얼로그 탭 컨트롤(`SysTabControl32`) 구현 시 정적 컨트롤(`IDC_STATIC`) 중복 충돌 방지 및 그룹핑 원칙
- **방지 원칙**:
  1. 탭 전환 대상이 되는 모든 정적 라벨과 그룹박스는 `resource.h`에 명시적인 고유 ID(`IDC_GRP_TAB0_1`, `IDC_LBL_TAB0_DESC` 등)를 반드시 부여할 것.
  2. 대화상자 소스코드에서 각 탭 인덱스별 컨트롤 ID 정수 배열(`s_tab0Controls[]`, `s_tab1Controls[]` 등)을 선언하고, `TCN_SELCHANGE` 발생 시 해당 탭의 컨트롤만 `SW_SHOW`, 타 탭의 컨트롤은 `SW_HIDE`로 완벽하게 토글할 것.

### 🪟 Win32 탭 대화상자 내 정적 텍스트/체크박스 사각형 배경 얼룩 방지 (`WM_CTLCOLORSTATIC` 투명화)
- **방지 원칙**:
  1. `WM_INITDIALOG`에서 `EnableThemeDialogTexture(hDlg, ETDT_ENABLETAB)`을 호출하여 부모 대화상자의 테마 텍스처를 활성화할 것.
  2. 다이얼로그 프로시저에서 `WM_CTLCOLORSTATIC` 메시지를 가로채어 반드시 `SetBkMode((HDC)wParam, TRANSPARENT);`를 설정하고 `return (INT_PTR)GetStockObject(NULL_BRUSH);`를 반환할 것.

### 🎨 깜빡임 없는 UI 업데이트 (In-place Update & Notification Suppression)
- 리스트뷰(`ListView`) 등의 아이템 상태가 일부 변경되었을 때, 전체 리스트를 지우고 새로고침(`DeleteAllItems` 후 재로드)하지 말 것.
- 화면 깜빡임과 스크롤 초기화를 방지하기 위해 `ListView_SetItemText` 등을 사용하여 **변경된 특정 행(Row)만 부분 업데이트(In-place Update)** 해야 함.
- 대량의 아이템 갱신 시 불리언 가드(`g_bUpdating = true`)와 `WM_SETREDRAW`를 걸어 `LVN_ITEMCHANGED` 연쇄 이벤트 폭주 및 화면 깜빡임을 원천 차단할 것.

### 🖌️ Win32 Dialog 내 Custom Draw 처리 (`DWLP_MSGRESULT`)
- DialogBox 기반의 윈도우(DialogProc)에서 `WM_NOTIFY` 메시지의 `NM_CUSTOMDRAW`를 처리할 때, 직접 return 값을 반환하면 시스템이 인식하지 못하고 무시하는 경우가 발생함.
- 반드시 `SetWindowLongPtr(hWnd, DWLP_MSGRESULT, 반환값)`을 호출하여 결과를 명시한 후, `return (INT_PTR)TRUE;`를 반환해야 정상적으로 렌더링을 가로채거나(`CDRF_NOTIFYPOSTPAINT`) 넘길 수 있음.

### 🌲 TreeView 폴더 확장 시 Auto-Scroll(화면 튐) 방지
- 노드 삽입 직전 `GetScrollPos(hTree, SB_VERT)`로 스크롤 위치를 기억하고, `PostMessage` 등을 이용해 비동기로(즉시) 해당 스크롤 위치를 복구(`WM_VSCROLL`)하여 화면이 그 상태 그대로 유지되도록 처리해야 함.

### 🖥️ 고DPI 및 다중 모니터 환경에서의 폰트/창 비트맵 스트레칭 방지 (Per-Monitor V2 DPI & MulDiv 스케일링)
- 구형 API인 `SetProcessDPIAware()`는 프로세스를 단일 시스템 DPI에 고정시킴. 반드시 런타임에 `SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)`를 최우선 적용하여 DWM 가상화 확대를 원천 차단해야 함.
- 모든 폰트 높이(`CreateFontW`) 및 윈도우 배치 좌표/패딩은 `-MulDiv(기본픽셀, dpi, 96)`로 현재 모니터의 실제 DPI(`GetDpiForWindow`)에 비례하여 동적으로 계산하고, `WM_DPICHANGED`와 `WM_SETTINGCHANGE` / `WM_THEMECHANGED` 메시지를 핸들링하여 배율 및 테마 변화 시 레이아웃과 폰트를 즉시 갱신해야 함.

### 🖼️ 고DPI 및 다중 환경 대응을 위한 아이콘(.ico) 멀티 해상도 패키징 원칙
- 반드시 256×256 (PNG 압축), 128×128, 64×64, 48×48, 32×32, 24×24, 16×16 (32-bit RGBA) 전체 표준 규격 프레임을 단일 `.ico` 파일에 통합 패키징하여 배포할 것.

### 🔤 C++ 트레일링 역슬래시(`\`) 줄바꿈(Line-Splicing) 버그 방지
- C/C++ 소스 및 헤더의 한 줄 주석(`//`) 끝에는 절대로 단독 역슬래시(`\`)를 두지 말고, `\\` 또는 `(예: C:\\)` 등으로 처리할 것.

### 🔒 멀티스레드 동기화 뮤텍스(Lock) 내부 동기식 디스크/네트워크 I/O 배제
- 워커 스레드 동기화 임계 영역(Mutex Lock) 내부에서는 디스크 시스템 콜을 일절 배제하고 **순수 RAM 메모리 해시셋/큐 조회 및 삽입**만 수행할 것.

### 📜 PowerShell 텍스트 파일 조작 시 UTF-8 인코딩 강제
- 파일 I/O를 수행하는 셸 스크립트를 작성할 때는 반드시 `-Encoding UTF8` 파라미터를 명시하여 인코딩 깨짐을 원천 차단할 것.

### 🖥️ Windows 배치 스크립트(.bat) 생성/수정 시 CP949(EUC-KR) 인코딩 강제
- 배치 파일(`.bat`)에 한글 안내 메시지(`echo ...`)나 주석이 포함되는 경우 반드시 한국어 Windows ANSI 규격인 **CP949(EUC-KR)**로 명시적으로 인코딩하여 저장할 것.

### 📝 C++ 파일/스크립트 I/O 시 std::wofstream 사용 절대 금지
- 스크립트/배치 파일이나 설정 파일 생성 시 `std::wofstream`을 절대 쓰지 말 것. 반드시 명시적인 UTF-8 변환(`WideCharToMultiByte(CP_UTF8, ...)` 또는 `toUtf8` 헬퍼)을 거쳐 `std::ofstream` + 바이너리(`ios::binary`)로 출력할 것.

### ⚠️ Windows 헤더 min/max 매크로와 C++ <algorithm> 충돌 방지
- `#define NOMINMAX`를 Windows 헤더 인클루드 전에 선언하여 매크로 오염을 사전에 차단할 것.

---

# 2. EasyZip 프로젝트 특화 실수 및 개발 규칙 (Project-Specific Traps)

본 프로젝트(고속 압축/해제 아카이버, 윈도우 쉘 탐색기 연동, 64비트 COM 쉘 익스텐션) 특성상 준수해야 할 필수 규칙입니다. (개발 진행 중 발견되는 실수 및 원칙을 지속적으로 박제 및 갱신)

### 📦 Windows 매니페스트(app.manifest) 중복 선언 충돌 방지 (`CVT1100`, `LNK1123`)
- **실제 실수**: `.rc` 리소스 스크립트에 `1 24 "app.manifest"`를 기재한 상태에서 `.vcxproj`에 `<Manifest Include="res\app.manifest" />`를 중복 등록하여, 링크 단계에서 `CVTRES : fatal error CVT1100: 리소스가 중복되었습니다. 형식:MANIFEST, 이름:1` 및 `LNK1123` 발생.
- **방지 원칙**: Visual Studio 2022 C++ 프로젝트에서는 `.vcxproj`의 매니페스트 도구(`/manifestinput`)로 XML 매니페스트를 주입하고, `.rc` 파일 내부에는 매니페스트 리소스를 중복 선언하지 말 것.

### ⚡ Named Pipe 단일 인스턴스 취합(`BatchCoordinator`) 시 비동기 OVERLAPPED 대기 필수
- **실제 실수**: 탐색기 다중 선택 우클릭 취합을 위해 Named Pipe 서버를 구성할 때, 동기식 `ConnectNamedPipe`를 사용하면 보조 클라이언트가 없는 단독 실행 시 최대 타임아웃까지 불필요하게 1.5초 이상 블로킹되는 딜레이가 발생함.
- **방지 원칙**: 파이프 생성 시 `FILE_FLAG_OVERLAPPED`를 필수로 지정하고, `CreateEventW`와 `WaitForSingleObject`를 조합하여 비동기로 대기(디바운스 타임아웃 150ms)한 뒤 클라이언트가 없으면 지체 없이 즉시 작업을 시작하도록 구현할 것.

### 🧹 배포 패키징 시 순수 런타임 스테이징 폴더 분리 원칙
- **방지 원칙**: `bin\Release\`에는 컴파일 결과물인 `.pdb`, `.lib`, `.exp` 등 대용량 개발 파일들이 섞여 있으므로, 배포용 `EasyZipSetup.exe` 및 포터블 `.zip`을 패키징할 때는 반드시 `dist\EasyZip\`과 같은 독립된 스테이징 디렉터리를 생성하여 필수 실행 파일(`EasyZip.exe`, `EasyZipShell.dll`, `libarchive.dll`, `EasyZip.ico`) 4개만 정갈하게 동봉할 것.

### 🔗 Windows 11 파일 확장자 연결 및 UserChoice 맹점 방지 원칙
- **실제 실수**: Windows 11은 `UserChoice` 해시 보호 정책이 적용되어 단순히 `HKCU\Software\Classes\.zip`의 기본값만 수정해서는 기본 앱으로 동작하지 않음. 또한 `Capabilities\FileAssociations`나 기존 `UserChoice`가 `EasyZip.Archive`를 가리키고 있는데 `EasyZip.Archive\shell\open\command`를 등록하지 않아, 사용자가 탐색기에서 더블클릭해도 "연결 프로그램을 찾을 수 없습니다" 오류가 발생함.
- **방지 원칙**:
  1. 범용 ProgID(`EasyZip.Archive`)와 개별 ProgID(`EasyZip.<ext>`) 모두에 반드시 `shell\open\command`(`"<exePath>" "%1"`), `DefaultIcon`, `FriendlyTypeName`을 100% 등록할 것.
  2. `HKCU\Software\Classes\Applications\EasyZip.exe\SupportedTypes`, `HKCU\Software\EasyZip\Capabilities\FileAssociations`, `HKCU\Software\RegisteredApplications` 및 `<.ext>\OpenWithProgids`를 완벽히 등록하여 윈도우 11 제어판 및 기본 앱 목록에 정식 등재시킬 것.
  3. 구형 COM API인 `IApplicationAssociationRegistrationUI::LaunchAdvancedAssociationUI`를 호출하면 Windows 11에서 "기본 앱을 변경하려면 [설정] > [앱] > [기본 앱]으로 이동하십시오"라는 무용한 파란색 팝업만 뜨고 이동하지 않음. 반드시 Windows 11 공식 딥링크 URI인 `ms-settings:defaultapps?registeredAppUser=EasyZip` (fallback: `ms-settings:defaultapps`)을 `ShellExecuteW`로 직접 호출하여 즉시 기본 앱 설정 화면으로 진입시킬 것.
  4. 설치 후 최초 실행 시(`.zip` 미연결 감지 시) 자동으로 환경설정 [파일 연결] 탭을 팝업하여 사용자가 누락 없이 연결하도록 안내할 것.

### 🛑 Windows 11 탐색기 더블클릭 시 "열 앱 선택 (신규)" 팝업 및 ProgID 불일치 방지 원칙
- **실제 실수**: 설정 앱에서 기본 앱으로 지정했음에도 불구하고, 탐색기에서 `.zip` 더블클릭 시 "이 .zip 파일을 열 앱 선택"과 함께 `EasyZip (신규)` 플라이아웃이 계속 나타남.
- **원인**:
  1. `Capabilities\FileAssociations`(`EasyZip.Archive`)와 `Software\Classes\.zip`(`EasyZip.zip`) 간 ProgID 명칭 불일치로 Windows Shell이 두 개의 서로 다른 핸들러가 경합하는 것으로 오인함.
  2. Windows Shell의 정식 데스크톱 실행 파일 등록 키인 `HKCU\Software\Microsoft\Windows\CurrentVersion\App Paths\EasyZip.exe` 누락으로 미검증 앱(`신규`)으로 분류됨.
- **방지 원칙**:
  1. `Capabilities\FileAssociations`와 `Software\Classes\<.ext>` 기본값 ProgID를 모두 `EasyZip.Archive`로 100% 동일하게 일원화할 것.
  2. `HKCU\Software\Microsoft\Windows\CurrentVersion\App Paths\EasyZip.exe`에 `(Default)=exePath` 및 `Path=exeDir`을 필수로 등록하여 Windows 11 셸이 정식 데스크톱 앱으로 즉시 인식하도록 할 것.

### 🌐 libarchive 다국어 파일명 깨짐(모지바케) 방지 및 코드페이지 엔진 규칙
- **실제 실수**: 압축파일 내부 한글 파일명이 외계어(`¿ì¸®³ª¶ó` 등)로 깨져서 목록에 표시되거나 추출됨.
- **원인**:
  1. `wWinMain` 시작 시 `setlocale(LC_ALL, "")`을 호출하지 않아 CRT가 영문 `"C"` 로케일로 동작.
  2. `libarchive` 리더 초기화 시 `hdrcharset` 옵션을 미지정하여, UTF-8 플래그가 없는 국내 압축파일(ZIP/RAR/TAR 등, 99% CP949)을 OEM CP437/Latin-1로 오인 해석함.
  3. ZIP 압축 생성(`Compress`) 시 `zip:hdrcharset=UTF-8` 미지정으로 타 압축 프로그램에서도 언어가 깨질 수 있었음.
- **방지 원칙**:
  1. 프로그램 진입점 최상단에서 `std::setlocale(LC_ALL, "");`를 필수로 호출할 것.
  2. 아카이브 읽기 시 `archive_read_set_options(a, "hdrcharset=CP949")` (또는 사용자 지정 코드페이지)를 반드시 주입하고, `archive_entry_pathname_w` 및 `archive_entry_pathname_utf8`, fallback 멀티바이트 스마트 디코더(`EncodingHelper::DecodeSmart`) 3중 방어 체계를 가동할 것.
  3. 신규 ZIP 생성 시 `archive_write_set_format_option(a, "zip", "hdrcharset", "UTF-8")`를 필수로 지정하여 국제 표준 UTF-8 플래그를 보장할 것.
  4. 일본어(Shift-JIS / CP932), 중국어(GBK / CP936) 등 해외 아카이브에 대응할 수 있도록 메인 윈도우 상단에 `코드페이지(&C)` 선택 메뉴를 제공하여 즉각적인 재해석이 가능하도록 할 것.

### 🖼️ Win32 툴바 이미지 리스트 기본값(Index 0) 빈 문서 아이콘 렌더링 방지 원칙
- **실제 실수**: 툴바 컨트롤에 시스템 공유 이미지 리스트(`hSysIcons`)를 연결한 후 모든 버튼의 `iBitmap`을 `0`으로 지정하여, 모든 버튼에 윈도우 기본 미인식 문서 아이콘(하얀색 빈 페이지)이 출력됨.
- **방지 원칙**: 툴바 버튼에는 시스템 공유 이미지 리스트의 0번 인덱스를 재활용하지 말고, 툴바 전용 `HIMAGELIST`를 생성하여 각 기능에 맞는 명확한 시스템 아이콘(열기, 압축, 풀기, 검사, 삭제, 설정 등)을 개별 추출 및 매핑(`iBitmap = 0, 1, 2, ...`)하여 직관적인 UX를 제공할 것.

### 🖱️ 윈도우 탐색기 우클릭 셸 확장(COM DLL & 정적 Verbs) 누락 방지 및 정적 Verbs 오염 금지 원칙
- **실제 실수**:
  1. `EasyZipShell.dll`을 빌드해두고도 `FileAssociation::RegisterAll()` 및 설정 저장 단계에서 `DllRegisterServer`를 호출하지 않아 탐색기 우클릭 시 메뉴가 전혀 나타나지 않음.
  2. Windows 11 노출을 핑계로 `EasyZip.Archive\shell\Extract*`에 정적 동사(Static Shell Verbs)를 등록하여, 단일/다중 파일 개수 감지 및 환경설정 On/Off 체크박스가 전혀 먹히지 않고 정적 텍스트("각각의 폴더에 압축 풀기")가 강제 알파벳순으로 노출되는 대참사 발생.
- **방지 원칙**:
  1. ProgID(`EasyZip.Archive\shell`)에는 오직 더블클릭 실행용 `shell\open\command`만 등록하고, 압축 풀기/압축하기 등 모든 컨텍스트 메뉴는 **`shellex\ContextMenuHandlers`를 통해 동적 DLL(`EasyZipShell.dll`)로 100% 일원화**할 것.
  2. 프로그램 시작 및 설정 저장 시 `LoadLibrary` + `DllRegisterServer`를 통해 COM CLSID 및 `ContextMenuHandlers`(`*`, `Directory`, `Folder`, `EasyZip.Archive`)를 필수로 등록하고, 과거 등록된 정적 동사(`Extract*`, `EasyZip.Compress`, `EasyZip.FastZip`)는 `RegDeleteTreeW`로 흔적도 없이 삭제할 것.

### 🛑 설치 프로그램(EasyInstall)의 실행 중 잠긴 DLL(`ERROR_SHARING_VIOLATION`) 갱신 맹점 방지 원칙
- **실제 실수**: 윈도우 탐색기(`explorer.exe`)가 셸 확장 DLL(`EasyZipShell.dll`)을 로드하고 있을 때, 인스톨러(Setup.exe)가 단순히 파일 쓰기 실패(`32`) 시 파일을 건너뛰어버려(기존 파일 재사용) 코드와 바이너리를 수정했음에도 구버전 DLL이 시스템에 영구 방치됨.
- **방지 원칙**:
  - 인스톨러에서 대상 DLL/바이너리가 프로세스에 의해 잠겨 `ERROR_SHARING_VIOLATION` 또는 `ERROR_ACCESS_DENIED`가 발생하면, 기존 파일을 `.old_<timestamp>`로 이름 변경(`MoveFileExW`)하고 `MOVEFILE_DELAY_UNTIL_REBOOT`로 재부팅 시 삭제를 예약한 뒤 신규 DLL을 즉시 추출/생성하여 100% 최신 바이너리로 교체할 것.

### 📜 Windows 리소스 스크립트(.rc) 문자열 내 큰따옴표 이스케이프 (`RC2116`, `RC2114`)
- **실제 실수**: `.rc` 파일의 대화상자 컨트롤 캡션 텍스트에 큰따옴표를 포함할 때 C/C++ 이스케이프(`\"`)를 사용하여 `fatal error RC2116: expecting number for ID` 및 `RC2114: expected control class name` 컴파일 실패 발생.
- **방지 원칙**: RC 스크립트 문자열 내부에서 큰따옴표(`"`)를 표현할 때는 C++ 스타일의 역슬래시(`\"`)가 아니라 반드시 **연속 두 개(`""`, 예: `"""{파일명}""에 압축 풀기"`)**를 사용하거나 대괄호(`[{파일명}]`) 등으로 표기할 것.

### 🧠 반디집 호환 스마트 압축 풀기("알아서 풀기") 최상위 폴더 구조 분석 및 셸 메뉴 분기 원칙
- **방지 원칙**:
  1. **알아서 풀기 (Smart Extract)**: 압축 파일 내부 엔트리를 스캔하여 최상위 디렉터리가 단 1개뿐이고 루트 레벨에 독립 파일이 없는 경우(`topLevelRoots.size() == 1 && !hasRootFiles`)에만 상위 폴더(`parentDir`)에 직접 풀고, 그 외(루트 파일 다수, 폴더 복수 개)에는 아카이브 파일명 폴더(`parentDir\{파일명}\`)를 생성하여 풀어야 불필요한 이중 폴더 생성을 완벽 방어함.
  2. **단일 vs 다중 파일 우클릭 메뉴 분기**:
     - 최상단: `여기에 압축 풀기(&X)` (사용자 설정 체크 시 1위로 노출)
     - 기본 노출: `알아서 풀기(&A)`
     - 그 다음: 단일 파일인 경우 `"{파일명}\"에 압축 풀기(&E)`, 다중 선택인 경우 `각각의 폴더에 압축 풀기(&E)`로 명확히 분기.
  3. **셸 확장 inproc 설정 동기화**: `EasyZipShell.dll`이 탐색기 메뉴 팝업 시마다 무거운 IPC나 디스크 파일 I/O를 하지 않도록 `HKCU\Software\EasyZip\Shell` 레지스트리에 On/Off 플래그를 실시간 동기화하여 0ms 렌더링 성능을 보장할 것.

### 🎛️ 아카이버 메인 윈도우 UI/UX 미니멀리즘 원칙 (핵심 버튼 중심 정돈)
- **방지 원칙**: 빠른 뷰잉 및 압축 해제에 집중할 수 있도록 메인 툴바에는 오직 **`[압축 풀기]`**와 **`[설정]`** 딱 2개 버튼만 정갈하게 배치하고, 메뉴 바에서도 불필요한 사족 버튼(열기, 압축하기, 테스트, 삭제)을 깔끔하게 제거하여 직관적인 미니멀 UI를 유지할 것.

### ⚡ 대용량 아카이브 압축 해제 시 UI 갱신 스로틀링(Throttling) 필수 원칙
- **실제 실수**: `ArchiveEngine`의 `archive_read_data_block` 루프 내에서 매 블록(8KB~16KB)마다 UI 진행률 콜백(`onProgress`)을 호출하여 `SetDlgItemTextW` 및 `PeekMessageW` 메시지 펌프를 100만 번 이상 실행함. 이로 인해 CPU가 UI 메시지 루프 처리에 갇혀 압축 해제 I/O 속도가 바닥으로 곤두박질치는 치명적 병목 발생.
- **방지 원칙**:
  1. 압축 해제 루프 내부에서는 시간(`msElapsed >= 60ms`) 및 바이트(`processedBytes >= 2MB`) 기반 스로틀링을 필수로 적용하여 초당 최대 16회 수준으로만 UI를 갱신할 것.
  2. 디스크 쓰기 시 `FILE_FLAG_SEQUENTIAL_SCAN` 플래그를 적용하여 Windows 커널의 순차적 캐시 프리페칭을 극대화할 것.
- **추가 실수 (2026-12-01, v1.2.8)**: 위와 동일한 미스로틀링 버그가 `UnrarEngine`에도 그대로 있었음. `UCM_PROCESSDATA` 콜백이 압축 해제 블록마다 `onProgress`를 호출했는데 스로틀링이 전혀 없어, 54GB RAR(`F:\downloads\download (1).rar`) 풀 때 EasyZip 1시간 vs Bandizip 8분으로 벌어짐. libarchive 경로만 고치고 RAR 경로는 빠뜨린 것.
  - **수정**: `UnrarEngine`의 `UCM_PROCESSDATA`에 100ms/2MB 스로틀링 + 완료 시 강제 최종 갱신 적용 (취소 체크는 매 콜백 그대로 유지). `ProgressDlg::UpdateProgress`에도 50ms 안전망 스로틀 추가 (완료 갱신은 항상 통과).
  - **교훈**: 스로틀링 같은 횡단 관심사는 엔진별로 따로 고치지 말고, 모든 엔진이 거치는 공통 지점(`ProgressDlg::UpdateProgress`)에도 반드시 안전망을 둘 것.

### ⚡ 병렬(멀티스레드) 압축 해제 원칙 (2026-12-01, v1.3.0)
- **배경**: 54GB RAR(`F:\downloads\download (1).rar`, 223,257개 파일, RAR5 비솔리드) 풀 때 스로틀링만으로는 1시간→여전히 느림. 사용자 요구: "멀티 쓰레드, 자체 모듈제작" + "rar뿐아니고 모든 압축해제에 적용가능하면 적용할 것".
- **설계**:
  1. **RAR (`UnrarEngine`)**: 파일 목록을 읽어 솔리드 여부 확인 (`RHDF_SOLID=0x10`). 비솔리드 + 파일 8개 이상이면 스레드 수 = min(하드웨어 코어, 16, 파일 수)개 워커. 각 워커가 자기 UnRAR 핸들을 열고 자기 구간(연속 인덱스)만 추출. 솔리드 아카이브는 순차 유지 (공유 압축 스트림이라 워커가 구간 앞부분을 중복 압축 해제하게 됨).
  2. **libarchive 경로 (`ArchiveEngine`, ZIP/TAR/ISO/CAB 등)**: 병렬은 `archive_filter_code(a,0) == ARCHIVE_FILTER_NONE` 이고 포맷이 7ZIP이 아닐 때만. tar.gz/bz2/xz는 단일 스트림이라 병렬 불가 → 순차 유지. 암호는 호출 스레드에서 1회만 묻고 워커는 저장된 암호만 사용 (워커 스레드에서 UI 프롬프트 금지 — `LibarchiveWorkerPassphraseCallback`은 프롬프트 없음).
  3. **7z (`SevenZipEngine`)**: 7za.exe 자체가 LZMA2 압축 해제에 멀티스레드를 이미 사용하므로 단일 프로세스 유지. 멀티 프로세스 7z는 후속 과제.
- **실제 실수 — 워커 스레드 UI 콜백 데드락**: 첫 병렬 테스트에서 파일 13개(워커당 1개) 추출 후 멈춤. 원인: MainWindow가 UI 스레드에서 추출을 동기 호출하고 `join()`으로 대기하는데, 워커가 `onProgress` → `ProgressDlg::UpdateProgress` → `SendDlgItemMessageW`로 UI 스레드가 소유한 다이얼로그에 메시지를 보내 UI 스레드가 워커를 기다리고 워커가 UI 스레드를 기다리는 교착.
  - **수정**: 병렬 모드에서는 워커가 원자 카운터(atomic)만 갱신하고, 호출(UI) 스레드가 `MsgWaitForMultipleObjects(50ms, QS_ALLINPUT)` + `PeekMessageW` 펌프로 대기하며 100ms마다 직접 `ReportProgress` 호출. 순차 모드는 기존처럼 콜백에서 직접 보고 (`reportFromCallback` 플래그로 구분).
- **실제 실수 — 디버그 로그 제거 시 정규식 과다 삭제**: 임시 `DbgLog` 제거용 정규식(`^.*DbgLog\(.*$`)이 여러 줄짜리 `DbgLog(...)` 호출의 첫 줄만 지우고 연속 줄을 남겨 `error C2059: 구문 오류: ')'` 빌드 실패 발생. **교훈**: 여러 줄 호출이 있는 함수는 정규식으로 지우지 말고, 호출 단위로 직접 확인할 것.
- **실제 실수 — PowerShell `Start-Process -ArgumentList` 경로 분리**: 공백/괄호 포함 경로(`F:\downloads\download (1).rar`)를 `-ArgumentList`로 넘기면 공백에서 잘려 `F:\downloads\download`로 인식되어 1.1초 만에 0개 파일로 종료됨. **PC 테스트 실행은 반드시 `cmd /c ""<exe>" -xd "<path>""` 형태로 할 것.**
- **실제 실수 — PowerShell `&` 연산자는 GUI 앱을 기다리지 않음**: `& EasyZip.exe -xd ...`는 즉시 반환하므로 뒤에 파일 개수를 세면 0개로 나옴. **테스트는 `cmd /c`로 실행하고, 완료 후 별도로 파일 개수를 확인할 것.**
- **검증 결과 (2026-12-01)**: 54GB RAR 병렬 12스레드 — 4분 만에 129,881개 파일 / 47.8GB 추출 → 전체 88.2GB 기준 약 7~8분 예상 (기존 1시간, Bandizip 8분과 동급). ZIP 병렬 — 500개 파일 / 1GB 테스트 ZIP 500/500개 정확히 추출 확인. 디버그 로그는 제거 완료, 버전 1.3.0.

### 🔗 원클릭 파일 연결 (UserChoice Hash) 원칙 (2026-12-02, v1.4.0)
- **배경**: Windows 10/11에서 기본 앱은 `HKCU\...\Explorer\FileExts\<.ext>\UserChoice`의 ProgId + **Hash**로 관리됨. Hash는 확장자 + 사용자 SID + ProgId + UserChoice 키 최종 쓰기 시간(분 단위 절삭) + 고정 문자열("User Choice set via Windows User Experience {D18B6DD5-6124-4341-9318-804003BAFA0B}")을 소문자로 이어붙여 MD5 후 두 개의 스크램블 함수로 섞어 Base64한 값. Hash 없이 ProgId만 쓰면 윈도우가 변조로 보고 연결을 초기화함 — 그래서 기존 `RegisterExtension`(ProgId 등록만)으로는 윈도우 11에서 기본 앱이 안 됐고, 사용자가 설정 앱에서 직접 골라야 했음. 반디집은 이 Hash 알고리즘을 직접 구현해서 한 번 클릭으로 전부 연결함.
- **구현** (`src/core/UserChoiceHash.{h,cpp}` — Mozilla `WindowsUserChoice.cpp` / PS-SFTA / SetUserFTA 공개 알고리즘을 포팅, `bcrypt.lib` + `crypt32.lib` 링크, `NT_SUCCESS`는 `<winternl.h>` 필요):
  1. `GenerateHash` — 위 알고리즘 그대로 (입력 문자열은 null 종단자 포함 UTF-16 바이트로 MD5, 8바이트 블록 단위 처리, 불완전한 꼬리 블록 무시).
  2. `SetUserChoice` — UserChoice 키 삭제 후 재생성 (키 ACL이 Set Value를 거부하므로), ProgId 쓰기 → 최종 쓰기 시간 읽기 → Hash 계산 → Hash 쓰기 → `IsHashValid`로 검증, 분 경계 넘기면 최대 5회 재시도.
  3. `FileAssociation::SetDefaultForExtension` — `RegisterExtension`(ProgId 등록) + `SetUserChoice(EasyZip.Archive)`.
  4. `FileAssociation::IsExtensionRegistered` — 이제 UserChoice ProgId만 보고 판단 (HKCU\Software\Classes 폴백 제거 — 그건 기본 앱이 아니라 ProgId 매핑이라 체크박스가 "연결됨"으로 잘못 표시됐음).
- **UI** (설정 > 파일 연결 탭, `IDD_SETTINGS`): 체크박스로 고른 형식만 연결하는 **"선택 연결" 버튼** (작게, 70×16) 추가. 기존 "Windows 11 기본 앱 설정 열기..." 버튼은 **"기본 앱 설정"으로 짧게 줄여 작게 유지** (폴백으로 설정 앱 열기만 함). 확인(IDOK)도 체크된 형식에 `SetDefaultForExtension` 적용. **최초 실행** 시 이미 `MainWindow`에서 `.zip` 미연결이면 설정 다이얼로그(파일 연결 탭)를 띄우므로, 첫 실행에 바로 선택 연결창이 뜸.
- **검증 결과 (2026-12-02, 실제 PC Windows 11 24H2)**: 공개 테스트 벡터(`.3g2`, SID `S-1-5-21-819709642-920330688-1657285119-500`, `WMP11.AssocFile.3G2`, FILETIME `01d4d98267246000`) → `PCCqEmkvW2Y=` **일치**. 실제 `.alz`에 `SetUserChoice` → ProgId `EasyZip.Archive` + Hash `cexhpoUiBwM=` 기록, `IsHashValid` **true**. 즉 클래식 v1 Hash가 이 PC(24H2)에서 그대로 통함. **주의**: 24H2의 `UserChoiceLatest`(머신 바인딩 Hash)가 활성화된 PC에서는 v1 Hash가 무시될 수 있음 — 연결이 안 풀리면 그게 원인일 가능성 있음. UCPD.sys는 .pdf/.http/.https만 보호하고 압축파일 확장자는 대상이 아니므로 레지스트리 쓰기 자체는 됨.
- **실제 실수 — `NT_SUCCESS` 식별자 없음**: 처음에 `<winternl.h>`를 빼먹어 `error C3861: 'NT_SUCCESS'` 빌드 실패. **교훈**: BCrypt 코드를 쓸 때는 `<winternl.h>`를 함께 포함할 것.
- **실제 실수 — 연결 목록에 5개 형식 누락 (2026-12-02)**: `GetSupportedExtensions()`에는 15개(.zip .7z .rar .alz .egg .tar .gz .tgz .bz2 .tbz2 .xz .txz .iso .cab .001)가 다 있는데, 설정 다이얼로그 체크박스는 10개만 있었음. `.001`(7za로 분할 압축 해제), `.cab`/`.tgz`/`.tbz2`/`.txz`(libarchive)가 풀리는데도 연결 목록에 없어서 사용자가 지적. **교훈**: 지원하는 형식을 추가/확인할 때는 백엔드(`GetSupportedExtensions`, 엔진 디스패치)와 설정 UI 체크박스 목록을 함께 확인할 것. 5개 체크박스 추가 (4행 그리드로 재배치, "GZ / TGZ (.gz)" 라벨은 "GZ (.gz)"로 정리 — .tgz는 별도 체크박스). 버전은 그대로 1.4.0 (UI 누락 수정).

### 🧩 다운로드 중단/손상된 아카이브(Truncated) 감지 및 명확한 오류 안내 원칙
- **실제 실수**: 다운로드가 중단된 대용량 파일(예: 9.28GB 선언, 5.32GB만 수신)을 풀 때 libarchive가 파일 끝에서 `ARCHIVE_EOF`를 반환하자, 선언된 크기 대비 턱없이 부족하게 풀렸음에도 불구하고 성공으로 오인하여 경고 없이 종료됨.
- **방지 원칙**: 엔트리 헤더에 선언된 크기(`archive_entry_size`)가 유효한 일반 파일에서 실제 추출 바이트가 선언 크기보다 작게 끝난 경우, 즉시 손상/잘린 파일(Truncated)로 판정하고 사용자에게 명확한 오류/경고 대화상자(`선언 크기 vs 실제 크기`)를 출력할 것.

### 📁 탐색기 마우스 우클릭 메뉴 최상단 [새 폴더 만들기] 전역 노출 및 무창(Silent) 생성 원칙
- **실제 실수**:
  1. 새 폴더를 만든 후 편리하게 선택해주겠다는 명목으로 `SHOpenFolderAndSelectItems`를 호출하여, 새 폴더를 만들 때마다 **불필요한 새 파일 탐색기 창이 계속 팝업**되어 사용자를 몹시 불쾌하게 만듦.
  2. 동적 COM 셸 확장(`IShellExtInit` / `IContextMenu`)에만 의존하여 구현했더니, 바탕화면 빈 공간이나 폴더 빈 공간에서 타사 정적 동사(AnyCode, CMD 등)에 밀리거나 파일 선택 시에만 팝업되는 편차가 발생함.
- **방지 원칙**:
  1. **무창 고속 생성 (Silent & Instant)**: 새 폴더 생성 시 `SHOpenFolderAndSelectItems`를 절대 호출하지 말 것! 순수하게 `CreateDirectoryW`로 폴더 생성 후 `SHChangeNotify(SHCNE_MKDIR, SHCNF_PATHW, ...)` 및 `SHChangeNotify(SHCNE_UPDATEDIR, ...)` 2개 알림만 전송하고 0.01초 만에 조용히 프로세스를 종료할 것. 이렇게 해야 현재 열려있는 창에서 조용히 폴더가 나타나며 새 창이 절대 뜨지 않음.
  2. **정적 Shell Verbs와 `Position="Top"` 필수 등록**:
     - 바탕화면/폴더 빈 공간: `Software\Classes\Directory\Background\shell\EasyZip.NewFolder`
     - 폴더 우클릭: `Software\Classes\Directory\shell\EasyZip.NewFolder`
     - 파일 우클릭: `Software\Classes\*\shell\EasyZip.NewFolder`
     - 모든 키에 `Position = "Top"` 문자열 값을 등록하여, Windows Shell 컨텍스트 메뉴의 **절대 최상단(Index 0, 첫 번째 줄)**에 영구 고정시킬 것.
  3. **바탕화면 중복 등록 방지**: `Directory\Background`는 일반 폴더 빈 공간과 바탕화면 빈 공간을 모두 커버하므로, `DesktopBackground`에 추가로 등록하면 바탕화면 우클릭 시 메뉴가 2개 중복 노출됨. 반드시 `Directory\Background` 1개만 등록하여 중복을 차단할 것.
  4. 환경설정의 `GetMenuNewFolder()` On/Off 상태에 따라 위 정적 동사 키들을 즉시 등록하거나 `RegDeleteTreeW`로 완전 삭제하여 사용자 설정을 100% 동기화할 것.

### 📁 Windows 탐색기 표준 시스템 폴더 아이콘 추출 시 드라이브 루트(`C:\\`) 지정 맹점
- **실제 실수**: `SystemIconHelper`에서 폴더 아이콘을 시스템 이미지 리스트에서 조회할 때 `SHGetFileInfoW(L"C:\\", FILE_ATTRIBUTE_DIRECTORY, ...)`를 호출하여, 일반 노란색 서류철 폴더 아이콘이 아니라 **C: 로컬 디스크(하드 드라이브) 아이콘**을 바인딩함. 이로 인해 리스트뷰와 트리뷰의 모든 폴더가 드라이브 아이콘으로 출력되는 심각한 시각적 버그 발생.
- **방지 원칙**:
  1. 가상 폴더의 순수한 탐색기 노란색 폴더 아이콘을 가져올 때는 절대 드라이브 문자(`C:\`)를 넘기지 말고, 반드시 `L"folder"` (또는 `SIID_FOLDER`) 가상 디렉터리 경로를 전달할 것.
  2. 확장자가 없는 파일의 경우에도 `.tmp` 등을 임의로 붙이지 말고 순수 기본 파일(`L"dummy"`)로 조회하여 윈도우 기본 문서 아이콘을 정확하게 매핑할 것.

### 🚫 '여기에 압축 풀기' 기본값 OFF(Unchecked) 엄수 원칙
- **방지 원칙**: '여기에 압축 풀기'는 여러 파일이 뒤섞여 폴더/바탕화면을 어지럽힐 위험이 크므로 절대 기본 활성화하지 말 것. 기본 압축 풀기 메뉴는 오직 **`알아서 풀기(&A)`**와 **`각각의 폴더에 압축 풀기(&E)`** 2가지만 기본 ON(체크)으로 유지하고, `여기에 풀기`는 사용자가 환경설정에서 수동 체크하기 전까지 무조건 0(OFF)을 유지할 것.

### 🚫 설치/삭제 시 탐색기(explorer.exe) 강제 종료 및 작업표시줄 깜빡임 절대 금지 원칙 (무간섭 Rename-on-Replace)
- **실제 실수**:
  - `EasyZipShell.dll`이 탐색기에 잠겨 있을 때 파일 쓰기/삭제 실패를 피하겠다고 인스톨러/언인스톨러에서 `explorer.exe`를 강제로 종료함. 이로 인해 설치/삭제할 때마다 작업표시줄이 사라지고 화면이 깜빡거리며 열려있던 탐색기 창이 닫혀 사용자 경험을 심각하게 훼손함.
- **방지 원칙**:
  1. **탐색기 프로세스 강제 종료 절대 금지**: 어떤 경우에도 `explorer.exe`를 임의로 종료하거나 작업표시줄을 사라지게 만들지 말 것.
  2. **설치 시 무간섭 리네임 교체 (Rename-on-Replace)**: 탐색기가 기존 DLL을 물고 있어 `CreateFile`이 막히면(`ERROR_SHARING_VIOLATION`), 윈도우 표준 기술인 `MoveFileExW(..., tempOld, MOVEFILE_REPLACE_EXISTING)`로 파일 이름을 임시명(`.old_<timestamp>`)으로 바꾼 후 신규 DLL을 바로 생성하고, 임시 파일은 `MOVEFILE_DELAY_UNTIL_REBOOT`로 시스템 재부팅 시 자동 정리되도록 예약할 것. 이렇게 하면 탐색기나 작업표시줄을 전혀 건드리지 않고 0초 만에 조용히 최신 버전으로 교체됨.
  3. **삭제 시 안전 삭제 및 재부팅 정리 예약**: 언인스톨러에서 잠긴 DLL은 `.deleted`로 리네임 및 `MOVEFILE_DELAY_UNTIL_REBOOT`로 예약하고, `--unregister`와 `SHChangeNotify(SHCNE_ASSOCCHANGED)`를 호출하여 탐색기를 끄지 않아도 마우스 우클릭 메뉴가 그 즉시 사라지도록 할 것.

### 📁 IContextMenu 구현 시 Explorer의 `indexMenu` 슬롯 준수 및 임의 위치(Position 0) 침범 금지 원칙
- **실제 실수**: 사용자의 "최상단 노출" 요구에 맞춰 탐색기가 전달한 공식 슬롯(`indexMenu`)을 무시하고 컨텍스트 메뉴의 `0`번 위치에 메뉴를 강제 삽입함. Windows Shell은 `0`번을 시스템 예약 기본 동사(Open, Play 등) 슬롯으로 취급하므로, 탐색기 메뉴 렌더러가 슬롯 침범 항목을 유효하지 않은 것으로 간주하여 통째로 필터링/드롭하거나 덮어써서 **어떤 상황에서도 새 폴더 메뉴가 화면에 전혀 나타나지 않는 대참사** 발생.
- **방지 원칙**:
  1. IContextMenu 구현 시 모든 메뉴 항목(새 폴더 만들기 포함)은 반드시 **Explorer가 할당한 `indexMenu` 위치부터 순차적으로 삽입(`InsertMenuItemCustom(hmenu, indexMenu++, id++, ...)`)**할 것.
  2. EasyZip 메뉴 그룹 내에서의 최상단 배치는 `indexMenu`의 맨 첫 번째 자리에 [새 폴더 만들기(&N)]를 삽입하고 그 바로 뒤에 구분선(`MF_SEPARATOR`)을 추가함으로써 100% 완벽하게 달성됨.
  3. `InsertMenuItemW` 호출 시 비트맵 호환 문제로 실패할 경우를 대비하여 순수 텍스트로 즉각 재시도하는 Fallback을 갖출 것.
  4. 반환값 HRESULT는 반드시 실제 사용된 ID 개수인 `MAKE_HRESULT(SEVERITY_SUCCESS, 0, (USHORT)(id - idCmdFirst))`를 반환할 것.

### 🔄 인스톨러/언인스톨러의 셸 메뉴 및 레지스트리 자동 연동 원칙 (`--register` & `--unregister`)
- **실제 실수**:
  1. 인스톨러(`InstallerWizard.cpp`)가 파일 복사 후 `--register`를 호출하지 않아, 사용자가 프로그램을 수동으로 1회 실행하기 전까지는 탐색기 마우스 우클릭 메뉴가 전혀 나타나지 않음.
  2. 언인스톨러(`Uninstaller.cpp`)가 프로그램 삭제 시 `--unregister`를 호출하지 않고 파일만 삭제하여, 레지스트리에 정적 셸 동사(`새 폴더 만들기` 등)와 COM 셸 확장이 그대로 남아 사용자가 삭제 후에도 우클릭 시 빈 껍데기 메뉴를 보게 됨.
- **방지 원칙**:
  1. **설치 시 (`InstallerWizard`)**: 파일 복사 완료 후 무창(`CREATE_NO_WINDOW`)으로 `mainExe --register`를 자동 실행하여, 설치 즉시 프로그램을 켜지 않아도 탐색기 우클릭 메뉴(`새 폴더 만들기(&N)`, 압축/해제 등)가 100% 활성화되도록 할 것. 탐색기를 재시작하지 않고 `SHChangeNotify(SHCNE_ASSOCCHANGED)`만 전송할 것.
  2. **삭제 시 (`Uninstaller`)**: 폴더 삭제 전 `mainExe --unregister`를 우선 실행하고, fail-safe 직접 레지스트리 정리 및 잠긴 DLL의 리네임/재부팅 삭제 예약으로 폴더를 정리할 것. 삭제 후 `SHChangeNotify(SHCNE_ASSOCCHANGED)`로 탐색기를 끄지 않고도 우클릭 메뉴에서 흔적도 없이 100% 즉시 사라지게 할 것.

### 📁 마우스 우클릭 [새 폴더 만들기] 메뉴 아이콘 표준화 (`shell32.dll,3`)
- **방지 원칙**: 마우스 우클릭 메뉴의 `새 폴더 만들기(&N)`에는 아카이버 전용 실행 파일 아이콘(`EasyZip.exe,0`)을 쓰지 말고, 윈도우 공식 표준 노란색 서류철 폴더 아이콘인 **`shell32.dll,3`**을 지정하여 탐색기 기본 기능처럼 자연스럽고 직관적인 UI를 제공할 것.

### 🗂️ 메인 윈도우 [압축 풀기] 시 대상 폴더 지정 대화상자(`IFileOpenDialog`) 필수 팝업 원칙
- **실제 실수**: 메인 프로그램 창에서 툴바의 [압축 풀기]를 눌렀을 때, 대상 경로를 묻지 않고 현재 압축 파일 위치에 임의로 폴더를 생성하여 곧바로 풀어버려 사용자가 원치 않는 위치에 파일이 풀리는 문제 발생.
- **방지 원칙**:
  1. 메인 윈도우에서 압축을 풀 때는 곧바로 풀지 말고, 반드시 최신 윈도우 표준 폴더 브라우저인 **`IFileOpenDialog` (`FOS_PICKFOLDERS`)**를 팝업하여 사용자가 압축을 풀 대상 폴더를 직접 확인하고 선택할 수 있도록 할 것.
  2. 기본 위치는 최근 푼 폴더(`GetLastExtractDir()`) 또는 압축 파일이 위치한 폴더를 기본값으로 지정하여 탐색 편의성을 높일 것.
  3. 사용자가 [취소]를 누른 경우 압축 해제를 진행하지 않고 안전하게 작업을 즉시 중단할 것.

### 🗜️ 윈도우 공식 압축 파일 아이콘(`zipfldr.dll,101`) 표준화 및 메인 트리뷰 루트 노드 아이콘 일치 원칙
- **실제 실수**:
  1. 메인 윈도우 좌측 폴더 트리뷰(`BuildFolderTree`)에서 최상위 루트 노드는 열려있는 압축 파일 자체(`m_archivePath`)를 나타냄에도 불구하고, 일반 폴더 아이콘(`folderIcon`, `folderOpenIcon`)을 매핑하여 사용자가 압축 파일인지 일반 디렉터리인지 시각적으로 구분하기 어렵게 만듦.
  2. 프로그램 대표 아이콘 및 압축 연결 확장자 아이콘이 윈도우 공식 지퍼 압축 폴더 아이콘과 달라 통일감이 떨어졌음.
- **방지 원칙**:
  1. **윈도우 공식 압축 파일 아이콘 추출**: Windows 기본 지퍼 압축 폴더 공식 아이콘은 `C:\Windows\System32\zipfldr.dll`의 리소스 ID `101`(`HKEY_CLASSES_ROOT\CompressedFolder\DefaultIcon`)에 정의되어 있음. 이를 256×256부터 16×16까지 8단계 32-bit RGBA 멀티 해상도로 추출하여 `EasyZip.ico` 및 설치 리소스에 패키징할 것.
  2. **트리뷰 루트 노드 아이콘 일치**: 좌측 트리뷰의 루트 노드는 열려있는 압축 파일 자체를 의미하므로, `SystemIconHelper::GetArchiveIconIndex()`를 통해 시스템 이미지 리스트(`m_hImageListSmall`)에 추가된 공식 압축 파일(지퍼) 아이콘 인덱스를 `tvis.item.iImage` 및 `iSelectedImage`로 반드시 지정할 것.
  3. 일반 하위 폴더 노드들만 `folderIcon` / `folderOpenIcon`을 적용하여 아카이브 루트와 내부 폴더 계층 구조의 명확성과 직관적인 UX를 제공할 것.

### 🚫 윈도우 기본 [압축 풀기] 메뉴 충돌 방지 및 설치/삭제 시 조건부 차단·복원 원칙 (`Shell Extensions\Blocked`)
- **실제 상황 및 문제**:
  - 서드파티 압축 프로그램을 설치하고 연결하더라도, Windows Shell은 시스템 확장자 연결(`SystemFileAssociations`)을 통해 `zipfldr.dll`의 컨텍스트 메뉴 핸들러를 계속 로드함.
  - 이로 인해 압축 파일 우클릭 시 Windows 기본 "압축 풀기..."(또는 "모두 압축 풀기...")가 EasyZip 메뉴와 중복 노출되어 사용자에게 혼란과 피로감을 줌.
- **방지 원칙**:
  1. **표준 셸 확장 차단 정책 활용 (`Shell Extensions\Blocked`)**: 시스템 파일 훼손이나 관리자 권한(HKLM) 강제 없이, Windows Shell이 공식 지원하는 사용자 단위 셸 확장 차단 키인 `HKCU\Software\Microsoft\Windows\CurrentVersion\Shell Extensions\Blocked`를 사용할 것.
  2. **차단 대상 CLSID 2종 일괄 제어**:
     - `{b8cdcb65-b1bf-4b42-9428-1dfdb7ee92af}` : Windows 기본 ZIP '압축 풀기' (`Compressed (zipped) Folder Context Menu`)
     - `{EE07CEF5-3441-4CFB-870A-4002C724783A}` : Windows 11 신규 아카이브(7z, RAR, TAR 등) '압축 풀기' (`Compressed Archive Folder Context Menu`)
  3. **설치/등록 시 차단 (`FileAssociation::BlockWindowsDefaultZipMenu(true)`)**: `RegisterAll()` 및 `RegisterShellMenu()` 호출 시 위 2개 CLSID를 `Blocked` 키에 등록하여 Windows 기본 메뉴를 완전 차단할 것.
  4. **삭제/해제 시 100% 원상 복구 (`FileAssociation::BlockWindowsDefaultZipMenu(false)`)**: `UnregisterAll()` 및 `UnregisterShellMenu()` 호출 시 `RegDeleteValueW`로 위 CLSID들을 삭제하고, `Uninstaller.cpp`에서도 2중 Fail-Safe로 값을 제거하여 프로그램 삭제 시 윈도우 기본 압축 풀기 메뉴가 즉시 정상 복원되도록 보장할 것.
  5. 변경 후에는 `SHChangeNotify(SHCNE_ASSOCCHANGED)`를 호출하여 탐색기 프로세스를 끄지 않고도 즉각 반영할 것.

### 📦 외부 C/C++ 서드파티 라이브러리(libarchive) 배포 DLL 명칭 불일치 맹점 및 단일화 원칙
- **실제 실수**:
  - `EasyZip.exe`가 링크하는 `libarchive.lib`의 실제 내부 Import 모듈명이 `archive.dll`로 선언되어 있었음.
  - 그러나 프로젝트와 배포 패키지(`dist\EasyZip`)에는 `libarchive.dll`이라는 이름으로 패키징하여, 개발자 PC에서는 우연히 환경변수 PATH(Anaconda 등)에 있던 `archive.dll`이 로드되어 정상 동작했으나, **클린 PC에 설치했을 때 "archive.dll이 없어 코드 실행을 진행할 수 없습니다"라는 치명적 로더 오류가 발생**함.
  - 게다가 이에 대한 초기 해결책으로 `archive.dll`과 `libarchive.dll` 두 개를 중복 복사하여 배포하겠다는 황당한 제안을 하여 불필요한 용량 낭비(3.5MB 중복)를 초래할 뻔함.
- **방지 원칙**:
  1. **Import Library 실제 의존성 명칭 검증 (`dumpbin`)**: 서드파티 라이브러리를 동적 링크할 때는 파일명이 아닌 Import Library 내부의 DLL 선언명(`dumpbin /archivemembers xxx.lib` 또는 `dumpbin /dependents exe`)을 반드시 사전에 확인하여 실제 시스템 로더가 찾는 DLL 이름을 정확히 확인할 것.
  2. **단일 원본 DLL 파일명 정규화**: 불필요한 중복 복사(3.5MB 2개 배포 등)는 절대 금지하며, `third_party\libarchive\bin\archive.dll`, `EasyZip.vcxproj`의 PostBuildEvent 복사 명령, 그리고 `dist\EasyZip` 스테이징 폴더 전체에서 **오직 단 하나의 정식 파일명인 `archive.dll`로 일원화**하여 1개만 정갈하게 배포할 것.
  3. **클린 환경 격리 테스트 필수**: 개발자 PC 환경변수(PATH) 오염으로 인한 오탐을 방지하기 위해, 바이너리 검증 시 반드시 `set PATH=C:\Windows\system32`와 같이 격리된 PATH 환경에서 실행 테스트를 수행하여 누락된 DLL이 없는지 100% 확증할 것.

### 📚 분할 압축(Multi-volume Split) 아카이브 볼륨 단절 방지 및 자동 연속 해제 원칙 (`archive_read_open_filenames_w`)
- **실제 실수**:
  - `archive_read_open_filename_w` 단일 파일 API만 사용하여 아카이브를 열었기 때문에, 대용량 분할 압축(예: `Shadow of the Colossus.part1.rar` ~ `part6.rar`)을 풀 때 첫 번째 볼륨(2GB) 끝에 도달하자 다음 조각을 이어받지 못하고 EOF(0바이트)를 만나 `Too small block encountered (0 bytes)` 치명적 에러를 뿜으며 해제가 중단됨.
  - 또한 사용자가 탐색기에서 다수의 분할 파트(`part1`~`part6`)를 한꺼번에 다중 선택하여 우클릭 압축 풀기를 지시했을 때, 동일 분할 세트에 대한 중복 제거가 없어 동일 아카이브를 파트 개수만큼 중복으로 풀어버릴 위험이 있었음.
- **방지 원칙**:
  1. **다중 볼륨 자동 수집 (`PathHelper::GetVolumeFiles`)**: 현대식 RAR(`.part1.rar`..), 7z/분할 번호(`.001`..), 구형 WinRAR(`.rar`, `.r00`..), PKZIP 분할(`.z01`..`.zip`) 등 분할 압축 패턴을 자동 감지하여, 사용자가 어떤 파트를 열더라도 항상 1번 볼륨부터 N번 볼륨까지 연속된 전체 파일 목록을 올바른 순서로 수집할 것.
  2. **다중 볼륨 통합 오픈 (`ArchiveEngine::OpenArchiveRead`)**: 분할 볼륨이 2개 이상 감지되면 단일 파일 API 대신 `archive_read_open_filenames_w`에 NULL-terminated 볼륨 경로 배열을 전달하여, libarchive가 볼륨 경계를 투명하게 넘나들며 100% 완전 해제되도록 할 것.
  3. **다중 선택 중복 해제 필터링 (`FilterMultiVolumeDuplicates`)**: 탐색기에서 사용자가 분할 볼륨 여러 개를 동시에 선택하더라도 동일 아카이브 세트는 대표 볼륨(part1) 1개로 일원화 필터링하여 중복 해제 폭주를 원천 차단할 것.

### 📂 폴더 전용 선택 대화상자(`SHBrowseForFolderW`) 및 메인 창 스마트 압축 풀기 원칙
- **UI/UX 개선 배경**:
  - `IFileOpenDialog`(`FOS_PICKFOLDERS`)는 파일 목록까지 함께 노출되는 탐색기 창 형태로 표시되어 사용자가 폴더 선택 시 혼란을 느낌.
  - 메인 프로그램 창의 [압축 풀기] 버튼이 선택한 폴더에 무조건 파일들을 직접 풀어버려, 최상위에 여러 파일이 있는 압축 파일의 경우 사용자가 지정한 폴더에 파일들이 어지럽게 흩뿌려지는 문제 발생.
- **방지 및 구현 원칙**:
  1. **순수 폴더 트리 전용 브라우저(`SHBrowseForFolderW`) 표준화**: 파일이 일절 노출되지 않는 디렉터리 트리 전용 대화상자를 사용하고, `BFFM_INITIALIZED` 메시지에서 `BFFM_SETSELECTIONW`를 전송하여 최근 작업 폴더(또는 아카이브 폴더)가 자동 포커싱되도록 할 것.
  2. **메인 창 [알아서 풀기] 지능형 분기 (`IsSingleFolderArchive`)**:
     - 최상위에 단일 폴더 1개만 있는 아카이브: 대상 폴더에 바로 풀어 이중 폴더(`폴더\폴더`) 생성 방어.
     - 최상위에 복수 파일/폴더가 흩어져 있는 아카이브: 대상 폴더 아래에 압축 파일명 폴더(`targetDir\{파일명}\`)를 자동 생성하여 사용자 작업 공간을 깔끔하게 보호.
     - 완료 후 열리는 대상 폴더 경로도 실제 풀린 최종 디렉터리(`openTargetDir`)로 정확히 동기화할 것.


### 🛡️ 기업 보안 PC(DLP/EDR/GPO)에서의 COM 셸 확장 원천 차단 한계 및 100% 순수 정적 셸 메뉴(Static Verbs) 단일화 원칙
- **실제 실수**:
  - `Shell Extensions\Approved` 등록을 시도했음에도 불구하고, 실제 회사 PC(Privacy-i, DRM, AppLocker, 기업용 GPO 환경)에서는 여전히 `알아서 풀기`, `압축하기` 등 메뉴가 전혀 나타나지 않고 오직 정적 동사였던 `새 폴더 만들기`와 `열기`만 노출되는 현상이 지속됨.
  - 원인:
    1. 일반 권한(asInvoker) 설치 환경에서는 `HKLM\...\Approved`에 쓸 수 있는 권한이 없어 레지스트리 기록 자체가 무시됨.
    2. Privacy-i 등 사내 보안 프로그램과 기업 GPO 정책(`DisableUserShellExtensions = 1`)은 서명되지 않은 임의의 서드파티 DLL(`EasyZipShell.dll`)이 시스템 핵심 프로세스인 `explorer.exe`에 로드(In-process Injection)되는 것 자체를 커널 레벨에서 원천 차단함.
    3. 반면 `새 폴더 만들기`와 `열기`는 DLL을 로드하지 않는 **순수 레지스트리 정적 동사(Static Shell Verbs)**이므로 어떠한 보안 솔루션도 차단하지 못하고 100% 정상 작동함.
- **방지 원칙**:
  1. **골칫거리 COM DLL(`EasyZipShell.dll`) 전면 폐지**: 탐색기 파일 잠김(`ERROR_SHARING_VIOLATION`), 사내 보안 차단, 32/64비트 문제, 복잡한 COM 등록을 유발하는 `EasyZipShell.dll`을 완전히 제거하고, 배포 패키지에서도 제외할 것.
  2. **100% 순수 레지스트리 정적 셸 동사(Static Verbs) 단일화**:
     - `EasyZip.Archive\shell\ExtractSmart` (`알아서 풀기(&A)`) -> `"<exePath>" -xs "%1"`
     - `EasyZip.Archive\shell\ExtractHere` (`여기에 압축 풀기(&X)`) -> `"<exePath>" -x "%1"`
     - `EasyZip.Archive\shell\ExtractFolder` (`폴더에 압축 풀기(&E)`) -> `"<exePath>" -xd "%1"`
     - `*\shell\EasyZip.Compress` & `Directory\shell\EasyZip.Compress` (`EasyZip으로 압축하기(&C)...`) -> `"<exePath>" -c "%1"` (또는 `"%V"`)
  3. **설치 즉시 활성화, 삭제 즉시 완전 정리 (Fail-safe)**:
     - 설치 직후 `--register`로 정적 동사 즉시 등록 및 `SHCNE_ASSOCCHANGED` 전송 (재부팅 불필요).
     - 언인스톨러(`Uninstaller.cpp`) 및 `--unregister` 시 위 모든 정적 키 및 레거시 COM 키를 2중으로 완전히 파기(`RegDeleteTreeW`)하여 단 1개의 찌꺼기도 남기지 말 것.

### 🚫 탐색기 우클릭 메뉴 '열기' 중복 노출 방지 원칙 (ProgID `shell\open` vs COM 셸 확장)
- **실제 실수**:
  - 확장자 연결 ProgID의 `shell\open` 기본 텍스트를 `EasyZip으로 열기(&O)`로 등록한 상태에서, COM 셸 확장(`EasyZipShell.dll`)에서도 단일 파일 우클릭 시 `EasyZip으로 열기(&O)`를 무조건 메뉴에 삽입함.
  - 이로 인해 탐색기 우클릭 메뉴에 동일한 이름의 "EasyZip으로 열기"가 2개씩 중복 노출되어 UI가 지저분해지는 시각적 결함 발생.
- **방지 원칙**:
  1. **표준 기본 동사(`열기(&O)`) 일원화**: ProgID의 `shell\open` 텍스트는 윈도우 표준에 맞춰 순수 **`열기(&O)`**로 등록하여 더블클릭 기본 실행 항목으로 유지할 것.
  2. **서브메뉴 모드 조건부 노출**: `EasyZipShell.dll`에서는 **'하나의 메뉴로 묶어보기'(`s.showSubmenu`) 서브메뉴 모드일 때만** `EasyZip ▶` 폴더 안쪽에 `EasyZip으로 열기(&O)`를 포함하고, 기본 펼침 모드에서는 상단 기본 `열기`와의 중복 방지를 위해 DLL 메뉴 항목에서 완전히 배제할 것.

### 🔐 libarchive 암호화 아카이브 복호화 시 `archive_read_add_passphrase` 상태 머신 위반 에러 방지 및 콜백 단일화 원칙
- **실제 실수**: 암호화된 파일 압축 해제 시 헤더 루프 내부에서 `archive_read_add_passphrase`를 직접 호출하여, `INTERNAL ERROR: Function 'archive_read_add_passphrase' invoked with archive structure in state 'data', should be in state 'new'` 치명적 오류(-30)를 발생시키고 데이터 블록 읽기가 실패하게 만듦.
- **방지 원칙**:
  1. **상태 머신 준수**: `archive_read_add_passphrase`는 반드시 아카이브를 열기 전(`ARCHIVE_STATE_NEW`)에만 호출해야 하며, 아카이브가 열린 후나 헤더 루프 내부에서는 절대로 호출해서는 안 됨.
  2. **콜백 기반 자동 호출 단일화**: libarchive는 복호화 시점에 암호가 필요하거나 기존 암호가 틀렸을 때 스스로 `archive_read_set_passphrase_callback`을 호출함. 따라서 헤더 루프에서 수동으로 콜백이나 패스프레이즈 추가를 시도하지 말고, 오직 등록된 패스프레이즈 콜백 내부에서만 `PasswordDlg::Prompt`로 사용자 입력을 받아 `const char*`로 반환하도록 일원화할 것.
  3. **비밀번호 실패 재시도 처리**: 이전에 암호를 반환했음에도 콜백이 다시 호출된 경우는 암호가 틀려 복호화에 실패한 상황이므로, 캐시된 암호를 비우고 다시 사용자에게 암호 입력창을 띄워 올바른 암호를 입력할 기회를 제공할 것.
  4. **부모 윈도우 명시 전달**: 다이얼로그 호출 시 진행률 창(`progress.GetHwnd()`) 또는 메인 윈도우(`m_hWnd`)를 부모 핸들로 명시 전달하여 암호 입력창이 백그라운드에 묻히지 않고 최상위 모달로 사용자 포커스를 유지하도록 할 것.

### 🖱️ 아카이버 파일 목록에서의 직접 실행(`ShellExecuteW`) 및 OLE 드래그 아웃(`DoDragDrop`, `CF_HDROP`) 원칙
- **실제 실수**:
  1. 메인 창 목록에서 파일 항목을 더블클릭하거나 Enter를 쳤을 때 아무런 반응이 없고, 마우스로 바탕화면이나 다른 폴더 창으로 드래그 앤 드롭해도 파일이 추출되지 않음.
  2. 일반 파일은 드래그 앤 드롭이 되는데 실행 파일(`.exe`)만 탐색기나 바탕화면으로 드래그 앤 드롭 시 거부되거나 드롭 금지(🚫) 아이콘이 뜸.
  3. 암호가 걸린 파일은 드래그 앤 드롭을 시작하는 순간 마우스 버튼을 누른 상태에서 암호 모달창이 뜨며 마우스 캡처가 풀려 `DoDragDrop`이 즉시 취소/종료됨.
- **방지 원칙**:
  1. **개별 파일 즉시 실행**: 리스트뷰 `NM_DBLCLK` 또는 `LVN_KEYDOWN`(Enter) 감지 시, 선택된 파일 항목을 임시 폴더(`%TEMP%\EasyZip_Run`)에 단독 추출 후 `ShellExecuteW(..., L"open", ...)`로 즉시 실행할 것.
  2. **OLE Drag & Drop 추출**: `OleInitialize(NULL)`을 필수로 호출하고, 리스트뷰 `LVN_BEGINDRAG` 감지 시 선택된 모든 파일/폴더를 임시 디렉터리(`%TEMP%\EasyZip_Drop_<timestamp>`)에 추출한 뒤, `CF_HDROP` 기반 `OleDataObject` 및 `OleDropSource`를 생성하여 `DoDragDrop`을 호출할 것.
  3. **현재 탐색 폴더 기준 상대 경로 분리(`stripPrefix`)**: 아카이브 내부 하위 폴더(예: `docs\`)에 들어간 상태에서 특정 파일을 드래그할 때 상위 폴더 경로(`docs`)를 제거하고 현재 폴더 기준 이름만으로 추출해야, 사용자가 바탕화면에 드롭했을 때 불필요한 상위 폴더 없이 해당 파일/폴더가 바로 드롭 위치에 놓임.
  4. **exe 및 특수 파일 드롭을 위한 `CFSTR_PREFERREDDROPEFFECT` 등록 및 `DROPEFFECT_LINK` 허용**: Windows 탐색기는 실행 파일(`.exe`) 등을 수락할 때 바로 가기(`DROPEFFECT_LINK`)를 고려하거나 셸 권장 효과를 검사함. `DoDragDrop`에 `DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK`를 모두 개방하고, `OleDataObject`에 `CFSTR_PREFERREDDROPEFFECT`(`DROPEFFECT_COPY`)를 등록하여 탐색기가 실행 파일(`.exe`)을 포함한 모든 파일을 안전하게 복사(`COPY`)하도록 보장할 것.
  5. **암호 파일 드래그 시 마우스 캡처 풀림 방지 및 암호 사전 캐싱**: 마우스 드래그 제스처 도중에 모달 창이 뜨면 마우스 버튼 상태가 풀려 드래그가 깨짐. 암호가 걸린 아카이브를 열 때(`OpenArchive`) 암호를 미리 입력받아 `m_archivePasswordUtf8`에 보관하고, 드래그 시 캐시된 암호로 대화상자 없이 즉시 추출하여 마우스 캡처를 온전히 유지할 것.

### 🔐 다중 포맷(7z, RAR, 001, ALZ, EGG) 암호화 압축 및 해제 엔진 아키텍처 원칙
- **배경 및 포맷별 기술적 제약**:
  1. **RAR 포맷의 독점성**: RAR 압축 생성(Write) 알고리즘은 WinRAR 본사(Alexander Roshal)의 독점 비공개 규격이므로 전 세계 모든 서드파티(반디집, 7-Zip, 알집 등)에서 신규 압축 생성이 불가능함. 반면 해제(Read)는 Alexander Roshal이 공식 무료 배포하는 `UnRAR64.dll`을 동적 로딩하여 최신 RAR5 AES-256 암호 해제까지 100% 지원해야 함.
  2. **7z 포맷 암호화 및 001 분할 볼륨**: `libarchive`는 7z 암호화 쓰기 및 분할 볼륨 생성을 지원하지 않음. 따라서 7-Zip 공식의 경량 바이너리(`7za.exe`)를 번들링하여 AES-256 암호화 압축(`-p -mhe=on`), 001 볼륨 분할(`-v`), 7z 암호 해제 및 001 분할 해제를 전담하도록 구현해야 함.
  3. **ALZ / EGG 포맷**: 이스트소프트 전용 규격이므로 이스트소프트 공식 `UnEGG64.dll`을 연동하여 암호 해제 및 압축 해제를 전담 처리해야 함.
- **방지 및 구현 원칙**:
  1. **다중 엔진 하이브리드 라우팅**:
     - ZIP 아카이브: EasyZip 자체 고속 `libarchive` 엔진으로 ZipCrypto / AES-256 암호화 압축 및 해제.
     - 7z 및 001 분할 아카이브: `SevenZipEngine`(`7za.exe`)을 통해 헤더 암호화(`-mhe=on`), AES-256 암호 압축, 분할 볼륨 압축 및 연속 해제.
     - RAR 아카이브: `UnrarEngine`(`UnRAR64.dll`)을 통해 최신 WinRAR 5.x RAR5 AES-256 암호 아카이브 해제 100% 완벽 지원.
     - ALZ / EGG 아카이브: `UnEggEngine`(`UnEGG64.dll`)을 통해 파일 목록 파싱 및 암호 해제 100% 지원.
  2. **배포 패키징 시 모듈 일체 번들링 원칙**:
     - `bin\Release` 및 `dist\EasyZip` 스테이징 폴더에 `EasyZip.exe`, `EasyZipShell.dll`, `archive.dll`, `7za.exe`, `UnRAR64.dll`, `UnEGG64.dll`, `EasyZip.ico` 등 런타임 종속 모듈 7개를 모두 동봉하여 `easyinstall.exe` 단일 설치 파일(`EasyZipSetup.exe`) 및 `EasyZipSetup.zip`으로 원스톱 배포할 것.

### 🧩 분할 압축 옵션(`splitSizeBytes`) 전달 누락 방지 및 호출 지점 전수 매핑 원칙
- **실제 실수**:
  - 압축 대화상자(`CompressDlg`)에 분할 크기 콤보박스(700MB, 4.7GB 등)와 옵션 구조체(`CompressOptions.splitSizeBytes`)를 성공적으로 구축해 두고도, 탐색기 우클릭 및 다중 파일 압축의 진입점인 `main.cpp`에서 `ArchiveEngine::Compress`를 호출할 때 `opts.splitSizeBytes` 인수를 누락함.
  - 이로 인해 사용자가 콤보박스에서 아무리 분할 크기를 지정해도 항상 디폴트값 `0`(분할 안 함)으로 단일 파일로만 압축되는 심각한 기능 결함이 발생함.
- **방지 원칙**:
  1. 옵션 구조체에 신규 설정 필드가 추가되면, UI 대화상자 수집부뿐만 아니라 백엔드 엔진으로 전달되는 **모든 진입점(`main.cpp` 단일 압축, 다중 압축, 메인 창 등)의 함수 호출부를 전수 조사**하여 누락 없이 100% 매핑할 것.
  2. 분할 압축 생성 시 7za/ZIP은 `opts.destArchivePath`에 `.001` 또는 `.z01` 등 확장자를 덧붙여 생성하므로, 압축 완료 후 메인 창에서 아카이브를 열 때 `splitSizeBytes > 0`인 경우 실제 생성된 첫 번째 분할 볼륨(`destPath + L".001"`)의 존재 여부를 검사하여 올바른 분할 세트가 열리도록 연동할 것.

### 🛑 7za 백그라운드 프로세스 비대화형 플래그(`-p-`, `-y`, `-bd`) 및 파이프 블로킹 방지 원칙 (Hang 방지)
- **실제 실수**:
  - `SevenZipEngine`이 7z 목록 읽기(`7za l -slt`), 선택 추출(`ExtractSelected`), 무결성 검증(`TestArchive`)을 수행할 때 명령행에 `-p-`와 `-y` 플래그를 누락함.
  - 7z 분할 볼륨이나 암호화된 파일을 열 때 백그라운드 숨김 콘솔의 7za가 stdin으로 `Enter password:` 입력을 무한 대기하며 멈췄고, 메인 UI 스레드가 `WaitForSingleObject`에 영구히 갇혀 EasyZip 창 전체가 응답 없음(Hang)으로 굳어버림.
  - 또한 파이프 읽기 시 잔여 데이터 확인 없이 `ReadFile`을 동기식으로 호출하여 파이프 블로킹이 발생함.
- **방지 원칙**:
  1. **비대화형 플래그 3종 세트 필수 주입**: GUI 프로그램에서 7za 등 CLI 도구를 백그라운드로 호출할 때는 사용자의 stdin 입력을 요구하는 상황을 원천 차단하기 위해 반드시 **`-p-` (암호 프롬프트 비활성화), `-y` (모든 질의에 Yes 자동 응답), `-bd` (진행률 게이지 비활성화)** 플래그를 필수로 지정할 것.
  2. **파이프 동기 블로킹 방어 (`PeekNamedPipe`)**: 프로세스 완료 감지 후 남은 출력을 비울 때 무조건적인 `ReadFile`을 호출하지 말고, 반드시 `PeekNamedPipe`로 읽을 수 있는 바이트(`bytesAvail > 0`)를 먼저 확인한 후 안전하게 읽어들여 스레드 동기 블로킹을 원천 차단할 것.

### ⏱️ 외부 CLI 압축 진행률 파싱 시 전체 용량 기반 정밀 속도/ETA 산출 원칙
- **실제 실수**:
  - 7za의 stdout 진행률 퍼센트(0~100)를 그대로 `processedBytes = pct; totalBytes = 100;`으로 전달하여, UI 진행률 창에 "45 B / 100 B"라는 엉뚱한 용량이 출력되고 초당 전송 속도(`MB/s`)와 남은 시간(`ETA`)이 전혀 계산되지 않음.
- **방지 원칙**:
  1. 압축 시작 전 대상 원본 파일들의 실제 전체 크기(`totalBytes`)와 파일 개수를 사전 집계할 것.
  2. CLI 백엔드가 퍼센트(`pct`)만 출력하는 경우, 실제 진행 바이트는 `totalBytes * pct / 100`으로 비례 환산하여 계산할 것.
  3. 경과 시간(`msElapsed`) 대비 처리량으로 실시간 전송 속도(`speedBytesPerSec`)와 남은 시간(`remainingSeconds`)을 수학적으로 정밀 계산하여 진행률 대화상자에 전달함으로써 사용자에게 정확한 실시간 진행 정보를 제공할 것.

### 🏷️ 압축 방식 UI 명칭 표준화 원칙 ('저장' 금지, '무압축' 의무화)
- **실제 실수**: ZIP/7z 포맷 영문 스펙의 `Store`를 번역기처럼 어색하게 `저장 (압축 안 함)`으로 표기하여, 한국어 사용자 입장에서 무슨 뜻인지 직관적으로 이해하기 어렵고 혼란을 줌.
- **방지 원칙**: 압축 알고리즘을 사용하지 않고 원본 그대로 패킹하는 레벨(0)은 무조건 직관적이고 표준적인 한국어 명칭인 **`무압축 (0)`** 또는 **`무압축`**으로 명확히 표기할 것. (`무압축 (0)`, `가장 빠름 (1)`, `보통 (5)`, `최대 압축 (7)`, `울트라 압축 (9)`)

### ⚡ 백그라운드 CLI 프로세스(7za) stdout 파이프 즉시 드레인(Non-blocking Drain) 원칙 (무압축 속도 저하 방지)
- **실제 실수**:
  - 7za가 백그라운드에서 진행률을 stdout 파이프로 출력할 때, 부모 프로세스가 1회(1KB) 읽고 무조건 `WaitForSingleObject(pi.hProcess, 30)`으로 30ms씩 잠듦.
  - Windows 파이프 버퍼는 기본 4KB에 불과하여 금방 가득 차고, OS 커널에 의해 **7za 프로세스 자체가 파이프 쓰기 대기(Freeze) 상태로 계속 멈춰 있음**.
  - 이로 인해 "무압축(0)"을 선택했음에도 불구하고 30GB 대용량 파일 처리 시 속도가 바닥을 치며 극도로 느려지는 치명적 I/O 병목이 발생함.
  - 또한 작업 디렉터리(`-w`)를 미지정하여 윈도우 임시 폴더(`%TEMP%`)를 경유하는 중복 디스크 복사가 일어남.
- **방지 원칙**:
  1. **파이프 넌블로킹 즉시 드레인**: 파이프에 데이터가 남아있는 동안 `while (PeekNamedPipe(...) && bytesAvail > 0) ReadFile(...)`로 파이프를 즉각 비워내고, 데이터가 읽혔다면 대기 시간 0ms(`hadData ? 0 : 10`)로 즉시 다음 루프를 돌아 7za 프로세스가 단 0.001초도 파이프 대기(Freeze)에 걸리지 않도록 할 것.
  2. **작업 디렉터리 대상 폴더 직결**: `-w"` + destDir + `" ` 옵션을 강제 주입하여 임시 폴더 복사 없이 대상 디스크에서 직접 작업하도록 하여 순수 디스크 최고 대역폭을 보장할 것.

### 🔐 스마트 압축 풀기(`IsSingleFolderArchive`) 암호 캐싱 및 단일 프롬프트 원칙 (창 2번 팝업 방지)
- **실제 실수**:
  - '알아서 풀기' 실행 시 단일 루트 폴더 여부를 검사하기 위해 `IsSingleFolderArchive`를 호출하는데, 암호화된 아카이브인 경우 여기서 사용자가 입력한 암호를 보존하지 않고 버림.
  - 그 직후 실제 압축 해제를 담당하는 `ExtractAll`이 암호가 없어 다시 암호 입력창을 띄워, 창이 떴다가 사라지고 잠시 후 다시 뜨는 기괴한 UX 결함이 발생함.
- **방지 원칙**:
  1. `IsSingleFolderArchive`에 `std::string* outPassword`와 `defaultPassphrase`를 필수로 구현하여, 검사 과정에서 사용자가 입력한 암호를 보존받아 후속 `ExtractAll`에 그대로 주입할 것.
  2. 메인 윈도우에서 이미 입력받은 암호(`m_archivePasswordUtf8`)가 있다면 `IsSingleFolderArchive`에 넘겨 중복 입력을 완전히 배제할 것.

### 📦 ZIP 분할 압축과 7-Zip 볼륨(001) 분할 규격 구분 원칙
- **실제 실수**:
  - ZIP 포맷 분할 압축 시 7-Zip 엔진의 `-v` 옵션을 그대로 호출하여, 사용자가 기대한 정통 PKZIP 규격(`.z01, .z02 ... .zip`)이 아니라 단일 ZIP 파일을 기계적으로 자른 `.zip.001, .zip.002`로 생성함.
  - 이로 인해 사용자가 '가짜 001 파일 쪼개기'로 오인하고 불만을 제기함.
- **방지 원칙**:
  1. 7z 포맷 분할 압축은 `.7z.001, .7z.002`가 공식 표준이므로 그대로 적용하되,
  2. ZIP 포맷의 경우 7za가 PKZIP 표준 스팬 생성을 지원하지 않는 한계를 명확히 인지하고, 규격 혼동이 없도록 정돈할 것.

### 🔑 아카이브 열기(`OpenArchive`) 시 암호 중복 프롬프트 완전 차단 원칙
- **실제 실수**:
  - `MainWindow::OpenArchive`에서 `ArchiveEngine::ReadEntries`를 호출해 7z 헤더 암호를 정상 입력받았음에도 불구하고, 바로 그 아래 코드에서 `m_archivePasswordUtf8.clear()` 후 `if (hasEncrypted) PasswordDlg::Prompt(...)`를 무조건 호출하여 사용자가 열기만 해도 암호를 2번 연속 입력해야 하는 심각한 UX 결함을 유발함.
- **방지 원칙**:
  1. `ArchiveEngine::ReadEntries`에 `std::string* outPassword`를 주입하여 목록 파싱 중 입력받은 암호를 즉시 보존할 것.
  2. `OpenArchive` 하단의 암호 프롬프트는 반드시 `if (hasEncrypted && m_archivePasswordUtf8.empty())`로 가드하여, 이미 암호를 획득했다면 절대 다시 묻지 말 것.

### 📁 '알아서 풀기' 단일 폴더 충돌 방어 및 고유 폴더(`(1), (2)`) 분리 원칙
- **실제 실수**:
  - 단일 루트 폴더(`singleFolder`) 아카이브를 알아서 풀기 할 때, 대상 디렉터리에 이미 동일한 이름의 폴더가 존재함에도 불구하고 검사 없이 `targetDir = parentDir`로 바로 풀어 기존 폴더 안으로 내용물을 뒤섞거나 덮어써버림.
- **방지 원칙**:
  1. 단일 루트 폴더 아카이브라도 대상 경로에 해당 폴더가 이미 존재하면(`DirectoryExists(parentDir + singleFolder)`), `parentDir`에 바로 풀지 말고 반드시 `PathHelper::GetUniqueDirectoryPath(parentDir, singleFolder)`를 호출하여 `폴더명 (1)`, `폴더명 (2)`로 분리 생성하여 안전하게 해제할 것.

### 🔢 고유 파일/폴더 자동 넘버링 1부터 시작(`(1)`) 및 압축 파일 중복 방어 원칙
- **실제 실수**:
  - `PathHelper::GetUniqueDirectoryPath`와 `GetUniqueFilePath`의 카운터가 `2`부터 시작하여 `(1)`이 누락되고 `(2)`부터 생성됨.
  - 또한 압축 대화상자에서 포맷 변경 시나 압축 시작 시 이미 동일한 파일명이 존재할 때 고유 파일명 채번이 누락되어 기존 파일이 덮어써질 위험이 발생함.
- **방지 원칙**:
  1. 고유 넘버링 카운터는 무조건 `int count = 1;`부터 시작하여 윈도우 탐색기 표준인 `(1)`, `(2)`, `(3)`... 순서로 정갈하게 생성할 것.
  2. 압축 대화상자에서 포맷 변경(`CBN_SELCHANGE`) 및 확인(`IDOK`) 시 대상 파일이 이미 존재하면 `GetUniqueFilePath`를 통해 자동으로 `파일명 (1).zip` 등으로 리네임하여 덮어쓰기 충돌을 원천 방어할 것.

### 🏛️ 정통 PKZIP 멀티볼륨 스팬 분할 압축 규격(`.z01, .z02 ... .zip`) 자체 구현 원칙 (7za 의존 금지)
- **실제 실수**:
  - ZIP 포맷 분할 압축 시 7-Zip CLI(`7za.exe -v`)를 사용하여 기계적 분할 파일(`.zip.001, .zip.002`)을 생성하게 만듦.
  - 이는 사용자가 요구한 정통 PKZIP 공식 규격(`.z01, .z02, ..., .zip`)이 아니며, 타 압축 프로그램(반디집, 알집, WinRAR 등) 및 Windows 기본 압축 풀기와의 호환성을 해치고 단순 바이너리 001 분할기로 오인하게 만듦.
- **방지 원칙**:
  1. `libarchive`는 멀티볼륨 쓰기를 지원하지 않고, `7za.exe`는 ZIP 스팬 생성 옵션이 없음. 따라서 ZIP 분할 압축은 순수 C++ 자체 멀티볼륨 분할 엔진(`ZipSplitEngine`)을 통해 정통 PKZIP 규격으로 직접 생성할 것.
  2. 1번 볼륨(`.z01`) 시작 시 PKZIP Spanned Archive Signature(`0x08074B50`) 주입, Local File Header(`0x04034B50`), Data Descriptor, Central Directory(`.zip` 마지막 볼륨에 몰아서 기록), Zip64 EOCD Record/Locator를 완벽히 지원할 것.
  3. 4MB 고속 스트리밍 청크 버퍼링을 적용하여 대용량 파일 분할 시 CLI 파이프 병목 없이 디스크 최대 전송 속도를 발휘하도록 구현할 것.

### 🛡️ 분할 압축 볼륨(.z01, .zip.001, .7z.001) 존재 시 고유 파일명 중복 채번(`(1), (2)`) 누락 방지 원칙
- **실제 실수**:
  - `PathHelper::GetUniqueFilePath`가 기본 확장자 단일 파일(`target.zip`)의 존재 여부만 검사하고, 분할 볼륨 파일(`target.z01` 또는 `target.zip.001`, `target.7z.001`)의 존재 여부를 검사하지 않음.
  - 이로 인해 대상 폴더에 분할 파일들이 이미 존재함에도 불구하고 중복으로 인식되지 않아 `(1)` 채번 없이 기존 볼륨들을 그대로 덮어써버리는 치명적인 데이터 손실 결함이 발생함.
- **방지 원칙**:
  1. `GetUniqueFilePath`에서 단일 파일 검사뿐 아니라 `target.z01`, `target.zip.001`, `target.7z.001`, `target.part1.rar` 등 아카이브 분할 볼륨이 1개라도 존재하는지 검사하는 `IsArchiveOrVolumesExist` 체계를 가동할 것.
  2. 분할 볼륨이 하나라도 감지되면 즉시 `target (1).zip`, `target (2).zip` 등으로 자동 채번하여 기존 분할 아카이브를 100% 안전하게 보존할 것.

### 🌐 웹 다운로드 압축 파일의 Windows 다운로드 보안 차단 태그(`Zone.Identifier`) 자동 해제(Auto-Unblock) 원칙
- **배경 및 원인**:
  - 웹 브라우저(Edge, Chrome 등)나 메신저에서 다운로드한 압축 파일(`*.zip`, `*.7z` 등)에는 Windows가 NTFS 대체 데이터 스트림(ADS)인 `Zone.Identifier`(`ZoneId=3`, 인터넷 출처)를 부착함.
  - 이로 인해 사용자가 탐색기에서 파일을 열려고 할 때마다 "파일 열기 - 보안 경고(게시자를 확인할 수 없습니다)" 팝업이 발생하여 사용자 경험을 심각하게 저해함.
- **방지 및 구현 원칙**:
  1. `PathHelper::UnblockFile`을 구현하여 대상 파일의 `filePath + L":Zone.Identifier"` ADS 존재 여부를 확인하고 `DeleteFileW`로 즉시 영구 삭제할 것.
  2. 사용자가 EasyZip으로 압축 파일을 열거나(`MainWindow::OpenArchive`), 압축 풀기(`ArchiveEngine::ReadEntries`, `ExtractSelected`, `IsSingleFolderArchive` 등)를 수행하는 즉시, 대상 압축 파일 및 모든 분할 볼륨의 `Zone.Identifier`를 자동으로 해제할 것.
  3. 이를 통해 사용자가 EasyZip으로 한 번만 열거나 풀면 해당 파일의 인터넷 다운로드 보안 경고창이 영구적으로 소멸되어 쾌적한 UX를 보장할 것.

### 🛡️ Windows 탐색기 더블클릭 시 사전 보안 경고창 원천 방어 (`EditFlags = FTA_OpenIsSafe` & `LowRiskFileTypes`)
- **실제 실수 및 배경**:
  - `PathHelper::UnblockFile`을 프로그램 내부에 구현했음에도 불구하고, 사용자가 웹에서 다운로드한 압축파일을 탐색기에서 **최초로 더블클릭하는 바로 그 순간**에는 `EasyZip.exe`가 아직 실행조차 되지 않은 상태이므로 Windows 탐색기(explorer.exe)가 먼저 가로채서 "파일 열기 - 보안 경고" 창을 띄움.
- **방지 및 구현 원칙**:
  1. **ProgID `FTA_OpenIsSafe` 등록**: `RegisterSingleProgId`에서 ProgID(`EasyZip.Archive`, `EasyZip.<ext>`)에 `EditFlags = 0x00010000` (DWORD)을 필수로 등록할 것. 이를 통해 Windows Attachment Execution Service(AES)가 "이 프로그램으로 압축파일을 여는 것은 안전하다"고 공식 인식하여 인터넷 출처 파일이라도 1번째 더블클릭부터 보안 경고창 없이 즉시 실행하도록 할 것.
  2. **`LowRiskFileTypes` 정책 등록**: `HKCU\Software\Microsoft\Windows\CurrentVersion\Policies\Attachments`의 `LowRiskFileTypes`에 지원 압축 확장자 목록(`.zip;.7z;.rar;.alz;.egg;.tar;.gz;.bz2;.xz;.iso;.cab`)을 등록하여 윈도우 탐색기의 사전 팝업 가로채기를 원천 방어할 것.
  3. **프로그램 자체 Self-Unblock**: `wWinMain` 시작 시 `PathHelper::UnblockFile(PathHelper::GetExePath())`를 호출하여 웹에서 다운로드받은 설치 프로그램으로부터 설치된 `EasyZip.exe` 자체의 차단 꼬리표도 즉각 해제할 것.





## v1.4.1 멀티볼륨 RAR 압축 해제 실패 수정 (2026-12-02)
- **⭐ ~200GB 분할 RAR 압축 해제 실패 (사용자 보고)**: `F:\downloads\Game.part01.rar` (part01~42, 총 ~208GB, 압축 해제 시 ~224GB) 압축 해제가 `audio.rpf`에서 실패. 반디집으로는 같은 파일이 풀림. 오류 메시지: `파일 추출 실패: audio.rpf`.
- **원인**: 병렬 추출 + 멀티볼륨. 아카이브가 non-solid이고 파일이 8개 이상이면 워커 스레드 여러 개가 각자 핸들을 열고 자기 범위까지 파일을 건너뜀. 볼륨을 넘나드는 파일(예: audio.rpf가 part05~12에 걸쳐 있음)을 건너뛰거나 추출할 때 볼륨 전환이 실패 (ERAR_EOPEN). 분할 파일은 RHDF_SPLITBEFORE/RHDF_SPLITAFTER 플래그로 구분됨.
- **수정**: (1) `ArchiveEntry`에 `bool isSplit` 추가, `ReadEntries`에서 `RHDF_SPLITBEFORE | RHDF_SPLITAFTER`로 설정. (2) `ExtractSelected`에서 분할 파일이 하나라도 있으면 `threadCount=1`로 강제 (순차 추출 — WinRAR/반디집과 동일 방식). (3) 추출 실패 시 UnRAR 오류 코드를 함께 표시 (`파일 추출 실패: audio.rpf (UnRAR 오류 코드: 15)` — ERAR_EOPEN=15: 다음 볼륨을 못 찾음, ERAR_BAD_DATA=12: CRC 오류, ERAR_EREAD=18 등).
- **테스트 (사용자 지시: 전체 압축풀기 테스트 금지, ~10%까지만 확인)**: 콘솔 테스트 프로그램(`D:\tmp\eztest\test_extract.cpp`, EasyZip의 UnrarEngine을 직접 호출, 10%에서 취소)으로 검증. 결과: 전체 224,001,114,630 bytes 중 22,401,776,291 bytes (10.0%)까지 오류 없이 진행. audio.rpf가 2.40%부터 9.59%까지 정상 처리됨 (audio.rpf는 ~17GB 이상짜리 대용량 파일로 볼륨 여러 개에 걸쳐 있음). anim.rpf 4,407,626,384 bytes가 디스크에 완전 추출됨. 취소는 '사용자에 의해 작업이 취소되었습니다'로 정상 종료 (에러 아님). 테스트 출력은 `D:\tmp\eztest\out`에 있음 (정리 시 삭제).
- **빌드**: EasyZip.exe 707,584 bytes, v1.4.1.0, 오류 0개. Setup `EasyZipSetup.exe` 7,306,101 bytes + `EasyZipSetup.zip` 7,038,807 bytes (프로젝트 폴더 + `~/workspace/` 복사본). GitHub 릴리즈 v1.4.1 배포 완료 (커밋 4516671, 태그 v1.4.1, 릴리즈 id 465699983, 에셋 2개). **주의**: EasyZip은 Setup 파일명이 버전 없이 고정(`EasyZipSetup.exe`)이라 프로젝트 폴더에 복사한 뒤 옛날 파일을 `del`하면 새 파일이 지워짐 — v1.4.1 작업 때 실수로 지웠다가 다시 복사함. 고정 이름 파일은 del하지 말 것.
- **PENDING USER TEST**: v1.4.1 설치 후 `F:\downloads\Game.part01.rar` 전체 압축 해제 → audio.rpf 포함 전부 풀리는지 확인. (F: 여유 공간 ~197GB — 전체 압축 해제 시 ~224GB 필요하니 공간 확인 필요.)

### ⚡ 병렬 압축 해제 워커 스레드 균등 분배 및 `results` 배열 미사용 슬롯 거짓 실패(`일부 파일 압축 풀기 실패`) 방지 원칙 (v1.4.2)
- **실제 실수**:
  - `ArchiveEngine::ExtractSelected`와 `UnrarEngine::ExtractSelected`에서 병렬 해제 시 `chunk = (totalFiles + threadCount - 1) / threadCount` 올림 분배를 사용하고 `std::vector<char> results(threadCount, 0)`으로 초기화함.
  - 예컨대 12스레드 PC에서 37개 파일 압축 해제 시 `chunk = 4`가 되어 `0~9번` 스레드 10개만 생성되고 `10~11번`은 `startIdx(40) >= 37`로 `break`되어 스레드가 생성되지 않음.
  - 이 때문에 미생성된 `results[10]`, `results[11]` 값이 그대로 `0`으로 남아, 모든 37개 파일이 정상 해제되었음에도 `success = false`가 되어 `"일부 파일 압축 풀기 실패"` 오류 팝업이 뜨는 치명적 결함이 발생함.
- **방지 원칙**:
  1. 병렬 워커 분배 시 올림 청크 대신 **몫/나머지 균등 분배(`base = totalFiles / threadCount`, `rem = totalFiles % threadCount`)**를 적용하여 `threadCount <= totalFiles` 조건에서 모든 스레드에 최소 1개 이상의 파일이 빈틈없이 배정되도록 할 것.
  2. `results` 배열은 초기값을 `1`로 두거나 실제 생성된 워커(`workers.size()`)에 대해서만 성공 여부를 집계하여 미생성 슬롯으로 인한 거짓 실패가 원천적으로 불가능하게 할 것.
  3. `MsgWaitForMultipleObjects(..., TRUE, 50, QS_ALLINPUT)` 루프에서는 `WaitForMultipleObjects(..., TRUE, 0) == WAIT_OBJECT_0`를 함께 검사하여, 모든 워커 완료 후 UI 메시지 부재로 50ms씩 추가 대기하는 현상을 방지할 것.
  4. `CreateFileW`가 `INVALID_HANDLE_VALUE`를 반환할 때 조용히 `continue`하지 말고 실제 파일 경로와 `GetLastError()` 코드를 오류 목록에 명시적으로 기록할 것.

### ⚡ 우클릭 '빠른 압축 (0% ZIP)' (`EasyZip.FastZip`) 등록·설정 연동 및 폴더명 점(`.`) 보존 원칙 (v1.4.5)
- **실제 실수 및 누락**:
  - `main.cpp`의 `-cz`(`PerformFastZip`), `AppSettings::GetMenuFastZip()`, `IDC_CHK_MENU_FAST_ZIP` ID는 존재했으나 `FileAssociation::RegisterCompressVerbs`가 `EasyZip.Compress`만 등록하고 `EasyZip.FastZip`을 등록하지 않아 탐색기 우클릭 메뉴에 아예 노출되지 않음.
  - `SettingsDlg`와 `EasyZip.rc`에서도 해당 체크박스 컨트롤이 빠져 있었으며, `PerformFastZip`도 무압축(0%)이 아니라 기본 압축 레벨 `5`(Deflate)로 실행되고 있었음.
  - 또한 단일 대상 압축명 산출 시 폴더에도 `GetFileNameWithoutExtension`을 그대로 적용하면 `Sample.Project.v1.0` 같은 점 포함 폴더명이 `.0`이 잘린 `Sample.Project.v1.zip`으로 생성되는 결함이 있었음.
- **방지 원칙**:
  1. 셸 컨텍스트 메뉴 항목 추가 시 반드시 **레지스트리 동사 등록(`FileAssociation`) ↔ `AppSettings` 저장 ↔ `EasyZip.rc` / `SettingsDlg` UI 노출 ↔ 기존 설치 업그레이드 시 `MainWindow` 자동 등록 동기화** 4단계가 완결되어야 함.
  2. 빠른 압축(`-cz`)은 사용자 기대대로 **압축률 0%(무압축 `Store`) ZIP**으로 실행하고, 단일 항목이 폴더(`DirectoryExists`)인 경우 확장자 제거 대신 `GetFileName`으로 폴더명을 그대로 보존할 것.

### 🔗 Windows 10/11 확장자 연결 해제(`UnregisterExtension`) 시 `UserChoice` 삭제 및 `RegDeleteTreeW` 필수 원칙 (v1.4.6)
- **실제 실수**:
  - `FileAssociation::IsExtensionRegistered`는 `Explorer\FileExts\<.ext>\UserChoice\ProgId`를 읽어서 체크 상태를 판별하는 반면, `UnregisterExtension`은 `UserChoice`를 전혀 삭제하지 않음.
  - 또한 `HKCU\Software\Classes\<.ext>` 삭제 시 빈 키만 지우는 `RegDeleteKeyW`를 호출하여 하위에 `OpenWithProgids`, `OpenWithList` 등이 있을 때 무조건 실패하고 `EasyZip.Archive` 기본값이 남음.
  - 게다가 `RegisterShellMenu()`가 전체 확장자 목록을 돌며 해제된 `EasyZip.<ext>` ProgID까지 다시 생성하고 있었음.
  - 그 결과 사용자가 설정창에서 `.iso` 체크를 해제하고 저장해도 설정창을 다시 열면 여전히 체크되어 있고 Windows에서도 EasyZip으로 열리는 결함이 발생함.
- **방지 원칙**:
  1. 확장자 연결 해제(`UnregisterExtension`) 시 반드시 `Explorer\FileExts\<.ext>\UserChoice`(및 Windows 11 24H2+ `UserChoiceLatest`)의 `ProgId`가 `EasyZip.`으로 시작할 때 `RegDeleteTreeW`로 삭제하여 Windows 기본 핸들러(예: `.iso` → `Windows.IsoFile`)로 즉시 복귀시킬 것.
  2. `Explorer\FileExts\<.ext>\OpenWithProgids` 내 `EasyZip.Archive` / `EasyZip.<ext>` 값을 삭제하고, `HKCU\Software\Classes\<.ext>` 기본값이 `EasyZip.`이면 `RegDeleteTreeW`로 하위 키 포함 완전 삭제할 것.
  3. `RegisterShellMenu()`에서 개별 `EasyZip.<ext>` ProgID는 현재 연결된 확장자(`IsExtensionRegistered`)에 대해서만 갱신할 것.

### 🔄 자동 업데이트 설정 UI 연동 및 `VS_VERSION_INFO` 동적 버전 조회 원칙 (v1.4.7)
- **실제 실수 및 누락**:
  - `MainWindow.cpp`에 `WM_AIOPEN_UPDATE_AVAIL` 상수가 정의되어 있었으나 실제 `Initialize()` 시작 시 `AiOpenUpdater::CheckInBackground` 호출과 메시지 핸들러가 빠져 있어 자동 업데이트 확인이 전혀 동작하지 않았음.
  - 또한 `IDM_HELP_UPDATE` 메뉴 호출부에서 버전 문자열을 `L"1.4.4"`로 하드코딩해 두어, 버전이 `1.4.5`, `1.4.6`으로 올라가도 업데이터가 구버전(`1.4.4`)으로 보고 오동작할 위험이 있었음.
  - 환경설정 [일반 설정] 탭에도 자동 업데이트 켜기/끄기 체크박스와 업데이트 확인 버튼이 빠져 있었음.
- **방지 원칙**:
  1. 업데이터 및 버전 표시에 사용하는 버전 문자열은 절대 코드에 하드코딩하지 말고, `GetFileVersionInfoW` / `VerQueryValueW`를 사용하는 `PathHelper::GetAppVersion()`으로 `EasyZip.exe` 리소스(`VS_VERSION_INFO`)에서 직접 동적 조회할 것.
  2. 환경설정 [일반 설정] 탭(`SettingsDlg`)과 `AppSettings`(`AutoUpdate`, 기본값 `1`)에 자동 업데이트 확인 여부 및 수동 확인 버튼을 제공하고, `MainWindow::Initialize`에서 `AutoUpdate`가 켜진 경우 `AiOpenUpdater::CheckInBackground`를 실행할 것.

### 📂 '알아서 풀기' 단일 폴더 충돌 시 `stripPrefix` 적용 및 이중 폴더(`폴더 (2)\폴더`) 방지 원칙 (v1.4.8)
- **실제 실수**:
  - 단일 루트 폴더(`singleFolder`)를 가진 아카이브를 '알아서 풀기'할 때 대상 경로에 이미 같은 이름의 `폴더`가 존재하면 `폴더 (1)`, `폴더 (2)` 고유 디렉터리를 생성하여 추출 대상 경로(`targetDir`)로 지정함.
  - 그러나 이어지는 `ArchiveEngine::ExtractAll` 호출에서 루트 폴더 접두사(`stripPrefix = singleFolder`)를 제거하지 않아, 내부 엔트리 `폴더\...`가 그대로 들어가 **`폴더 (2)\폴더\...`** 형태의 이중 폴더가 만들어짐.
  - 또한 `ArchiveEngine`/`UnrarEngine`에서 `outRelative == normPrefix`인 디렉터리 엔트리 자체를 비우지 않고 폴더명을 유지했으며, `SevenZipEngine::ExtractSelected`는 `stripPrefix` 파라미터를 아예 구현하지 않고 무시하고 있었음.
- **방지 원칙**:
  1. 단일 루트 폴더 충돌로 `폴더 (1)`, `폴더 (2)` 새 폴더에 풀 때는 반드시 `ExtractAll(..., stripPrefix = singleFolder)`를 호출해 내부 루트 폴더 접두사를 벗기고 **`폴더 (2)\내용물`** 구조로 직접 해제할 것.
  2. `stripPrefix` 적용 시 `isDir && outRelative == normPrefix`인 루트 디렉터리 엔트리 자체는 빈 경로(`""`)로 매핑해 빈 이중 하위 폴더 생성을 차단할 것.
  3. `SevenZipEngine::ExtractSelected` 등 모든 백엔드 엔진이 `stripPrefix`를 빠짐없이 동일하게 지원하도록(7z는 추출 후 O(1) `MoveFileExW` 상향 이동 처리) 완결할 것.

## 공통 규칙: 설치 완료 전 프로그램 실행 금지 (2026-12-31 사용자 지시)
- 설치 프로그램(Setup)은 설치가 완전히 끝난 뒤에만 프로그램을 실행한다. 파일 복사·바로가기·시작프로그램 등록·제거 정보 등록이 끝나기 전에 프로그램 창(설정 창 포함)이 뜨면 안 된다.
- 실행은 설치 완료 화면의 "프로그램 실행" 체크박스(기본 체크)를 켠 상태로 완료 버튼을 눌렀을 때만 한다.
- 업데이트 설치 경로도 같다: 설치가 완전히 끝난 뒤에만 프로그램을 재실행한다.
- 단일 인스턴스 앱은 설치 중 실행되면 설정 창을 띄울 수 있으므로, 설치 중 앱을 실행해 검증/등록하는 방식은 금지한다. 검증은 --selftest 같은 창 없는 모드로 한다.
- 이 규칙은 모든 프로그램 공통이다. (EasyCapture v1.0.0에서 설치 완료 전에 프로그램 창이 먼저 떠서 사용자가 지적함 — 반복되는 문제라 공통사항으로 기록)
- **easyinstall의 `--register`/`--unregister` 자동 호출은 기본 꺼짐(opt-in)이다 (2026-12-31 사용자 결정, easyinstall v1.0.12).** 파일 연결·셸 메뉴 등록이 필요한 프로그램만 패키징 시 `package_dist.ps1 -Register`(또는 easyinstall CLI `--register 1`, GUI 체크박스)로 켠다. opt-in 현황: clearMax·easypic·easyzip(파일 연결/셸 메뉴), easycapture(시작프로그램 경로 갱신/해제), easyplayer(--unregister 파일 연결 정리). 나머지는 호출하지 않는다. 그래도 프로그램 진입부에서 `--register`/`--unregister`를 창 없이 처리하는 무음 처리는 방어선으로 유지한다.

## 디자인 기준: clearMax v1.46 (2027-01-01 사용자 확정, EasyZip v1.4.12 적용)
- 흰 배경, 본문 #1F2937, 보조 #6B7280, 섹션 제목은 작은 회색 글자. 연보라 금지, 아이콘은 기존 것 유지.
- 네모 모서리 반경 0 (알약·둥근 모서리 금지), 버튼·카드 그림자 없음, 옅은 테두리만 (#E5E7EB 카드 / #D1D5DB 버튼·입력칸). 창 모서리도 DWM으로 네모 처리.
- 그룹박스는 회색 채움 대신 흰 카드 + 옅은 테두리 + 작은 회색 제목. 주요 버튼 파랑, 일반 버튼 흰색+옅은 테두리, 체크박스 파란 채움+흰 체크.
- 탭은 선택 배경 없이 선택 탭 볼드+짙은 회색, 나머지는 보조 회색, 탭 사이 | 구분선. 클릭 직후 볼드 글자가 잘리지 않게 스트립 전체를 무효화하고 넓힌 영역에 말줄임 없이 그린다.
- 리스트·입력칸 내용은 흰색, 헤더·툴바·상태바·콤보 셰브론·스크롤 트랙은 #F4F5F7, 스크롤 썸 #D6DAE0. 진행바는 네모 #F4F5F7 트랙+파란 채움.
- 구현은 `src/ui/UiTheme.h` 한 곳에서 한다. 기능·레이아웃·클릭 영역·입력 정렬·스크롤 동작은 바꾸지 않고 그리기만 바꾼다. 커스텀 그리기는 전부 더블 버퍼링(메모리 DC 완성 후 1회 복사), 변경된 컨트롤만 무효화, 배경 지우기로 중간 프레임을 노출하지 않는다.
- 콤보 드롭다운 목록(ComboLBox) 스타일은 처음 한 번만 적용한다. WM_CTLCOLORLISTBOX마다 무효화하면 호버 시 드롭다운이 심하게 깜빡인다.
- 검증은 하네스가 아니라 실제 앱 캡처로 한다: 탭 클릭 직후 글자 잘림, 콤보 드롭다운 호버, 리스트 스크롤 잔상, 입력칸 글자 세로 가운데 정렬 확대 캡처, 색상 픽셀 샘플링.

## v1.4.13 체크박스 체크 글리프 교체 (2027-01-01 사용자 지시)
- 체크 모양을 손으로 그린 흰 선(Polyline)으로 그리지 말 것. 파란 채움은 유지하고 Segoe MDL2 Assets CheckMark(U+E73E, 중간 상태는 U+E73C)를 흰색·박스 중앙·CLEARTYPE으로 그린다. 구현은 src/ui/UiTheme.h PaintCheck. 라디오 네모 점은 그대로 둔다.
