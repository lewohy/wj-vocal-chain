# AGENTS.md

RefVox는 레퍼런스 음원의 믹싱 성향을 맞춰 주는 보컬 체인 VST3 플러그인입니다(JUCE 9, C++20, CMake). 이 문서는 코드를 고칠 때 지켜야 할 규칙을 담습니다. 기능, 폴더 구조, 신호 흐름은 [README.md](README.md)에, DAW 확인 목록은 [docs/testing.md](docs/testing.md)에, 사용자용 설명서는 [docs/manual.md](docs/manual.md)에 있습니다. 화면의 이름이나 동작을 바꾸면 설명서도 고칩니다.

## 빌드와 테스트

```sh
cmake --preset windows          # macOS는 macos, Linux는 ninja-release
cmake --build --preset windows
ctest --preset windows
```

- 테스트 묶음은 `dsp`, `chain`, `analysis`입니다. 하나만 돌리려면 `ctest --preset windows -R refvox-dsp`처럼 씁니다.
- 정식 지원 대상은 Windows(MSVC)와 macOS(Xcode)입니다. MinGW는 JUCE가 지원하지 않습니다. Linux 빌드는 개발 중 확인용이고, LTO 링크가 실패하면 `-DREFVOX_LTO=OFF`를 줍니다.
- UI를 고쳤으면 `RefVoxTests --snapshot <이미 있는 폴더>`로 화면을 PNG로 저장해 확인합니다.
- `processBlock`의 할당 검사는 Linux(glibc)에서만 `malloc`까지 잡습니다. Windows와 macOS에서는 `operator new`와 `delete`만 잡으므로, `juce::HeapBlock` 같은 할당은 통과해도 안심할 수 없습니다.

## 바꾸면 안 되는 것

첫 릴리스 후에 아래를 바꾸면 사용자의 프로젝트나 프리셋이 깨집니다.

- `CMakeLists.txt`의 `COMPANY_NAME`, `BUNDLE_ID`, `PRODUCT_NAME`, `PLUGIN_MANUFACTURER_CODE`, `PLUGIN_CODE`
- 파라미터 ID, 범위, 스큐 중심. 오토메이션은 정규화 값으로 저장되므로 범위만 바꿔도 소리가 달라집니다.
- 선택지(`Choice`)의 순서와 개수. 상태에는 번호가, 오토메이션에는 정규화 값이 저장됩니다.
- `StageId`의 값. 모듈 순서 저장에 씁니다.
- 상태의 태그와 속성 이름(`PluginProcessor.cpp` 위쪽). 형식을 바꿔야 하면 `stateVersion`을 올리고 이전 형식을 읽는 코드를 넣습니다. 지금은 버전을 저장만 하고 읽을 때 검사하지 않습니다.

## 오디오 스레드

`processBlock()`에서 불리는 모든 코드에 적용됩니다.

- 할당, 잠금, 파일 접근, 로그, 호스트 알림을 하지 않습니다. 메모리는 `prepare()`에서만 잡습니다.
- 함수 안의 `static` 테이블은 생성자에서 한 번 불러 미리 만들어 둡니다.
- 모듈은 최대 `maxChunk`(64샘플)씩 처리합니다. 파라미터는 `ParamBank`로 읽습니다. APVTS를 직접 읽으면 매치 오프셋과 스무딩이 빠집니다.
- 모듈의 켜고 끄기, 드라이 지연 보정, 순서 변경 페이드는 `VocalChain`이 맡습니다. 모듈 안에서 따로 처리하지 않습니다.
- `latency()`는 모듈이 꺼져 있어도 같은 값을 돌려줘야 합니다. 지연은 선택형 파라미터로만 바뀌어야 합니다.
- 지연 변경은 `RefVoxProcessor`의 타이머가 메시지 스레드에서 호스트에 알립니다.

## 자주 하는 변경

### 파라미터 추가

