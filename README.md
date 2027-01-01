# RefVox

레퍼런스 음원의 보컬 믹싱 성향을 분석해 적용하는 올인원 보컬 체인 VST3 플러그인입니다. 레퍼런스가 없어도 팩토리 프리셋으로 바로 쓸 수 있습니다.

쓰는 방법은 [사용 설명서](docs/manual.md)에 있습니다. 이 문서는 빌드와 내부 구조를 다룹니다.

레퍼런스 매치는 **감각적 매칭**입니다. 원곡의 플러그인 설정이나 잔향 IR을 복원하지 않습니다.

## 빌드

CMake 3.22 이상과 C++20 컴파일러가 필요합니다. JUCE 9.0.7은 구성할 때 자동으로 내려받습니다.

```sh
# Windows (Visual Studio 2022, "C++를 사용한 데스크톱 개발")
cmake --preset windows
cmake --build --preset windows
ctest --preset windows

# macOS (Xcode, arm64 + x86_64)
cmake --preset macos
cmake --build --preset macos
ctest --preset macos
```

결과물은 `build-*/RefVox_artefacts/Release/VST3/RefVox.vst3`입니다.

| 옵션 | 기본값 | 설명 |
|---|---|---|
| `REFVOX_COPY_PLUGIN` | OFF | 빌드 후 VST3 폴더로 복사합니다. Windows의 기본 위치는 관리자 권한이 필요합니다. |
| `REFVOX_JUCE_PATH` | (빈 값) | 이미 받아 둔 JUCE 폴더를 씁니다. |
| `REFVOX_LTO` | ON | Release에서 링크 타임 최적화를 씁니다. |
| `REFVOX_BUILD_TESTS`, `REFVOX_BUILD_TOOLS` | ON | 테스트와 `refvox-analyze`를 빌드합니다. |

설치와 DAW 확인 순서는 [docs/testing.md](docs/testing.md)에 있습니다.

## 구조

```
source/
  params/     파라미터 표(REFVOX_PARAMS), APVTS 레이아웃, 스무딩, 매치 오프셋
  dsp/        모듈(Stages, SpaceStage, LinearPhaseEq), 체인 관리(VocalChain), 리미터와 미터
  analysis/   디코더, 보컬 분리 인터페이스, 분석기, 프로필 JSON, 매퍼, 백그라운드 엔진
  presets/    팩토리 프리셋
  ui/         랙, 레퍼런스 패널, 미터
schema/       분석 프로필 JSON 스키마
tools/        refvox-analyze(CLI), 외부 보컬 분리 스크립트
tests/        DSP, 체인, 분석 테스트
```

### 신호 흐름

입력(트림, DC 필터, 위상) → **Repair → Voice FX → Comp A → Saturation → Comp B → De-esser → EQ → Space** → 출력(게인, 리미터, 미터)

굵은 여덟 모듈은 끌어서 순서를 바꿀 수 있습니다. 순서는 프로젝트와 프리셋에 저장되지만 오토메이션 대상은 아닙니다.

### 스레드 규칙

- `processBlock()`은 할당, 잠금, 파일 접근을 하지 않습니다. 테스트가 설정을 무작위로 바꾸면서 `malloc` 호출 수가 0인지 확인합니다.
- 분석과 Learn은 `ReferenceMatchEngine`의 백그라운드 스레드에서 돕니다. 오디오 스레드는 잠금 없는 FIFO에 입력을 넣기만 합니다.
- 매치 결과는 노브 값에 더하는 **오프셋**입니다. 그래서 Match Amount를 오토메이션할 수 있고, 0%는 매치 전과 완전히 같으며, 매치 후에도 노브가 그대로 듣습니다. 노브의 청록색 점이 실제로 들리는 값입니다.
- 모듈을 꺼도 지연은 그대로라 재생 중에 호스트의 지연 보정이 바뀌지 않습니다. 오버샘플링과 EQ 모드는 지연을 바꾸므로 오토메이션할 수 없습니다.

48 kHz 기본 설정의 지연은 181샘플(3.8 ms)이고, EQ를 Digital Linear로 바꾸면 2741샘플(57 ms)입니다. 녹음 모니터링에는 Linear를 쓰지 않는 편이 좋습니다.

## 레퍼런스 매치 쓰는 법

