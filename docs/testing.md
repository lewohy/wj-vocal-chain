# 빌드와 DAW 테스트 체크리스트

## 1. 빌드

- [ ] `ctest`의 `refvox-dsp`, `refvox-chain`, `refvox-analysis`가 모두 통과함
- [ ] [pluginval](https://github.com/Tracktion/pluginval/releases)이 강도 10에서 `SUCCESS`를 냄

```sh
# Windows
pluginval.exe --strictness-level 10 --validate "build-windows\RefVox_artefacts\Release\VST3\RefVox.vst3"
# macOS
pluginval.app/Contents/MacOS/pluginval --strictness-level 10 --validate build-macos/RefVox_artefacts/Release/VST3/RefVox.vst3
```

## 2. 설치

`RefVox.vst3`는 폴더 형태의 번들입니다. 안의 파일만 꺼내지 말고 통째로 복사합니다.

| OS | 위치 |
|---|---|
| Windows | `C:\Program Files\Common Files\VST3\` (관리자 권한 필요) |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` 또는 `/Library/Audio/Plug-Ins/VST3/` |

- [ ] macOS에서 다른 컴퓨터로 옮긴 빌드는 서명과 공증이 필요함. 내 컴퓨터에서 시험할 때는 `codesign --force --deep -s - RefVox.vst3`로 임시 서명함
- [ ] macOS에서 `lipo -archs RefVox.vst3/Contents/MacOS/RefVox`가 `x86_64 arm64`를 보여 줌

## 3. Ableton Live 스캔

- [ ] Settings > Plug-Ins에서 VST3 System Folders(Windows는 VST3 Plug-In System Folders)를 켬
- [ ] 같은 화면의 Rescan을 누름. 이전에 실패한 플러그인은 Alt(Windows)나 Option(macOS)을 누른 채 Rescan해 전체를 다시 스캔함
- [ ] 브라우저의 Plug-Ins > VST3 > RefVox Audio에 RefVox가 보임
- [ ] 보이지 않으면 Live의 Log.txt에서 `RefVox`를 검색함

## 4. 동작 확인

기본
- [ ] 모노와 스테레오 보컬 트랙에 모두 올라가고 창이 열림
- [ ] 팩토리 프리셋 5종이 레퍼런스 없이 바로 들림
- [ ] Bypass와 모듈 ON을 재생 중에 바꿔도 클릭이 없음
- [ ] 모듈을 끌어서, 또는 화살표로 순서를 바꾸면 소리가 바뀌고 저장 후 다시 열어도 유지됨

지연 보정
- [ ] 트랙을 복제해 한쪽에만 RefVox를 넣고 Bypass한 뒤 한쪽 위상을 뒤집으면 완전히 상쇄됨
- [ ] EQ Mode를 Digital Linear로 바꾼 뒤에도 상쇄됨

레퍼런스
- [ ] WAV와 MP3를 불러오는 동안 재생이 끊기지 않음
- [ ] 오디오가 아닌 파일을 열면 WAV 변환 안내가 나옴
- [ ] Learn, 매치, 영역 토글, Match Amount 오토메이션, 노브에 반영, 매치 해제가 동작함
- [ ] 한국어 파일 이름과 경로가 정상으로 표시됨

저장과 렌더
- [ ] 프로젝트를 저장하고 다시 열면 노브, 순서, 매치, A/B 양쪽이 복원됨
- [ ] 프리셋을 저장해 다른 트랙에서 열 수 있음
- [ ] 실시간 재생과 Export 결과가 같게 들림
- [ ] 44.1, 48, 96 kHz와 버퍼 32~2048에서 끊김이 없음

귀로 판단할 것(자동 테스트로 확인할 수 없음)
- [ ] 실제 보컬에서 컴프, 새추레이션, 리버브의 질감이 의도에 맞음
- [ ] 실제 레퍼런스에서 매치 결과가 자연스러움. 어긋나면 `source/analysis/MatchMapper.cpp`의 계수를 조정함

## 5. 다른 DAW

- [ ] Reaper, Cubase, Studio One, FL Studio 중 쓰는 것에서 3과 4를 반복함