1. `source/params/Parameters.h`의 `REFVOX_PARAMS`에 한 줄을 넣습니다. **넣는 위치가 중요합니다.** UI 페이지는 `PluginEditor.cpp`의 표에 적힌 첫 파라미터부터 마지막 파라미터까지를 그리므로, 해당 모듈의 범위 안에 넣어야 화면에 나옵니다. 범위 끝에 넣으면 그 표의 마지막 파라미터도 고칩니다.
2. EQ 페이지는 배치가 고정되어 있어 `PluginEditor.cpp`의 `columns`도 고쳐야 합니다.
3. 선택형이면 `VocalChain::applyConfiguration()`의 `owners`에 추가해야 모듈의 `configure()`가 불립니다. 지연을 바꾼다면 `createParameterLayout()`의 `changesLatency`에도 넣어 오토메이션을 막습니다.
4. 매치 대상이면 표의 매치 영역을 정하고 `MatchMapper`에서 목표 값을 채웁니다.
5. 기본값은 기존 소리가 바뀌지 않는 값으로 정합니다. 이전 프로젝트를 열면 없는 파라미터에 기본값이 들어갑니다.
6. 프리셋을 바꿔도 유지할 값이면 `isPresetNeutral()`에 넣습니다.

### 모듈 추가

순서는 모듈당 4비트로 32비트에 담으므로 지금의 8개가 한계입니다. 아홉 번째 모듈을 넣으려면 `packOrder()`, `unpackOrder()`와 저장 형식을 바꾸고, 이전 순서를 읽는 코드를 넣어야 합니다. 피치나 포먼트 기능은 새 모듈 대신 `VoiceEngine`으로 넣습니다.

### 분석과 매치

- 프로필 필드를 바꾸면 `ReferenceProfile.h`, `ReferenceProfile.cpp`의 읽기와 쓰기, `schema/reference-profile.schema.json`을 함께 고칩니다. 호환되지 않으면 `schemaVersion`도 올립니다. 프로필은 프로젝트에도 저장되며, 버전이 다르면 읽지 않고 버립니다.
- `MatchMapper`는 상태가 없는 순수 함수로 유지합니다. 결과는 노브 값이 아니라 노브에 더하는 오프셋입니다. Match Amount 0%는 매치 전과 같아야 합니다.
- 추정이 불확실하면 목표 값을 키우지 말고 `confidence`를 낮춥니다.
- `RefVoxAnalysis`는 GUI 없이 CLI에서도 쓰므로 플러그인이나 UI 코드를 포함하지 않습니다.
- EQ 계수는 `EqStage::makeCoeffs()` 한 곳에서 만듭니다. 소리, 화면 곡선, 매퍼가 같은 함수를 씁니다.

## 코드 규칙

- 새 `.cpp` 파일은 `CMakeLists.txt`에 직접 추가합니다.
- 한글 문자열은 `juce::String::fromUTF8()`로 감쌉니다.
- Windows 헤더의 매크로와 겹치는 이름(`near`, `far`, `min`, `max` 등)은 쓰지 않습니다. `std::min`, `std::max`는 괜찮습니다.
- 코드 주석은 한국어 `~함`, `~됨` 체로 쓰고 문장 중간에서 줄을 바꾸지 않습니다. README와 docs는 `~합니다` 체로 씁니다.
- DSP를 고치면 귀로만 판단하지 말고 측정값을 확인하는 테스트를 함께 넣습니다. 테스트를 통과시키려고 허용 오차를 넓히지 않습니다.

## 커밋과 릴리스

- 기본 브랜치는 `master`입니다. 커밋은 변경 단위로 나누고, 제목은 `디에서 응답 수정`처럼 짧은 한국어 명사형으로, 자세한 내용은 본문에 씁니다.
- `master` 푸시와 풀 리퀘스트는 `.github/workflows/build.yml`이 빌드, 테스트, pluginval(강도 10)로 검사합니다.
- 릴리스는 `master`가 통과한 뒤 `v1.2.3` 형식의 태그를 푸시해서 만듭니다. 버전은 태그에서 가져오므로 `CMakeLists.txt`의 `0.0.0`은 고치지 않습니다.
- JUCE는 `REFVOX_JUCE_TAG`로 고정되어 있습니다. 올릴 때는 다른 변경과 섞지 않고, 이전 버전에서 저장한 프로젝트가 열리는지 확인합니다.
- 라이선스는 AGPLv3입니다. 의존성을 추가할 때는 함께 배포할 수 있는 라이선스인지 확인합니다.