1. **내 보컬 Learn**을 누르고 DAW에서 내 보컬을 10초 이상 재생한 뒤 **Learn 끝내기**를 누릅니다. 건너뛰면 일반적인 말소리 스펙트럼을 기준으로 계산하므로 정확도가 떨어집니다.
2. 파일 종류(보컬만 / MR이 섞인 파일)를 고르고 레퍼런스를 불러오거나 끌어 놓습니다.
3. Match Amount와 영역 토글(EQ, Comp, Sat, Space)로 양을 정합니다. 디에서는 Comp 토글에 속합니다.
4. 마음에 들면 **노브에 반영**을 눌러 결과를 노브 값으로 옮깁니다.

### 무엇을 어떻게 추정하나

| 특징 | 측정 | 매핑 | 신뢰도 |
|---|---|---|---|
| 톤 | 1/3 옥타브 LTAS 차이 | 6밴드 EQ의 주파수, 게인, Q(릿지 최소제곱) | 높음 |
| 다이내믹스 | 단기 레벨 폭, 크레스트, 온셋 시간 | 줄일 폭을 Comp A 60%, B 40%로 나눔 | 중간 |
| 치찰음 | 4~10 kHz 에너지 비율의 P95 | 디에서 Threshold, Range | 중간 |
| 새추레이션 | 진폭 분포 윗부분의 눌림 | Drive, Air | 낮음(리미팅과 구분하지 못함) |
| 공간감 | 프레이즈가 끝난 뒤의 감쇠, 백색화 자기상관 | Mix, Decay, Damping, Pre-delay, Delay | 드라이한 쉼이 있을 때만 중간 |

신뢰도가 낮은 항목은 100%에서도 목표의 일부까지만 움직입니다.

### 파일 형식

WAV, AIFF, FLAC, MP3는 JUCE 내장 디코더가 모든 플랫폼에서 읽습니다. 그 밖의 형식은 설치된 `ffmpeg`로 임시 WAV를 만들어 읽고, 그것도 안 되면 WAV로 변환하라고 안내합니다. 앞에서부터 최대 10분만 분석합니다.

### MR이 섞인 음원을 더 정확하게

내장 방식은 스테레오 중앙 성분만 남기는 스펙트럼 마스크라 중앙의 킥, 베이스, 스네어가 남습니다. 분리 모델을 쓰면 더 정확합니다.

```sh
pip install demucs
python tools/separate/separate_and_analyze.py song.mp3 --analyzer <refvox-analyze 경로> -o song.json
```

만들어진 `song.json`을 플러그인의 **레퍼런스 불러오기**로 엽니다. 다른 모델은 `--separator`로 연결하고, 플러그인 안에 넣으려면 `VocalIsolator`를 구현하면 됩니다.

## 확장 지점

- 피치, 포먼트 엔진: `VoiceEngine`을 구현해 `VoiceStage` 생성자에 등록하고 `vox_mode` 선택지에 추가합니다. 지금은 마이크로 피치와 코러스만 들어 있습니다.
- 파라미터 추가: `REFVOX_PARAMS` 표에 한 줄을 넣습니다. 이미 배포한 ID는 바꾸면 안 됩니다.

## 릴리스

`v1.2.3` 형식의 태그를 푸시하면 GitHub Actions가 Windows와 macOS용을 빌드하고, 테스트와 pluginval을 통과하면 릴리스를 만듭니다. 플러그인 버전은 태그에서 가져오므로 따로 고칠 파일은 없습니다.

```sh
git tag v0.1.0
git push origin v0.1.0
```

`master` 푸시와 풀 리퀘스트에서는 빌드와 검사만 하고, 결과물은 Actions 실행 화면에서 받을 수 있습니다.

macOS 빌드는 공증되지 않았습니다. 내려받은 뒤 `xattr -dr com.apple.quarantine RefVox.vst3`를 한 번 실행해야 DAW가 엽니다.

## 라이선스

[AGPLv3](LICENSE)입니다. JUCE 9를 AGPLv3 조건으로 사용합니다. 소스를 공개하지 않고 배포하려면 JUCE 상용 라이선스가 필요합니다.

`CMakeLists.txt`의 회사 이름과 제조사 코드(`Rvxa`, `Rfv1`)는 첫 배포 후에 바꾸지 마세요. 바꾸면 기존 프로젝트가 플러그인을 찾지 못합니다.
