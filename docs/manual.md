# RefVox 사용 설명서

RefVox는 보컬 트랙에 하나만 걸어 EQ, 컴프, 디에서, 새추레이션, 딜레이, 리버브까지 처리하는 VST3 플러그인입니다. 좋아하는 노래를 불러오면 그 보컬의 톤과 질감에 가까워지도록 설정을 맞춰 줍니다. 노래 없이 프리셋만 골라 써도 됩니다.

![RefVox 화면. Comp A를 고른 상태](images/main.png)

- [설치](#설치)
- [5분 시작](#5분-시작)
- [화면 구성](#화면-구성)
- [레퍼런스 매치](#레퍼런스-매치)
- [프리셋과 A/B 비교](#프리셋과-ab-비교)
- [모듈 설명](#모듈-설명)
- [상황별 조절법](#상황별-조절법)
- [문제 해결](#문제-해결)

## 설치

VST3를 지원하는 DAW가 필요합니다. [Releases](https://github.com/lewohy/wj-vocal-chain/releases)에서 내 컴퓨터에 맞는 zip을 받습니다. 압축을 풀고 `RefVox.vst3`를 아래 폴더에 복사합니다. `RefVox.vst3`가 폴더로 보여도 안의 파일만 꺼내지 말고 통째로 복사합니다.

| 컴퓨터 | 받을 파일 | 복사할 위치 |
|---|---|---|
| Windows | `RefVox-버전-windows.zip` | `C:\Program Files\Common Files\VST3\` |
| Mac(Intel, Apple Silicon 공용, macOS 12 이상) | `RefVox-버전-macos.zip` | `~/Library/Audio/Plug-Ins/VST3/` |

zip에 함께 든 `refvox-analyze`는 [MR이 섞인 노래를 더 정확하게 분석](#mr이-섞인-노래를-더-정확하게)할 때만 쓰는 프로그램입니다. 없어도 플러그인은 똑같이 동작합니다.

**Mac에서는 한 가지가 더 필요합니다.** Apple의 공증을 받지 않은 플러그인이라, 복사한 뒤 터미널에서 아래 명령을 한 번 실행해야 합니다. 새 버전을 설치할 때도 다시 실행합니다.

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/RefVox.vst3
```

복사가 끝나면 DAW에서 플러그인을 다시 스캔합니다. Ableton Live에서는 Settings > Plug-Ins에서 VST3 System Folders(Windows는 VST3 Plug-In System Folders)를 켜고 Rescan을 누릅니다.

## 5분 시작

### 프리셋만 쓸 때

1. 보컬 트랙에 RefVox를 겁니다.
2. 왼쪽 위 **프리셋 선택**에서 하나를 고릅니다.
3. 입력 크기를 맞춥니다. 큰 소리에서 오른쪽 미터의 `IN` 숫자를 보고, -12와의 차이만큼 **Input** 타일의 **Input Trim**을 돌립니다. 예를 들어 -20이면 +8 dB로 둡니다. `IN`은 Trim을 적용하기 전의 크기라 Trim을 돌려도 바뀌지 않습니다. 프리셋은 이 정도 크기의 소리를 기준으로 만들어서, 입력이 너무 작거나 크면 컴프가 거의 안 걸리거나 지나치게 걸립니다.

### 레퍼런스를 쓸 때

1. 위의 3번처럼 Input Trim을 먼저 맞춥니다. Learn한 뒤에 Trim을 바꾸면 Learn부터 다시 합니다.
2. **내 보컬 Learn**을 누르고 DAW에서 내 보컬을 10초 이상 재생한 뒤 **Learn 끝내기**를 누릅니다.
3. 불러올 파일의 종류를 고릅니다. 목소리만 있으면 **보컬만 있는 파일**, 일반 음원이면 **MR이 섞인 파일**입니다.
4. **레퍼런스 불러오기**를 누르거나 파일을 왼쪽 패널에 끌어 놓습니다. 분석이 끝나면 바로 적용됩니다.
5. 과하면 **Match Amount**를 줄입니다.

## 화면 구성

| 위치 | 하는 일 |
|---|---|
| 맨 위 | 프리셋 선택, **열기**, **저장**, A/B 비교, **다른 쪽에 복사**, 전체 **Bypass** |
| 위쪽 타일 | 소리가 지나가는 순서입니다. 타일을 누르면 가운데에 그 모듈의 노브가 나옵니다. |
| 왼쪽 | 레퍼런스 매치 |
| 가운데 | 선택한 모듈의 노브 |
| 오른쪽 | 미터 |

### 타일

- **ON**을 눌러 모듈을 켜고 끕니다. Input과 Output은 항상 켜져 있습니다.
- 타일을 끌거나 화살표를 누르면 순서가 바뀝니다. 예를 들어 De-esser를 Comp A 앞으로 옮길 수 있습니다.

### 노브

- 두 번 클릭하면 기본값으로 돌아갑니다.
- 아래 숫자를 클릭하면 값을 직접 입력할 수 있습니다.
- 노브 테두리의 **청록색 점**은 매치까지 더해져 실제로 들리는 값입니다. 마우스를 올리면 숫자로 보입니다.

### 미터

| 표시 | 뜻 |
|---|---|
| `IN`, `OUT` | 입력(Input Trim 적용 전)과 출력의 크기. 아래 숫자는 피크(dB)입니다. |
| `RP`, `A`, `B`, `DS`, `LM` | Repair, Comp A, Comp B, De-esser, 리미터가 줄이고 있는 양(dB) |
| `LUFS M`, `S`, `I` | 귀에 들리는 음량. 순간(0.4초), 짧은 구간(3초), 전체 평균입니다. |

**Reset LUFS**를 누르면 LUFS를 처음부터 다시 잽니다.

## 레퍼런스 매치

원곡을 그대로 복제하는 기능이 아닙니다. 원곡의 톤, 눌린 정도, 치찰음, 질감, 공간감을 재서 내 보컬이 그쪽으로 가까워지게 합니다. 목소리 자체나 창법은 바뀌지 않습니다.

### 결과가 좋아지는 조건

- **내 보컬을 먼저 Learn합니다.** 건너뛰면 일반적인 목소리를 기준으로 계산해 정확도가 떨어집니다. Learn은 최대 60초까지 듣고, 이펙트를 걸기 전의 소리를 씁니다.
- **보컬만 있는 파일이 가장 정확합니다.** MR이 섞인 파일은 가운데에서 나는 소리만 골라 분석하므로 킥, 베이스, 스네어가 함께 남습니다.
- **목소리가 비슷한 곡을 고릅니다.** 음역이나 성별이 많이 다르면 EQ가 과하게 움직일 수 있습니다.
- **쉬는 부분이 있는 구간을 넣습니다.** 리버브와 딜레이는 노래가 끊긴 뒤의 울림으로 추정합니다.

WAV, AIFF, FLAC, MP3를 읽고 앞에서부터 최대 10분을 분석합니다.

### 조절

| 항목 | 하는 일 |
|---|---|
| **Match Amount** | 매치의 세기입니다. 0%는 매치하기 전과 같고 100%가 최대입니다. |
| **Match EQ** | 톤(EQ)에 매치를 적용할지 정합니다. |
| **Match Comp** | 두 컴프와 디에서에 적용할지 정합니다. |
| **Match Sat** | 새추레이션과 Air에 적용할지 정합니다. |
| **Match Space** | 딜레이와 리버브에 적용할지 정합니다. |
| **노브에 반영** | 지금 들리는 결과를 노브 값으로 옮깁니다. 소리는 그대로이고, 이후에는 평소처럼 노브로 다듬습니다. |
| **매치 해제** | 레퍼런스를 지우고 매치 전으로 돌아갑니다. Learn한 내 보컬은 남습니다. |

매치한 뒤에도 노브는 그대로 쓸 수 있습니다. 매치 결과는 노브 값에 더해지므로, 노브를 돌리면 그만큼 소리도 따라 움직입니다.

톤은 꽤 정확하게 맞지만 새추레이션과 공간감은 추정하기 어려워 일부러 조심스럽게 움직입니다. 이 둘은 귀로 듣고 마무리하는 것이 좋습니다.

### 그래프

- **주황색**: 지금 들리는 EQ 곡선
- **청록색**: 레퍼런스의 톤
- **회색**: 내 보컬의 톤(Learn한 뒤에 나옵니다)

### MR이 섞인 노래를 더 정확하게

AI로 보컬만 분리한 뒤 분석하는 방법입니다. Python과 명령줄을 쓸 줄 알아야 합니다. 보컬 분리 앱으로 직접 뽑은 WAV가 있으면 이 과정 없이 **보컬만 있는 파일**로 불러오면 됩니다.

1. `pip install demucs`로 분리 도구를 설치합니다.
2. 저장소의 [separate_and_analyze.py](../tools/separate/separate_and_analyze.py)를 받아 실행합니다.

   ```sh
   python separate_and_analyze.py song.mp3 --analyzer <refvox-analyze 경로> -o song.json
   ```

3. 만들어진 `song.json`을 **레퍼런스 불러오기**로 엽니다.

## 프리셋과 A/B 비교

| 프리셋 | 느낌 |
|---|---|
| Default | 기본 설정. 처음부터 직접 만들 때 씁니다. |
| Modern Clean Pop | 또렷하고 밝은 팝 보컬 |
| Warm Analog Tape | 부드럽고 따뜻한 테이프 질감 |
| Radio / Telephone | 전화기나 라디오처럼 좁고 거친 소리 |
| Lush Ballad Space | 긴 울림의 발라드 |
| Hyper / Glitch Vocal | 강하게 눌리고 부서진 디지털 질감 |

- 프리셋을 고르면 노브와 모듈 순서가 바뀝니다. Input Trim, Phase Invert, Bypass, 매치 설정은 그대로 남고, 레퍼런스가 있으면 새 프리셋에 맞춰 다시 계산합니다.
- **저장**은 노브, 모듈 순서, 레퍼런스 분석 결과를 모두 `.refvox` 파일로 저장합니다. 기본 위치는 `문서/RefVox/Presets`입니다. 이렇게 저장한 프리셋을 **열기**로 열면 Input Trim과 매치까지 저장할 때의 값으로 바뀝니다.
- 지금 설정을 남겨 두고 다르게 만들어 보려면 **다른 쪽에 복사**를 누른 뒤 `[A] B` 버튼으로 오갑니다. 대괄호로 묶인 쪽이 지금 들리는 설정입니다.

설정은 DAW 프로젝트에도 저장되므로 따로 저장하지 않아도 됩니다.

## 모듈 설명

기본 순서대로 적었습니다.

### Input

| 노브 | 설명 |
|---|---|
| Input Trim | 체인에 들어가는 소리 크기 |
| DC Filter | 들리지 않는 아주 낮은 성분을 없앱니다. 켜 두면 됩니다. |
| Phase Invert | 위상을 뒤집습니다. 마이크를 여러 대 쓴 녹음에서 소리가 얇아질 때 씁니다. |

### Repair: 거슬리는 소리 정리

| 노브 | 설명 |
|---|---|
| HPF Freq, Slope | 이 주파수보다 낮은 소리(웅웅거림, 마이크 진동)를 자릅니다. |
| Tamer Depth, Sensitivity | 특정 음에서 튀는 울림을 자동으로 찾아 누릅니다. Depth는 누르는 양, Sensitivity는 얼마나 쉽게 반응할지입니다. |
| Dyn EQ Freq, Q, Threshold, Range | 고른 대역이 Threshold보다 커질 때만 줄입니다. Range가 0이면 꺼진 상태이고, 최대로 줄일 양을 정합니다. |

### Voice FX: 두껍고 넓게

| 노브 | 설명 |
|---|---|
| Voice FX Mode | **Micro Pitch**는 음정을 살짝 어긋나게 겹치고, **Chorus**는 흔들리게 겹칩니다. |
| Doubler Mix | 겹치는 소리의 양. 0이면 효과가 없습니다. |
| Detune | Micro Pitch에서 음정이 어긋나는 정도 |
| Doubler Delay | 겹치는 소리가 늦게 나오는 시간 |
| Chorus Rate, Depth | Chorus에서 흔들리는 속도와 폭 |
| Stereo Width | 좌우 폭. 0%는 모노, 100%는 그대로입니다. |

### Comp A: 튀는 소리 잡기

| 노브 | 설명 |
|---|---|
| Comp A Model | **Opto**는 느리고 부드럽고, **FET**는 빠르고 공격적입니다. |
| Threshold | 이보다 큰 소리를 누릅니다. 낮출수록 많이 눌립니다. |
| Ratio | 누르는 비율 |
| Attack, Release | 누르기 시작하는 시간과 풀리는 시간 |
| Makeup | 눌려서 작아진 만큼 키웁니다. |
| Mix | 100%보다 낮추면 원래 소리가 섞입니다. |
| Oversampling | 높을수록 거친 잡음이 줄지만 CPU를 더 씁니다. |

### Saturation: 질감과 윤기

| 노브 | 설명 |
|---|---|
| Analog Model | **Tube**는 진공관, **Tape**는 테이프 느낌입니다. |
| Drive, Saturation Mix | 질감의 세기와 섞는 양 |
| Digital Mode, Amount | 일부러 망가뜨리는 효과. Foldback은 거친 왜곡, Bitcrush와 Sample Rate는 저음질 디지털 소리입니다. |
| Air Amount, Freq | 숨소리 같은 고음의 윤기를 더합니다. |
| Sat Oversampling | Comp A의 Oversampling과 같습니다. |

### Comp B: 전체를 고르게

Comp A를 지난 소리를 한 번 더 부드럽게 눌러 안정시킵니다. 노브는 Comp A와 거의 같고 두 가지가 다릅니다.

| 노브 | 설명 |
|---|---|
| Auto Release | 풀리는 시간을 자동으로 정합니다. 켜면 Release 노브는 쓰이지 않습니다. |
| SC HPF | 이보다 낮은 소리에는 컴프가 덜 반응합니다. |

### De-esser: ㅅ, ㅆ, ㅊ 소리 줄이기

| 노브 | 설명 |
|---|---|
| De-esser Mode | **Split**은 고음만, **Wideband**는 전체를 줄입니다. |
| Freq | 치찰음으로 볼 소리의 시작점 |
| Threshold | 낮출수록 자주 반응합니다. |
| Range | 최대로 줄일 양 |
| Listen | 처리 중인 고음만 들려줍니다. 조절이 끝나면 꼭 끕니다. |

### EQ: 톤

Low Shelf와 High Shelf는 양 끝을, Bell 1~4는 가운데 대역을 올리고 내립니다. Gain은 양, Freq는 위치, Q는 폭(클수록 좁음)입니다.

| EQ Mode | 설명 |
|---|---|
| Analog | 많이 올리거나 내릴수록 폭이 좁아집니다. 보통 이것을 씁니다. |
| Digital Min Phase | Q가 고정되어 설정한 그대로 동작합니다. |
| Digital Linear | 위상을 바꾸지 않습니다. 소리가 늦게 나오므로 녹음할 때는 쓰지 않습니다. |

### Space: 딜레이와 리버브

| 노브 | 설명 |
|---|---|
| Delay Sync | 켜면 Division으로 박자에 맞추고, 끄면 Delay Time을 씁니다. |
| Delay Feedback | 메아리가 반복되는 정도 |
| Ping-Pong | 메아리가 좌우로 번갈아 나옵니다. |
| Delay Low Cut, High Cut | 메아리의 저음과 고음을 깎습니다. |
| Delay Mix | 메아리의 양. 0이면 꺼진 상태입니다. |
| Reverb Type | **Plate**는 밀도 높은 보컬용, **Hall**은 큰 공간, **Room**은 작은 방입니다. |
| Reverb Pre-delay | 울림이 시작되기까지의 시간. 늘리면 가사가 또렷해집니다. |
| Reverb Decay | 울림의 길이 |
| Reverb Damping | 낮출수록 울림의 고음이 빨리 사라져 어두워집니다. |
| Reverb Diffusion | 울림의 촘촘함 |
| Reverb Shimmer | 울림에 한 옥타브 위의 소리를 섞습니다. |
| Reverb Mix | 울림의 양 |

### Output

| 노브 | 설명 |
|---|---|
| Output Gain | 최종 크기 |
| Limiter On, Ceiling, Release | 소리가 Ceiling을 넘지 않게 막습니다. `LM` 미터가 계속 크게 움직이면 Output Gain을 줄입니다. |

## 상황별 조절법

| 이럴 때 | 이렇게 |
|---|---|
| 소리가 답답함 | EQ의 Bell 1(300 Hz 근처)을 2~3 dB 내리고 High Shelf를 조금 올립니다. |
| ㅅ 소리가 따가움 | De-esser Threshold를 낮추거나 Range를 늘립니다. Air Amount도 줄여 봅니다. |
| 작은 소리가 묻힘 | Comp A Threshold를 낮추고 Makeup을 올립니다. |
| 너무 눌려서 답답함 | 두 컴프의 Mix를 70% 정도로 낮추거나 Threshold를 올립니다. |
| 보컬이 뒤로 물러남 | Reverb Mix를 줄이고 Pre-delay를 늘립니다. |
| 얇고 심심함 | Doubler Mix를 10~20%, Drive를 3~6 dB로 올립니다. |
| 매치 결과가 과함 | Match Amount를 50~70%로 낮추거나 어색한 영역의 Match 버튼을 끕니다. |

## 문제 해결

**DAW에 RefVox가 안 보입니다.**
`RefVox.vst3`를 통째로 복사했는지, DAW가 VST3 폴더를 스캔하는지 확인합니다. Mac에서는 [설치](#설치)의 `xattr` 명령을 실행하고 다시 스캔합니다. Ableton Live는 한 번 실패한 플러그인을 건너뛸 수 있으므로 Alt(Mac은 Option)를 누른 채 Rescan을 누릅니다.

**녹음할 때 내 목소리가 늦게 들립니다.**
EQ Mode가 Digital Linear면 Analog로 바꿉니다. 48 kHz에서 Linear는 약 57 ms, 기본 설정은 약 4 ms 늦습니다. 나머지는 DAW의 오디오 버퍼를 줄여 해결합니다.

**매치했는데 변화가 없습니다.**
Match Amount가 0이거나 Match 버튼이 꺼져 있는지 봅니다. 모듈 자체가 꺼져 있으면 왼쪽 아래에 안내가 나옵니다.

**"분석할 목소리가 부족합니다"라고 나옵니다.**
소리가 2초 이상 있어야 합니다. Learn할 때는 DAW가 재생 중인지, `IN` 미터가 움직이는지 확인합니다.

**파일을 디코딩하지 못했다고 나옵니다.**
WAV로 변환해서 다시 불러옵니다.

**고음만 들립니다.**
De-esser의 Listen이 켜져 있습니다.

**CPU를 많이 씁니다.**
Comp A와 Saturation의 Oversampling을 낮춥니다. 모듈은 꺼도 지연 시간이 바뀌지 않으므로 안 쓰는 모듈은 꺼 두어도 됩니다.

그래도 해결되지 않으면 [Issues](https://github.com/lewohy/wj-vocal-chain/issues)에 운영체제, DAW 이름과 버전, 문제가 생기는 순서를 적어 주세요.
